#ifndef CONSULATE_DRIVERS_INA219_HPP
#define CONSULATE_DRIVERS_INA219_HPP

#include <cstdint>
#include <expected>

#include "drivers/Concepts.hpp"

// Portable, chip-agnostic TI INA219 bidirectional I2C current/voltage/power monitor driver.
// All register math is integer-only (zero floating-point, zero heap allocation).

namespace drivers {

enum class Ina219BusRange : std::uint8_t {
  V16 = 0u,
  V32 = 1u,
};

enum class Ina219Gain : std::uint8_t {
  Div1_40mV = 0u,
  Div2_80mV = 1u,
  Div4_160mV = 2u,
  Div8_320mV = 3u,
};

enum class Ina219AdcMode : std::uint8_t {
  Bit9 = 0x0u,
  Bit10 = 0x1u,
  Bit11 = 0x2u,
  Bit12 = 0x3u,
  Samples2 = 0x9u,
  Samples4 = 0xau,
  Samples8 = 0xbu,
  Samples16 = 0xcu,
  Samples32 = 0xdu,
  Samples64 = 0xeu,
  Samples128 = 0xfu,
};

enum class Ina219Mode : std::uint8_t {
  PowerDown = 0x0u,
  ShuntTriggered = 0x1u,
  BusTriggered = 0x2u,
  ShuntAndBusTriggered = 0x3u,
  AdcOff = 0x4u,
  ShuntContinuous = 0x5u,
  BusContinuous = 0x6u,
  ShuntAndBusContinuous = 0x7u,
};

struct Ina219Config {
  Ina219BusRange bus_range = Ina219BusRange::V32;
  Ina219Gain gain = Ina219Gain::Div8_320mV;
  Ina219AdcMode bus_adc = Ina219AdcMode::Bit12;
  Ina219AdcMode shunt_adc = Ina219AdcMode::Bit12;
  Ina219Mode mode = Ina219Mode::ShuntAndBusContinuous;
  std::uint32_t shunt_milliohms = 100u;  // 0.1 Ohm default shunt
  std::uint32_t current_lsb_ua = 100u;   // 100 uA/LSB -> CAL = 4096
};

struct Ina219Reading {
  std::int32_t shunt_uv = 0;      // Signed shunt voltage in microvolts (10 uV/LSB)
  std::uint16_t bus_mv = 0u;      // Unsigned bus voltage in millivolts (4 mV/LSB)
  std::int64_t current_ua = 0;    // Signed current in microamps
  std::int64_t current_ma = 0;    // Signed current in milliamps
  std::uint64_t power_uw = 0u;    // Unsigned power in microwatts (20 * current_lsb_ua per LSB)
  std::uint64_t power_mw = 0u;    // Unsigned power in milliwatts
  bool conversion_ready = false;  // BUS_VOLTAGE bit 1 (CNVR)
  bool overflow = false;          // BUS_VOLTAGE bit 0 (OVF)
};

template <I2cBus BusT>
class Ina219 {
 public:
  static constexpr auto kDefaultAddr = std::uint8_t{0x40u};

  constexpr explicit Ina219(BusT& bus, std::uint8_t addr = kDefaultAddr) noexcept : bus_(bus), addr_(addr) {}

  Ina219(const Ina219&) = delete;
  Ina219& operator=(const Ina219&) = delete;

  // TI INA219 datasheet Eq. 4: Cal = trunc(0.04096 / (Current_LSB * R_SHUNT)).
  // Bit 0 (FS0) of the CALIBRATION register is void and always 0 in hardware.
  [[nodiscard]] static constexpr std::expected<std::uint16_t, SensorError> compute_calibration(
      std::uint32_t shunt_milliohms, std::uint32_t current_lsb_ua) noexcept {
    if (shunt_milliohms == 0u || current_lsb_ua == 0u) {
      return std::unexpected(SensorError::InvalidArg);
    }
    const auto denom = static_cast<std::uint64_t>(shunt_milliohms) * static_cast<std::uint64_t>(current_lsb_ua);
    const auto cal_raw = std::uint64_t{40'960'000u} / denom;
    if (cal_raw == 0u || cal_raw > 0xfffeu) {
      return std::unexpected(SensorError::InvalidArg);
    }
    const auto cal_masked = static_cast<std::uint16_t>(cal_raw & ~std::uint64_t{1u});
    if (cal_masked == 0u) {
      return std::unexpected(SensorError::InvalidArg);
    }
    return cal_masked;
  }

  [[nodiscard]] static constexpr std::uint16_t encode_config(const Ina219Config& cfg) noexcept {
    return static_cast<std::uint16_t>(((static_cast<std::uint16_t>(cfg.bus_range) & 0x01u) << 13u) |
                                      ((static_cast<std::uint16_t>(cfg.gain) & 0x03u) << 11u) |
                                      ((static_cast<std::uint16_t>(cfg.bus_adc) & 0x0fu) << 7u) |
                                      ((static_cast<std::uint16_t>(cfg.shunt_adc) & 0x0fu) << 3u) |
                                      (static_cast<std::uint16_t>(cfg.mode) & 0x07u));
  }

  [[nodiscard]] std::expected<void, SensorError> init(const Ina219Config& cfg = {}) noexcept {
    calibration_reg_ = 0u;

    const auto cal = compute_calibration(cfg.shunt_milliohms, cfg.current_lsb_ua);
    if (!cal.has_value()) {
      return std::unexpected(cal.error());
    }

    const auto config_word = encode_config(cfg);
    if (const auto res = detail::i2c_write_reg_be16(bus_, addr_, kRegConfig, config_word); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    if (const auto res = detail::i2c_write_reg_be16(bus_, addr_, kRegCalibration, *cal); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    // Anything can answer at 0x40 (an Si7021, an HTU21D...): only an INA219 holds the words that were just written.
    const auto config_back = detail::i2c_read_reg_be16(bus_, addr_, kRegConfig);
    const auto cal_back = detail::i2c_read_reg_be16(bus_, addr_, kRegCalibration);
    if (!config_back.has_value() || !cal_back.has_value()) {
      return std::unexpected(to_sensor_error(config_back.has_value() ? cal_back.error() : config_back.error()));
    }
    if (*config_back != config_word || *cal_back != *cal) {
      return std::unexpected(SensorError::DeviceIdMismatch);
    }

    config_reg_ = config_word;
    calibration_reg_ = *cal;
    current_lsb_ua_ = cfg.current_lsb_ua;
    return {};
  }

  [[nodiscard]] std::expected<std::int32_t, SensorError> read_shunt_uv() noexcept {
    const auto raw = detail::i2c_read_reg_be16(bus_, addr_, kRegShuntVoltage);
    if (!raw.has_value()) {
      return std::unexpected(to_sensor_error(raw.error()));
    }
    return static_cast<std::int32_t>(static_cast<std::int16_t>(*raw)) * 10;
  }

  [[nodiscard]] std::expected<std::uint16_t, SensorError> read_bus_mv() noexcept {
    const auto raw = detail::i2c_read_reg_be16(bus_, addr_, kRegBusVoltage);
    if (!raw.has_value()) {
      return std::unexpected(to_sensor_error(raw.error()));
    }
    return static_cast<std::uint16_t>((*raw >> 3u) * 4u);
  }

  [[nodiscard]] std::expected<Ina219Reading, SensorError> read() noexcept {
    if (calibration_reg_ == 0u) {
      return std::unexpected(SensorError::NotEnabled);
    }

    const auto raw_shunt = detail::i2c_read_reg_be16(bus_, addr_, kRegShuntVoltage);
    if (!raw_shunt.has_value()) {
      return std::unexpected(to_sensor_error(raw_shunt.error()));
    }
    const auto raw_bus = detail::i2c_read_reg_be16(bus_, addr_, kRegBusVoltage);
    if (!raw_bus.has_value()) {
      return std::unexpected(to_sensor_error(raw_bus.error()));
    }
    const auto raw_current = detail::i2c_read_reg_be16(bus_, addr_, kRegCurrent);
    if (!raw_current.has_value()) {
      return std::unexpected(to_sensor_error(raw_current.error()));
    }
    const auto raw_power = detail::i2c_read_reg_be16(bus_, addr_, kRegPower);
    if (!raw_power.has_value()) {
      return std::unexpected(to_sensor_error(raw_power.error()));
    }

    // Detect brownout/POR wiping CALIBRATION (CURRENT and POWER stay 0 despite non-zero shunt).
    if (*raw_current == 0u && *raw_power == 0u && *raw_shunt != 0u) {
      if (const auto res = restore_calibration(); !res.has_value()) {
        return std::unexpected(res.error());
      }
    }

    const auto shunt_uv = static_cast<std::int32_t>(static_cast<std::int16_t>(*raw_shunt)) * 10;
    const auto bus_mv = static_cast<std::uint16_t>((*raw_bus >> 3u) * 4u);
    const auto conversion_ready = (*raw_bus & kBusCnvrMask) != 0u;
    const auto overflow = (*raw_bus & kBusOvfMask) != 0u;

    const auto current_ua =
        static_cast<std::int64_t>(static_cast<std::int16_t>(*raw_current)) * static_cast<std::int64_t>(current_lsb_ua_);
    const auto power_uw =
        static_cast<std::uint64_t>(*raw_power) * std::uint64_t{20u} * static_cast<std::uint64_t>(current_lsb_ua_);

    return Ina219Reading{
        .shunt_uv = shunt_uv,
        .bus_mv = bus_mv,
        .current_ua = current_ua,
        .current_ma = current_ua / 1000,
        .power_uw = power_uw,
        .power_mw = power_uw / 1000u,
        .conversion_ready = conversion_ready,
        .overflow = overflow,
    };
  }

  [[nodiscard]] std::uint16_t calibration_reg() const noexcept { return calibration_reg_; }
  [[nodiscard]] std::uint32_t current_lsb_ua() const noexcept { return current_lsb_ua_; }
  [[nodiscard]] std::uint8_t address() const noexcept { return addr_; }

 private:
  static constexpr auto kRegConfig = std::uint8_t{0x00u};
  static constexpr auto kRegShuntVoltage = std::uint8_t{0x01u};
  static constexpr auto kRegBusVoltage = std::uint8_t{0x02u};
  static constexpr auto kRegPower = std::uint8_t{0x03u};
  static constexpr auto kRegCurrent = std::uint8_t{0x04u};
  static constexpr auto kRegCalibration = std::uint8_t{0x05u};

  static constexpr auto kBusOvfMask = std::uint16_t{0x0001u};
  static constexpr auto kBusCnvrMask = std::uint16_t{0x0002u};

  // Writes the settings again if the chip has lost them, which is NotReady: the next conversion is the first good one.
  [[nodiscard]] std::expected<void, SensorError> restore_calibration() noexcept {
    const auto cal_on_chip = detail::i2c_read_reg_be16(bus_, addr_, kRegCalibration);
    if (!cal_on_chip.has_value()) {
      return std::unexpected(to_sensor_error(cal_on_chip.error()));
    }
    if (*cal_on_chip != 0u) {
      return {};
    }
    if (const auto res = detail::i2c_write_reg_be16(bus_, addr_, kRegConfig, config_reg_); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    if (const auto res = detail::i2c_write_reg_be16(bus_, addr_, kRegCalibration, calibration_reg_); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    return std::unexpected(SensorError::NotReady);
  }

  BusT& bus_;
  std::uint8_t addr_ = kDefaultAddr;
  std::uint16_t config_reg_ = 0u;
  std::uint16_t calibration_reg_ = 0u;
  std::uint32_t current_lsb_ua_ = 100u;
};

}  // namespace drivers

#endif
