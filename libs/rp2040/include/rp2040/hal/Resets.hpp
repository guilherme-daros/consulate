#ifndef CONSULATE_RP2040_HAL_RESETS_HPP
#define CONSULATE_RP2040_HAL_RESETS_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/Resets.hpp"
#include "rp2040/regs/types/Resets.hpp"

// RP2040 Peripheral Reset Controller HAL driver.
// Uses RP2040 APB atomic SET/CLR aliases on RESETS.RESET and polls RESETS.RESET_DONE.

namespace rp2040::hal {

using ResetBlock = regs::ResetBlock;

// ResetBlock is written by hand: check every number against the generated register.
namespace detail {
using ResetBits = regs::svd::Resets<mmio::Rp2040AtomicOps>::Reset;
}  // namespace detail
static_assert(regs::reset_bit(ResetBlock::Adc) == detail::ResetBits::Adc::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::BusCtrl) == detail::ResetBits::Busctrl::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Dma) == detail::ResetBits::Dma::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::I2c0) == detail::ResetBits::I2c0::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::I2c1) == detail::ResetBits::I2c1::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::IoBank0) == detail::ResetBits::IoBank0::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::IoQspi) == detail::ResetBits::IoQspi::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Jtag) == detail::ResetBits::Jtag::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::PadsBank0) == detail::ResetBits::PadsBank0::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::PadsQspi) == detail::ResetBits::PadsQspi::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Pio0) == detail::ResetBits::Pio0::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Pio1) == detail::ResetBits::Pio1::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::PllSys) == detail::ResetBits::PllSys::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::PllUsb) == detail::ResetBits::PllUsb::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Pwm) == detail::ResetBits::Pwm::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Rtc) == detail::ResetBits::Rtc::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Spi0) == detail::ResetBits::Spi0::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Spi1) == detail::ResetBits::Spi1::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::SysCfg) == detail::ResetBits::Syscfg::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::SysInfo) == detail::ResetBits::Sysinfo::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::TbMan) == detail::ResetBits::Tbman::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Timer) == detail::ResetBits::Timer::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Uart0) == detail::ResetBits::Uart0::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::Uart1) == detail::ResetBits::Uart1::shifted_mask);
static_assert(regs::reset_bit(ResetBlock::UsbCtrl) == detail::ResetBits::Usbctrl::shifted_mask);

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
      : regs_(regs::svd::resets()) {}

  constexpr explicit Resets(regs::svd::Resets<AtomicOps>& regs) noexcept : regs_(regs) {}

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
  regs::svd::Resets<AtomicOps>& regs_;
};

}  // namespace rp2040::hal

#endif
