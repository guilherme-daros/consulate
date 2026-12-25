#ifndef CONSULATE_RP2040_HAL_SPINLOCK_HPP
#define CONSULATE_RP2040_HAL_SPINLOCK_HPP

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

#include "mmio/Ops.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/regs/svd/Sio.hpp"

// RP2040 Hardware Spinlocks (SIO 0xd0000100..0xd000017c, 32 locks) + RAII SpinLockGuard.
//
// Hardware behavior:
//   - Reading SPINLOCKn attempts to claim lock n: returns non-zero (1 << n) on
//     success, or 0 if already claimed by the other core / another context.
//   - Writing any value to SPINLOCKn releases the lock.
//   - SPINLOCK_ST (0xd000005c) holds a 32-bit live claimed-status bitmask.
//   - SpinLockGuard pairs PRIMASK IRQ masking with the hardware spinlock so
//     an ISR on the same core can never deadlock against the lock holder.

namespace rp2040::hal {

inline constexpr unsigned kSpinLockCount = 32u;

// Held while the set of owned GPIOs changes (PinClaims.hpp). pico-sdk uses the same one for its own claims
// (PICO_SPINLOCK_ID_HARDWARE_CLAIM), which are as short.
inline constexpr unsigned kPinClaimLockId = 11u;

template <unsigned LockId, typename AtomicOps = rp2040::HwAtomicOps>
class SpinLock {
  static_assert(LockId < kSpinLockCount, "RP2040 only provides 32 hardware spinlocks (0..31)");

 public:
  using SioRegs = regs::svd::Sio<AtomicOps>;
  static constexpr unsigned kId = LockId;
  static constexpr std::uint32_t kMask = std::uint32_t{1} << LockId;

  constexpr SpinLock() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : sio_(regs::svd::sio()) {}

  constexpr explicit SpinLock(SioRegs& sio_regs) noexcept : sio_(sio_regs) {}

  [[nodiscard]] bool try_lock() const noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
      const std::uint32_t st = sio_.spinlock_st.read();
      if ((st & kMask) != 0u) {
        return false;
      }
      mmio::simulate_hw_state(sio_.spinlock_st, st | kMask);
      return true;
    } else {
      return lock_reg_ptr()->read() != 0u;
    }
  }

  template <typename WaitFn = void (*)()>
  void lock_blocking(WaitFn&& on_wait) const noexcept {
    while (!try_lock()) {
      on_wait();
    }
    detail::data_memory_barrier();
  }

  void lock_blocking() const noexcept {
    while (!try_lock()) {
#if defined(__arm__) || defined(__thumb__)
      asm volatile("nop");
#endif
    }
    detail::data_memory_barrier();
  }

  void unlock() const noexcept {
    detail::data_memory_barrier();
    if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
      mmio::simulate_hw_state(sio_.spinlock_st, sio_.spinlock_st.read() & ~kMask);
    } else {
      lock_reg_ptr()->write_raw(1u);
    }
  }

  [[nodiscard]] bool is_locked() const noexcept { return (sio_.spinlock_st.read() & kMask) != 0u; }

 private:
  [[nodiscard]] auto* lock_reg_ptr() const noexcept {
    // SPINLOCK0..31 are 32 contiguous 32-bit words starting at offset 0x100.
    return &sio_.spinlock0 + LockId;
  }

  SioRegs& sio_;
};

// Move-only RAII guard: disables core-local IRQs (PRIMASK) and claims the hardware spinlock.
template <unsigned LockId, typename AtomicOps = rp2040::HwAtomicOps>
class SpinLockGuard {
 public:
  explicit SpinLockGuard(const SpinLock<LockId, AtomicOps>& lock) noexcept : lock_(&lock) { lock_->lock_blocking(); }

  ~SpinLockGuard() noexcept { release(); }

  SpinLockGuard(const SpinLockGuard&) = delete;
  SpinLockGuard& operator=(const SpinLockGuard&) = delete;

  SpinLockGuard(SpinLockGuard&& other) noexcept : irq_guard_(std::move(other.irq_guard_)), lock_(other.lock_) {
    other.lock_ = nullptr;
  }

  SpinLockGuard& operator=(SpinLockGuard&& other) noexcept {
    if (this != &other) {
      release();
      irq_guard_ = std::move(other.irq_guard_);
      lock_ = other.lock_;
      other.lock_ = nullptr;
    }
    return *this;
  }

  void release() noexcept {
    if (lock_ != nullptr) {
      lock_->unlock();
      lock_ = nullptr;
    }
    irq_guard_.restore();
  }

  [[nodiscard]] bool owns_lock() const noexcept { return lock_ != nullptr; }

 private:
  ScopedIrqDisable irq_guard_{};
  const SpinLock<LockId, AtomicOps>* lock_{nullptr};
};

}  // namespace rp2040::hal

#endif
