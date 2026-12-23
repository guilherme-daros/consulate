#ifndef CONSULATE_RP2040_HAL_DIVIDER_HPP
#define CONSULATE_RP2040_HAL_DIVIDER_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/regs/svd/Sio.hpp"

// RP2040 SIO hardware divider (datasheet 2.3.1.5): 32-bit signed or unsigned divide in 8 cycles, one per core.
//
// The `/` operator does not use it (it is a software routine here), so call this where division speed matters.
// Each call masks interrupts from the first operand write to the last result read, so an interrupt handler may use the
// divider too; code that drives the DIV_* registers some other way is not protected.
//
// Division by zero does not fault. The hardware answers with remainder = dividend and quotient = 0xffffffff (unsigned),
// or -1 for a dividend >= 0 and 1 for a negative one (signed). INT32_MIN / -1 answers INT32_MIN, remainder 0.
//
//   auto divider = rp2040::hal::Divider{};
//   const auto [quotient, remainder] = divider.divide(1000u, 7u);

namespace rp2040::hal {

template <typename T>
struct DivResult {
  T quotient;
  T remainder;
};

namespace divider_detail {
struct NoWait {
  void operator()() const noexcept {}
};
}  // namespace divider_detail

template <typename AtomicOps = mmio::Rp2040AtomicOps>
class Divider {
 public:
  using SioRegs = regs::svd::Sio<AtomicOps>;

  Divider() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : sio_(regs::svd::sio()) {}
  explicit Divider(SioRegs& sio) noexcept : sio_(sio) {}

  // `on_wait` runs while the result is not ready (host tests play the hardware there).
  template <typename WaitFn = divider_detail::NoWait>
  [[nodiscard]] DivResult<std::uint32_t> divide(std::uint32_t dividend, std::uint32_t divisor,
                                                WaitFn&& on_wait = {}) const noexcept {
    const auto lock = ScopedIrqDisable{};
    sio_.div_udividend.write_raw(dividend);
    sio_.div_udivisor.write_raw(divisor);
    return result(on_wait);
  }

  template <typename WaitFn = divider_detail::NoWait>
  [[nodiscard]] DivResult<std::int32_t> divide_signed(std::int32_t dividend, std::int32_t divisor,
                                                      WaitFn&& on_wait = {}) const noexcept {
    const auto lock = ScopedIrqDisable{};
    sio_.div_sdividend.write_raw(static_cast<std::uint32_t>(dividend));
    sio_.div_sdivisor.write_raw(static_cast<std::uint32_t>(divisor));
    const auto raw = result(on_wait);
    return {static_cast<std::int32_t>(raw.quotient), static_cast<std::int32_t>(raw.remainder)};
  }

 private:
  template <typename WaitFn>
  [[nodiscard]] DivResult<std::uint32_t> result(WaitFn& on_wait) const noexcept {
    while (!sio_.div_csr.template read<typename SioRegs::DivCsr::Ready>()) {
      on_wait();
    }
    // Remainder first: reading the quotient marks the divider clean again.
    const auto remainder = sio_.div_remainder.read();
    const auto quotient = sio_.div_quotient.read();
    return {quotient, remainder};
  }

  SioRegs& sio_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_DIVIDER_HPP
