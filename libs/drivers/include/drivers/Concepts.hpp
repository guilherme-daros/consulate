#ifndef CONSULATE_DRIVERS_CONCEPTS_HPP
#define CONSULATE_DRIVERS_CONCEPTS_HPP

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

// Chip-agnostic C++23 HAL concepts (comparable to Rust's embedded-hal traits).
// Any MCU HAL or host mock satisfying these concepts plugs directly into
// portable device drivers under consulate::drivers.

namespace drivers {

enum class BusError : std::uint8_t {
  InvalidArg,
  NotEnabled,
  Timeout,
  NackAddress,
  NackData,
  ArbitrationLost,
  Overrun,
  Busy,
};

enum class SensorError : std::uint8_t {
  InvalidArg,
  NotEnabled,
  Timeout,
  NackAddress,
  NackData,
  ArbitrationLost,
  Overrun,
  Busy,
  DeviceIdMismatch,
  NotReady,
  InvalidData,
};

[[nodiscard]] constexpr SensorError to_sensor_error(BusError err) noexcept {
  switch (err) {
    case BusError::InvalidArg:
      return SensorError::InvalidArg;
    case BusError::NotEnabled:
      return SensorError::NotEnabled;
    case BusError::Timeout:
      return SensorError::Timeout;
    case BusError::NackAddress:
      return SensorError::NackAddress;
    case BusError::NackData:
      return SensorError::NackData;
    case BusError::ArbitrationLost:
      return SensorError::ArbitrationLost;
    case BusError::Overrun:
      return SensorError::Overrun;
    case BusError::Busy:
      return SensorError::Busy;
  }
  return SensorError::InvalidArg;
}

// The enumerator's own name, for logs and demos. Allocation-free and constexpr; a new enumerator without a case here
// is a -Wswitch error, and the test in tests/drivers checks every name is distinct.
[[nodiscard]] constexpr const char* name(BusError err) noexcept {
  switch (err) {
    case BusError::InvalidArg:
      return "InvalidArg";
    case BusError::NotEnabled:
      return "NotEnabled";
    case BusError::Timeout:
      return "Timeout";
    case BusError::NackAddress:
      return "NackAddress";
    case BusError::NackData:
      return "NackData";
    case BusError::ArbitrationLost:
      return "ArbitrationLost";
    case BusError::Overrun:
      return "Overrun";
    case BusError::Busy:
      return "Busy";
  }
  return "Unknown";
}

// The enumerator's own name, for logs and demos. Allocation-free and constexpr; a new enumerator without a case here
// is a -Wswitch error, and the test in tests/drivers checks every name is distinct.
[[nodiscard]] constexpr const char* name(SensorError err) noexcept {
  switch (err) {
    case SensorError::InvalidArg:
      return "InvalidArg";
    case SensorError::NotEnabled:
      return "NotEnabled";
    case SensorError::Timeout:
      return "Timeout";
    case SensorError::NackAddress:
      return "NackAddress";
    case SensorError::NackData:
      return "NackData";
    case SensorError::ArbitrationLost:
      return "ArbitrationLost";
    case SensorError::Overrun:
      return "Overrun";
    case SensorError::Busy:
      return "Busy";
    case SensorError::DeviceIdMismatch:
      return "DeviceIdMismatch";
    case SensorError::NotReady:
      return "NotReady";
    case SensorError::InvalidData:
      return "InvalidData";
  }
  return "Unknown";
}

template <typename PinT>
concept OutputPin = requires(PinT& pin, const PinT& cpin, bool level) {
  { pin.init_output(level) } noexcept;
  { pin.write(level) } noexcept;
  { pin.toggle() } noexcept;
  { cpin.read_out() } noexcept -> std::convertible_to<bool>;
};

template <typename PinT>
concept InputPin = requires(const PinT& cpin) {
  { cpin.read_in() } noexcept -> std::convertible_to<bool>;
};

template <typename TimerT>
concept DelayTimer = requires(const TimerT& timer, std::uint32_t us) {
  { timer.now_us() } noexcept -> std::convertible_to<std::uint64_t>;
  { timer.busy_wait_us(us) } noexcept;
};

template <typename PwmT>
concept PwmChannel = requires(PwmT& pwm, std::uint16_t level) {
  { pwm.set_level(level) } noexcept;
};

template <typename BusT>
concept SpiBus = requires(BusT& bus, std::span<const std::byte> tx, std::span<std::byte> rx) {
  { bus.transfer(tx, rx) } noexcept -> std::same_as<std::expected<std::size_t, BusError>>;
  { bus.write(tx) } noexcept -> std::same_as<std::expected<std::size_t, BusError>>;
};

template <typename BusT>
concept I2cBus = requires(BusT& bus, std::uint8_t addr, std::span<const std::byte> tx, std::span<std::byte> rx) {
  { bus.write(addr, tx) } noexcept -> std::same_as<std::expected<std::size_t, BusError>>;
  { bus.read(addr, rx) } noexcept -> std::same_as<std::expected<std::size_t, BusError>>;
};

// Uses hardware repeated-START when the bus provides write_read(), otherwise falls back
// to separate write() + read() transactions. Rejects short writes and short reads.
template <I2cBus BusT>
[[nodiscard]] inline std::expected<std::size_t, BusError> i2c_write_read(BusT& bus, std::uint8_t addr,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx) noexcept {
  if constexpr (requires {
                  { bus.write_read(addr, tx, rx) } noexcept -> std::same_as<std::expected<std::size_t, BusError>>;
                }) {
    const auto rd = bus.write_read(addr, tx, rx);
    if (!rd.has_value()) {
      return std::unexpected(rd.error());
    }
    if (*rd != rx.size()) {
      return std::unexpected(BusError::Timeout);
    }
    return *rd;
  } else {
    const auto wr = bus.write(addr, tx);
    if (!wr.has_value()) {
      return std::unexpected(wr.error());
    }
    if (*wr != tx.size()) {
      return std::unexpected(BusError::NackData);
    }
    const auto rd = bus.read(addr, rx);
    if (!rd.has_value()) {
      return std::unexpected(rd.error());
    }
    if (*rd != rx.size()) {
      return std::unexpected(BusError::Timeout);
    }
    return *rd;
  }
}

namespace detail {

[[nodiscard]] constexpr std::uint8_t to_u8(std::byte b) noexcept { return std::to_integer<std::uint8_t>(b); }

[[nodiscard]] constexpr std::uint16_t read_u16_le(std::span<const std::byte> buf, std::size_t offset) noexcept {
  const auto lo = static_cast<std::uint16_t>(to_u8(buf[offset]));
  const auto hi = static_cast<std::uint16_t>(to_u8(buf[offset + 1u]));
  return static_cast<std::uint16_t>(lo | static_cast<std::uint16_t>(hi << 8u));
}

[[nodiscard]] constexpr std::int16_t read_i16_le(std::span<const std::byte> buf, std::size_t offset) noexcept {
  return static_cast<std::int16_t>(read_u16_le(buf, offset));
}

[[nodiscard]] constexpr std::uint16_t read_u16_be(std::span<const std::byte> buf, std::size_t offset) noexcept {
  const auto hi = static_cast<std::uint16_t>(to_u8(buf[offset]));
  const auto lo = static_cast<std::uint16_t>(to_u8(buf[offset + 1u]));
  return static_cast<std::uint16_t>(static_cast<std::uint16_t>(hi << 8u) | lo);
}

[[nodiscard]] constexpr std::int16_t read_i16_be(std::span<const std::byte> buf, std::size_t offset) noexcept {
  return static_cast<std::int16_t>(read_u16_be(buf, offset));
}

[[nodiscard]] constexpr std::int16_t sign_extend_12(std::uint16_t raw12) noexcept {
  const auto masked = static_cast<std::uint16_t>(raw12 & 0x0fffu);
  if ((masked & 0x0800u) != 0u) {
    return static_cast<std::int16_t>(masked | 0xf000u);
  }
  return static_cast<std::int16_t>(masked);
}

template <I2cBus BusT>
[[nodiscard]] inline std::expected<void, BusError> i2c_write_all(BusT& bus, std::uint8_t addr,
                                                                 std::span<const std::byte> tx) noexcept {
  const auto res = bus.write(addr, tx);
  if (!res.has_value()) {
    return std::unexpected(res.error());
  }
  if (*res != tx.size()) {
    return std::unexpected(BusError::NackData);
  }
  return {};
}

template <I2cBus BusT>
[[nodiscard]] inline std::expected<void, BusError> i2c_write_reg(BusT& bus, std::uint8_t addr, std::uint8_t reg,
                                                                 std::uint8_t val) noexcept {
  const auto frame = std::array<std::byte, 2>{std::byte{reg}, std::byte{val}};
  return i2c_write_all(bus, addr, frame);
}

template <I2cBus BusT>
[[nodiscard]] inline std::expected<std::uint8_t, BusError> i2c_read_reg(BusT& bus, std::uint8_t addr,
                                                                        std::uint8_t reg) noexcept {
  const auto tx = std::array<std::byte, 1>{std::byte{reg}};
  auto rx = std::array<std::byte, 1>{};
  const auto res = i2c_write_read(bus, addr, tx, rx);
  if (!res.has_value()) {
    return std::unexpected(res.error());
  }
  return to_u8(rx[0]);
}

template <I2cBus BusT>
[[nodiscard]] inline std::expected<void, BusError> i2c_read_regs(BusT& bus, std::uint8_t addr, std::uint8_t reg,
                                                                 std::span<std::byte> dst) noexcept {
  const auto tx = std::array<std::byte, 1>{std::byte{reg}};
  const auto res = i2c_write_read(bus, addr, tx, dst);
  if (!res.has_value()) {
    return std::unexpected(res.error());
  }
  return {};
}

template <I2cBus BusT>
[[nodiscard]] inline std::expected<void, BusError> i2c_write_reg_be16(BusT& bus, std::uint8_t addr, std::uint8_t reg,
                                                                      std::uint16_t val) noexcept {
  const auto frame = std::array<std::byte, 3>{
      std::byte{reg},
      std::byte{static_cast<std::uint8_t>((val >> 8u) & 0xffu)},
      std::byte{static_cast<std::uint8_t>(val & 0xffu)},
  };
  return i2c_write_all(bus, addr, frame);
}

template <I2cBus BusT>
[[nodiscard]] inline std::expected<std::uint16_t, BusError> i2c_read_reg_be16(BusT& bus, std::uint8_t addr,
                                                                              std::uint8_t reg) noexcept {
  const auto tx = std::array<std::byte, 1>{std::byte{reg}};
  auto rx = std::array<std::byte, 2>{};
  const auto res = i2c_write_read(bus, addr, tx, rx);
  if (!res.has_value()) {
    return std::unexpected(res.error());
  }
  return read_u16_be(rx, 0u);
}

}  // namespace detail

}  // namespace drivers

#endif
