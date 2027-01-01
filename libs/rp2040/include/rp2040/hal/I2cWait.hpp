#ifndef CONSULATE_RP2040_HAL_I2CWAIT_HPP
#define CONSULATE_RP2040_HAL_I2CWAIT_HPP

#include <expected>
#include <optional>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "rp2040/hal/I2cInterrupts.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// Waiting for an I2C master, and what ends a wait early: the caller giving up, or the controller aborting the transfer.

namespace rp2040::hal::detail::i2c {

template <typename WaitFn>
[[nodiscard]] bool wait_step(WaitFn& on_wait) noexcept {
  if constexpr (std::is_convertible_v<std::invoke_result_t<WaitFn&>, bool>) {
    return static_cast<bool>(on_wait());
  } else {
    on_wait();
    return true;
  }
}

// The caller gave up: ask the controller to abort the transfer (it finishes the byte on the wire, then releases the
// bus with a STOP) so SCL is not left held. The abort bit clears itself in hardware; the wait is bounded anyway.
template <typename AtomicOps>
[[nodiscard]] drivers::BusError abort_on_timeout(regs::svd::I2c<AtomicOps>& hw) noexcept {
  using En = typename regs::svd::I2c<AtomicOps>::IcEnable;
  hw.ic_enable.template set<typename En::Abort>();
  for (auto spin = 0u; spin < 1000u && hw.ic_enable.template read<typename En::Abort>(); ++spin) {
  }
  clear_tx_abrt(hw);
  return drivers::BusError::Timeout;
}

template <typename AtomicOps>
[[nodiscard]] std::expected<void, drivers::BusError> check_abort_result(regs::svd::I2c<AtomicOps>& hw) noexcept {
  using Abrt = typename regs::svd::I2c<AtomicOps>::IcTxAbrtSource;
  const auto src = hw.ic_tx_abrt_source.read();
  if (src == 0u) {
    return {};
  }
  clear_tx_abrt(hw);
  if ((src & Abrt::ArbLost::shifted_mask) != 0u) {
    return std::unexpected(drivers::BusError::ArbitrationLost);
  }
  if ((src & Abrt::Abrt7bAddrNoack::shifted_mask) != 0u) {
    return std::unexpected(drivers::BusError::NackAddress);
  }
  return std::unexpected(drivers::BusError::NackData);
}

template <typename AtomicOps>
[[nodiscard]] std::optional<drivers::BusError> check_abort(regs::svd::I2c<AtomicOps>& hw) noexcept {
  const auto res = check_abort_result(hw);
  if (!res.has_value()) {
    return res.error();
  }
  return std::nullopt;
}

template <typename AtomicOps, typename ReadyFn, typename WaitFn>
[[nodiscard]] std::optional<drivers::BusError> wait_until(regs::svd::I2c<AtomicOps>& hw, ReadyFn ready,
                                                          WaitFn& on_wait) noexcept {
  while (!ready()) {
    if (const auto err = check_abort(hw)) {
      return err;
    }
    if (!wait_step(on_wait)) {
      return abort_on_timeout(hw);
    }
  }
  return check_abort(hw);
}

template <typename Flag, bool Value = true, typename AtomicOps, typename WaitFn>
[[nodiscard]] std::optional<drivers::BusError> wait_for_status(regs::svd::I2c<AtomicOps>& hw,
                                                               WaitFn& on_wait) noexcept {
  return wait_until(
      hw,
      [&hw] {
        return hw.ic_status.template read<Flag>() == Value;
      },
      on_wait);
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::optional<drivers::BusError> wait_for_tx_empty(regs::svd::I2c<AtomicOps>& hw,
                                                                 WaitFn& on_wait) noexcept {
  using TxEmpty = typename regs::svd::I2c<AtomicOps>::IcRawIntrStat::TxEmpty;
  return wait_until(
      hw,
      [&hw] {
        return hw.ic_raw_intr_stat.template read<TxEmpty>();
      },
      on_wait);
}

}  // namespace rp2040::hal::detail::i2c

#endif
