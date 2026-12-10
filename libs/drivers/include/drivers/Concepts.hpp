#ifndef CONSULATE_DRIVERS_CONCEPTS_HPP
#define CONSULATE_DRIVERS_CONCEPTS_HPP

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

}  // namespace drivers

#endif
