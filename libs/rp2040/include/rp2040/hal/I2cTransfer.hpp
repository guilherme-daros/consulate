#ifndef CONSULATE_RP2040_HAL_I2CTRANSFER_HPP
#define CONSULATE_RP2040_HAL_I2CTRANSFER_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "drivers/Concepts.hpp"
#include "rp2040/hal/I2cSetup.hpp"
#include "rp2040/hal/I2cWait.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// Transfers of an I2C master, and the address probing built on them.

namespace rp2040::hal::detail::i2c {

template <typename AtomicOps>
[[nodiscard]] bool is_enabled(regs::svd::I2c<AtomicOps>& hw) noexcept {
  return hw.ic_enable.template read<typename regs::svd::I2c<AtomicOps>::IcEnable::Enable>();
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] bool prepare_target(regs::svd::I2c<AtomicOps>& hw, std::uint8_t addr7, WaitFn& on_wait) noexcept {
  using Regs = regs::svd::I2c<AtomicOps>;
  using En = typename Regs::IcEnable;
  using EnStat = typename Regs::IcEnableStatus;
  hw.ic_enable.template clear<typename En::Enable>();
  while (hw.ic_enable_status.template read<typename EnStat::IcEn>()) {
    if (!wait_step(on_wait)) {
      return false;
    }
  }
  hw.ic_tar.write(Regs::IcTar::IcTarField::value(addr7));
  hw.ic_enable.template set<typename En::Enable>();
  return true;
}

// The steps of a transfer. Each returns what ended it early, if anything did.

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::optional<drivers::BusError> begin_transfer(regs::svd::I2c<AtomicOps>& hw, std::uint8_t addr7,
                                                              bool nothing_to_do, WaitFn& on_wait) noexcept {
  if (!is_enabled(hw)) {
    return drivers::BusError::NotEnabled;
  }
  if (addr7 >= 0x80u || nothing_to_do) {
    return drivers::BusError::InvalidArg;
  }
  if (!prepare_target(hw, addr7, on_wait)) {
    return abort_on_timeout(hw);
  }
  return std::nullopt;
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::optional<drivers::BusError> send_bytes(regs::svd::I2c<AtomicOps>& hw,
                                                          std::span<const std::byte> data, bool then_stop,
                                                          WaitFn& on_wait) noexcept {
  using Cmd = typename regs::svd::I2c<AtomicOps>::IcDataCmd;
  for (auto i = std::size_t{0u}; i < data.size(); ++i) {
    if (const auto err = wait_for_status<typename regs::svd::I2c<AtomicOps>::IcStatus::Tfnf>(hw, on_wait)) {
      return err;
    }
    const auto is_last = (i + 1u == data.size());
    hw.ic_data_cmd.write(Cmd::Dat::value(std::to_integer<std::uint8_t>(data[i])), Cmd::Cmd::value(false),
                         Cmd::Stop::value(then_stop && is_last));
  }
  return std::nullopt;
}

// The last byte is followed by a STOP.
template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::optional<drivers::BusError> receive_bytes(regs::svd::I2c<AtomicOps>& hw, std::span<std::byte> dst,
                                                             bool restart_first, WaitFn& on_wait) noexcept {
  using Cmd = typename regs::svd::I2c<AtomicOps>::IcDataCmd;
  for (auto i = std::size_t{0u}; i < dst.size(); ++i) {
    if (const auto err = wait_for_status<typename regs::svd::I2c<AtomicOps>::IcStatus::Tfnf>(hw, on_wait)) {
      return err;
    }
    const auto is_first = (i == 0u);
    const auto is_last = (i + 1u == dst.size());
    hw.ic_data_cmd.write(Cmd::Cmd::value(true), Cmd::Restart::value(restart_first && is_first),
                         Cmd::Stop::value(is_last));
    if (const auto err = wait_for_status<typename regs::svd::I2c<AtomicOps>::IcStatus::Rfne>(hw, on_wait)) {
      return err;
    }
    dst[i] = static_cast<std::byte>(hw.ic_data_cmd.read() & 0xffu);
  }
  return std::nullopt;
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::expected<std::size_t, drivers::BusError> write(regs::svd::I2c<AtomicOps>& hw, std::uint8_t addr7,
                                                                  std::span<const std::byte> data,
                                                                  WaitFn& on_wait) noexcept {
  if (const auto err = begin_transfer(hw, addr7, data.empty(), on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = send_bytes(hw, data, true, on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = wait_for_tx_empty(hw, on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = wait_for_status<typename regs::svd::I2c<AtomicOps>::IcStatus::MstActivity, false>(hw, on_wait)) {
    return std::unexpected(*err);
  }
  return data.size();
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::expected<std::size_t, drivers::BusError> read(regs::svd::I2c<AtomicOps>& hw, std::uint8_t addr7,
                                                                 std::span<std::byte> dst, WaitFn& on_wait) noexcept {
  if (const auto err = begin_transfer(hw, addr7, dst.empty(), on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = receive_bytes(hw, dst, false, on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = wait_for_status<typename regs::svd::I2c<AtomicOps>::IcStatus::MstActivity, false>(hw, on_wait)) {
    return std::unexpected(*err);
  }
  return dst.size();
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(regs::svd::I2c<AtomicOps>& hw,
                                                                       std::uint8_t addr7,
                                                                       std::span<const std::byte> tx,
                                                                       std::span<std::byte> rx,
                                                                       WaitFn& on_wait) noexcept {
  if (const auto err = begin_transfer(hw, addr7, tx.empty() || rx.empty(), on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = send_bytes(hw, tx, false, on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = receive_bytes(hw, rx, true, on_wait)) {
    return std::unexpected(*err);
  }
  if (const auto err = wait_for_status<typename regs::svd::I2c<AtomicOps>::IcStatus::MstActivity, false>(hw, on_wait)) {
    return std::unexpected(*err);
  }
  return rx.size();
}

template <typename AtomicOps, typename WaitFn>
[[nodiscard]] std::expected<bool, drivers::BusError> probe(regs::svd::I2c<AtomicOps>& hw, std::uint8_t addr7,
                                                           WaitFn& on_wait) noexcept {
  if (addr7 >= 0x80u) {
    return std::unexpected(drivers::BusError::InvalidArg);
  }
  if (!is_enabled(hw)) {
    return std::unexpected(drivers::BusError::NotEnabled);
  }
  if (is_reserved_addr(addr7)) {
    return false;
  }

  auto dummy = std::array<std::byte, 1>{};
  const auto res = read(hw, addr7, dummy, on_wait);
  if (res.has_value()) {
    return true;
  }
  if (res.error() == drivers::BusError::NackAddress) {
    return false;
  }
  return std::unexpected(res.error());
}

template <typename AtomicOps, typename Callback, typename WaitFn>
[[nodiscard]] std::expected<std::size_t, drivers::BusError> scan_bus(regs::svd::I2c<AtomicOps>& hw, Callback& on_found,
                                                                     WaitFn& on_wait) noexcept {
  if (!is_enabled(hw)) {
    return std::unexpected(drivers::BusError::NotEnabled);
  }
  auto found = std::size_t{0u};
  for (auto addr = std::uint8_t{0u}; addr < 0x80u; ++addr) {
    if (is_reserved_addr(addr)) {
      continue;
    }
    const auto present = probe(hw, addr, on_wait);
    if (!present.has_value()) {
      return std::unexpected(present.error());
    }
    if (*present) {
      on_found(addr);
      ++found;
    }
  }
  return found;
}

}  // namespace rp2040::hal::detail::i2c

#endif
