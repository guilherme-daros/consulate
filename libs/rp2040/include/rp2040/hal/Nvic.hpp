#ifndef CONSULATE_RP2040_HAL_NVIC_HPP
#define CONSULATE_RP2040_HAL_NVIC_HPP

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/Nvic.hpp"

// RP2040 Cortex-M0+ NVIC HAL driver.
// Provides type-safe interrupt enable/disable, pending control, 2-bit priority
// management, and RAM vector table (SCB.VTOR) handler installation.

namespace rp2040::hal {

using Irq = regs::Irq;
using IrqHandler = void (*)();

// ARMv6-M implements 2 priority bits (bits [7:6] of each 8-bit IPR lane).
// Lower numerical value means higher preemption priority.
enum class IrqPriority : std::uint8_t {
  Highest = 0u,  // 0x00
  High = 1u,     // 0x40
  Low = 2u,      // 0x80
  Lowest = 3u,   // 0xc0
};

namespace detail {

inline void data_memory_barrier() noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("dmb" ::: "memory");
#else
  std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
}

[[nodiscard]] constexpr std::uint32_t irq_index(Irq irq) noexcept { return static_cast<std::uint32_t>(irq); }

[[nodiscard]] constexpr std::uint32_t irq_bit(Irq irq) noexcept { return 1u << irq_index(irq); }

}  // namespace detail

template <typename AtomicOps = mmio::Rp2040AtomicOps>
class Nvic {
 public:
  constexpr Nvic() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : nvic_(regs::nvic()), scb_(&regs::scb()), vtable_override_(nullptr) {}

  constexpr explicit Nvic(regs::Nvic<AtomicOps>& nvic_regs, IrqHandler* vtable = nullptr) noexcept
      : nvic_(nvic_regs), scb_(nullptr), vtable_override_(vtable) {}

  constexpr Nvic(regs::Nvic<AtomicOps>& nvic_regs, std::span<IrqHandler, regs::kVtableEntryCount> vtable) noexcept
      : nvic_(nvic_regs), scb_(nullptr), vtable_override_(vtable.data()) {}

  // Clears any stale pending state before enabling, matching pico-sdk's irq_set_enabled().
  void enable(Irq irq) const noexcept { enable_mask(detail::irq_bit(irq)); }

  template <Irq I>
  void enable() const noexcept {
    enable(I);
  }

  void disable(Irq irq) const noexcept { disable_mask(detail::irq_bit(irq)); }

  template <Irq I>
  void disable() const noexcept {
    disable(I);
  }

  void set_enabled(Irq irq, bool enabled) const noexcept {
    if (enabled) {
      enable(irq);
    } else {
      disable(irq);
    }
  }

  template <Irq I>
  void set_enabled(bool enabled) const noexcept {
    set_enabled(I, enabled);
  }

  [[nodiscard]] bool is_enabled(Irq irq) const noexcept { return (nvic_.iser.read() & detail::irq_bit(irq)) != 0u; }

  template <Irq I>
  [[nodiscard]] bool is_enabled() const noexcept {
    return is_enabled(I);
  }

  void enable_mask(std::uint32_t mask) const noexcept {
    nvic_.clear_pending_mask(mask);
    nvic_.set_enable_mask(mask);
  }

  void disable_mask(std::uint32_t mask) const noexcept { nvic_.clear_enable_mask(mask); }

  [[nodiscard]] std::uint32_t enabled_mask() const noexcept { return nvic_.iser.read(); }

  void set_pending(Irq irq) const noexcept { nvic_.set_pending_mask(detail::irq_bit(irq)); }

  template <Irq I>
  void set_pending() const noexcept {
    set_pending(I);
  }

  void clear_pending(Irq irq) const noexcept { nvic_.clear_pending_mask(detail::irq_bit(irq)); }

  template <Irq I>
  void clear_pending() const noexcept {
    clear_pending(I);
  }

  [[nodiscard]] bool is_pending(Irq irq) const noexcept { return (nvic_.ispr.read() & detail::irq_bit(irq)) != 0u; }

  template <Irq I>
  [[nodiscard]] bool is_pending() const noexcept {
    return is_pending(I);
  }

  // Cortex-M0+ IPR registers only support 32-bit word accesses; bits [7:6] of each byte hold the 2-bit priority.
  void set_priority(Irq irq, IrqPriority priority) const noexcept {
    const std::uint32_t idx = detail::irq_index(irq);
    const std::uint32_t word = idx >> 2u;
    const std::uint32_t shift = (idx & 3u) * 8u;
    const std::uint32_t encoded = (static_cast<std::uint32_t>(priority) & 0x3u) << 6u;
    const std::uint32_t current = nvic_.ipr[word].read();
    const std::uint32_t updated = (current & ~(0xffu << shift)) | (encoded << shift);
    nvic_.ipr[word].write_raw(updated);
  }

  template <Irq I>
  void set_priority(IrqPriority priority) const noexcept {
    set_priority(I, priority);
  }

  [[nodiscard]] IrqPriority priority(Irq irq) const noexcept {
    const std::uint32_t idx = detail::irq_index(irq);
    const std::uint32_t word = idx >> 2u;
    const std::uint32_t shift = (idx & 3u) * 8u;
    const std::uint32_t raw_byte = (nvic_.ipr[word].read() >> shift) & 0xffu;
    return static_cast<IrqPriority>((raw_byte >> 6u) & 0x3u);
  }

  template <Irq I>
  [[nodiscard]] IrqPriority priority() const noexcept {
    return priority(I);
  }

  // Installs a handler directly into the active RAM vector table pointed to by SCB.VTOR.
  void set_handler(Irq irq, IrqHandler handler) const noexcept {
    IrqHandler volatile* const table = vtable_ptr();
    if (table == nullptr) {
      return;
    }
    table[regs::kVtableFirstIrq + detail::irq_index(irq)] = handler;
    detail::data_memory_barrier();
  }

  template <Irq I>
  void set_handler(IrqHandler handler) const noexcept {
    set_handler(I, handler);
  }

  [[nodiscard]] IrqHandler handler(Irq irq) const noexcept {
    IrqHandler volatile* const table = vtable_ptr();
    if (table == nullptr) {
      return nullptr;
    }
    return table[regs::kVtableFirstIrq + detail::irq_index(irq)];
  }

  template <Irq I>
  [[nodiscard]] IrqHandler handler() const noexcept {
    return handler(I);
  }

 private:
  [[nodiscard]] IrqHandler* vtable_ptr() const noexcept {
    if constexpr (std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>) {
      if (vtable_override_ != nullptr) {
        return vtable_override_;
      }
      return reinterpret_cast<IrqHandler*>(static_cast<std::uintptr_t>(scb_->vtor.read()));
    } else {
      return vtable_override_;
    }
  }

  regs::Nvic<AtomicOps>& nvic_;
  regs::Scb<AtomicOps>* scb_;
  IrqHandler* vtable_override_;
};

// Move-only RAII Cortex-M0+ PRIMASK critical section guard.
// Masks configurable interrupts on construction and restores prior PRIMASK on exit.
class ScopedIrqDisable {
 public:
  ScopedIrqDisable() noexcept : active_(true) {
#if defined(__arm__) || defined(__thumb__)
    asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(saved_primask_)::"memory");
#else
    saved_primask_ = 0u;
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
  }

  ~ScopedIrqDisable() noexcept { restore(); }

  ScopedIrqDisable(const ScopedIrqDisable&) = delete;
  ScopedIrqDisable& operator=(const ScopedIrqDisable&) = delete;

  ScopedIrqDisable(ScopedIrqDisable&& other) noexcept : saved_primask_(other.saved_primask_), active_(other.active_) {
    other.active_ = false;
  }

  ScopedIrqDisable& operator=(ScopedIrqDisable&& other) noexcept {
    if (this != &other) {
      restore();
      saved_primask_ = other.saved_primask_;
      active_ = other.active_;
      other.active_ = false;
    }
    return *this;
  }

  void restore() noexcept {
    if (!active_) {
      return;
    }
    active_ = false;
#if defined(__arm__) || defined(__thumb__)
    asm volatile("msr primask, %0" : : "r"(saved_primask_) : "memory");
#else
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
  }

 private:
  std::uint32_t saved_primask_{0u};
  bool active_{false};
};

}  // namespace rp2040::hal

#endif
