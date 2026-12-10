#ifndef CONSULATE_RP2040_HAL_RESETS_HPP
#define CONSULATE_RP2040_HAL_RESETS_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/Resets.hpp"

// RP2040 Peripheral Reset Controller HAL driver.
// Uses RP2040 APB atomic SET/CLR aliases on RESETS.RESET and polls RESETS.RESET_DONE.

namespace rp2040::hal {

using ResetBlock = regs::ResetBlock;

namespace detail {

struct NoOpResetWait {
  constexpr void operator()() const noexcept {}
};

}  // namespace detail

template <typename AtomicOps = mmio::Rp2040AtomicOps>
class Resets {
 public:
  constexpr Resets() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : regs_(regs::resets()) {}

  constexpr explicit Resets(regs::Resets<AtomicOps>& regs) noexcept : regs_(regs) {}

  // --- Raw bitmask API ---

  void reset_mask(std::uint32_t mask) const noexcept { regs_.reset.set_mask(mask & regs::kAllResetsMask); }

  void unreset_mask(std::uint32_t mask) const noexcept { regs_.reset.clear_mask(mask & regs::kAllResetsMask); }

  template <typename WaitFn = detail::NoOpResetWait>
  void unreset_mask_blocking(std::uint32_t mask, WaitFn&& on_wait = {}) const noexcept {
    mask &= regs::kAllResetsMask;
    regs_.reset.clear_mask(mask);
    while ((regs_.reset_done.read() & mask) != mask) {
      on_wait();
    }
  }

  template <typename WaitFn = detail::NoOpResetWait>
  void reset_unreset_mask_blocking(std::uint32_t mask, WaitFn&& on_wait = {}) const noexcept {
    mask &= regs::kAllResetsMask;
    regs_.reset.set_mask(mask);
    unreset_mask_blocking(mask, on_wait);
  }

  [[nodiscard]] bool is_reset_done(std::uint32_t mask) const noexcept {
    mask &= regs::kAllResetsMask;
    return (regs_.reset_done.read() & mask) == mask;
  }

  // --- Compile-time multi-block API ---

  template <ResetBlock... Blocks>
  void reset_block() const noexcept {
    static_assert(sizeof...(Blocks) > 0, "Pass at least one ResetBlock");
    reset_mask(regs::kResetMask<Blocks...>);
  }

  template <ResetBlock... Blocks>
  void unreset_block() const noexcept {
    static_assert(sizeof...(Blocks) > 0, "Pass at least one ResetBlock");
    unreset_mask(regs::kResetMask<Blocks...>);
  }

  template <ResetBlock... Blocks, typename WaitFn = detail::NoOpResetWait>
  void unreset_block_blocking(WaitFn&& on_wait = {}) const noexcept {
    static_assert(sizeof...(Blocks) > 0, "Pass at least one ResetBlock");
    unreset_mask_blocking(regs::kResetMask<Blocks...>, on_wait);
  }

  template <ResetBlock... Blocks, typename WaitFn = detail::NoOpResetWait>
  void reset_unreset_block_blocking(WaitFn&& on_wait = {}) const noexcept {
    static_assert(sizeof...(Blocks) > 0, "Pass at least one ResetBlock");
    reset_unreset_mask_blocking(regs::kResetMask<Blocks...>, on_wait);
  }

  template <ResetBlock... Blocks>
  [[nodiscard]] bool is_reset_done() const noexcept {
    static_assert(sizeof...(Blocks) > 0, "Pass at least one ResetBlock");
    return is_reset_done(regs::kResetMask<Blocks...>);
  }

  // --- Runtime single-block API ---

  void reset_block(ResetBlock block) const noexcept { reset_mask(regs::reset_bit(block)); }
  void unreset_block(ResetBlock block) const noexcept { unreset_mask(regs::reset_bit(block)); }

  template <typename WaitFn = detail::NoOpResetWait>
  void unreset_block_blocking(ResetBlock block, WaitFn&& on_wait = {}) const noexcept {
    unreset_mask_blocking(regs::reset_bit(block), on_wait);
  }

  template <typename WaitFn = detail::NoOpResetWait>
  void reset_unreset_block_blocking(ResetBlock block, WaitFn&& on_wait = {}) const noexcept {
    reset_unreset_mask_blocking(regs::reset_bit(block), on_wait);
  }

  [[nodiscard]] bool is_reset_done(ResetBlock block) const noexcept { return is_reset_done(regs::reset_bit(block)); }

  // Watchdog reset select mask (which peripherals reset on watchdog trigger)
  void set_watchdog_select_mask(std::uint32_t mask) const noexcept {
    regs_.wdsel.write_raw(mask & regs::kAllResetsMask);
  }

  [[nodiscard]] std::uint32_t watchdog_select_mask() const noexcept { return regs_.wdsel.read(); }

 private:
  regs::Resets<AtomicOps>& regs_;
};

}  // namespace rp2040::hal

#endif
