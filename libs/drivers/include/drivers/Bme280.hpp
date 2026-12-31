#ifndef CONSULATE_DRIVERS_BME280_HPP
#define CONSULATE_DRIVERS_BME280_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "drivers/Concepts.hpp"

// Portable, chip-agnostic Bosch BME280 / BMP280 I2C environmental sensor driver.
// Uses Bosch's official integer-only compensation formulas (zero floating-point,
// zero heap allocation, zero signed-shift UB).

namespace drivers {

enum class Bme280Oversampling : std::uint8_t {
  Skipped = 0u,
  X1 = 1u,
  X2 = 2u,
  X4 = 3u,
  X8 = 4u,
  X16 = 5u,
};

enum class Bme280Mode : std::uint8_t {
  Sleep = 0u,
  Forced = 1u,
  Normal = 3u,
};

enum class Bme280Standby : std::uint8_t {
  Ms0_5 = 0u,
  Ms62_5 = 1u,
  Ms125 = 2u,
  Ms250 = 3u,
  Ms500 = 4u,
  Ms1000 = 5u,
  Ms10 = 6u,  // BME280 only: on a BMP280 these two codes mean 2000 ms and 4000 ms, so init() refuses them there
  Ms20 = 7u,
};

enum class Bme280Filter : std::uint8_t {
  Off = 0u,
  X2 = 1u,
  X4 = 2u,
  X8 = 3u,
  X16 = 4u,
};

struct Bme280Config {
  Bme280Oversampling temp_os = Bme280Oversampling::X1;
  Bme280Oversampling press_os = Bme280Oversampling::X1;
  Bme280Oversampling hum_os = Bme280Oversampling::X1;
  Bme280Mode mode = Bme280Mode::Normal;
  Bme280Standby standby = Bme280Standby::Ms250;
  Bme280Filter filter = Bme280Filter::Off;
};

struct Bme280Calibration {
  std::uint16_t dig_t1 = 0u;
  std::int16_t dig_t2 = 0;
  std::int16_t dig_t3 = 0;

  std::uint16_t dig_p1 = 0u;
  std::int16_t dig_p2 = 0;
  std::int16_t dig_p3 = 0;
  std::int16_t dig_p4 = 0;
  std::int16_t dig_p5 = 0;
  std::int16_t dig_p6 = 0;
  std::int16_t dig_p7 = 0;
  std::int16_t dig_p8 = 0;
  std::int16_t dig_p9 = 0;

  std::uint8_t dig_h1 = 0u;
  std::int16_t dig_h2 = 0;
  std::uint8_t dig_h3 = 0u;
  std::int16_t dig_h4 = 0;
  std::int16_t dig_h5 = 0;
  std::int8_t dig_h6 = 0;
};

struct Bme280Reading {
  std::int32_t temp_c_x100 = 0;           // Temperature in 0.01 degC (e.g. 2508 = 25.08 C)
  std::uint32_t pressure_pa = 0u;         // Rounded pressure in Pascals (e.g. 101325 Pa)
  std::uint32_t pressure_q24_8 = 0u;      // Raw Bosch Q24.8 pressure (divide by 256 for Pa)
  std::uint32_t humidity_pct_x1024 = 0u;  // Bosch Q22.10 %RH in [0, 102400]; 0 for BMP280
  bool has_humidity = false;
};

template <I2cBus BusT>
class Bme280 {
 public:
  static constexpr auto kDefaultAddr = std::uint8_t{0x76u};
  static constexpr auto kSecondaryAddr = std::uint8_t{0x77u};
  static constexpr auto kChipIdBme280 = std::uint8_t{0x60u};
  static constexpr auto kChipIdBmp280 = std::uint8_t{0x58u};

  constexpr explicit Bme280(BusT& bus, std::uint8_t addr = kDefaultAddr) noexcept : bus_(bus), addr_(addr) {}

  Bme280(const Bme280&) = delete;
  Bme280& operator=(const Bme280&) = delete;

  [[nodiscard]] std::expected<void, SensorError> init(const Bme280Config& cfg = {}) noexcept {
    initialized_ = false;

    if (const auto res = identify(cfg); !res.has_value()) {
      return res;
    }
    if (const auto res = wait_for_calibration(); !res.has_value()) {
      return res;
    }
    if (const auto res = read_temp_press_calibration(); !res.has_value()) {
      return res;
    }
    if (const auto res = has_humidity_ ? read_humidity_calibration() : Result{}; !res.has_value()) {
      return res;
    }
    cfg_ = cfg;
    if (const auto res = write_config(cfg); !res.has_value()) {
      return res;
    }

    initialized_ = true;
    return {};
  }

  [[nodiscard]] std::expected<bool, SensorError> is_measuring() noexcept {
    const auto status = detail::i2c_read_reg(bus_, addr_, kRegStatus);
    if (!status.has_value()) {
      return std::unexpected(to_sensor_error(status.error()));
    }
    return (*status & kStatusMeasuringMask) != 0u;
  }

  // Starts one measurement in forced mode. read() right afterwards returns the chip's reset value (0x80000, a plausible
  // reading with typical calibration): wait until is_measuring() is false first.
  [[nodiscard]] std::expected<void, SensorError> trigger_forced() noexcept {
    if (!initialized_) {
      return std::unexpected(SensorError::NotEnabled);
    }
    const auto ctrl_meas = make_ctrl_meas(cfg_.temp_os, cfg_.press_os, Bme280Mode::Forced);
    if (const auto res = detail::i2c_write_reg(bus_, addr_, kRegCtrlMeas, ctrl_meas); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    return {};
  }

  [[nodiscard]] std::expected<Bme280Reading, SensorError> read() noexcept {
    if (!initialized_) {
      return std::unexpected(SensorError::NotEnabled);
    }
    if (cfg_.temp_os == Bme280Oversampling::Skipped) {
      return std::unexpected(SensorError::InvalidData);
    }

    auto raw = std::array<std::byte, 8>{};
    const auto rx_len = has_humidity_ ? std::size_t{8u} : std::size_t{6u};
    const auto rx_span = std::span<std::byte>{raw.data(), rx_len};
    if (const auto res = detail::i2c_read_regs(bus_, addr_, kRegDataStart, rx_span); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }

    const auto adc_p = static_cast<std::int32_t>((static_cast<std::uint32_t>(detail::to_u8(raw[0])) << 12u) |
                                                 (static_cast<std::uint32_t>(detail::to_u8(raw[1])) << 4u) |
                                                 (static_cast<std::uint32_t>(detail::to_u8(raw[2])) >> 4u));
    const auto adc_t = static_cast<std::int32_t>((static_cast<std::uint32_t>(detail::to_u8(raw[3])) << 12u) |
                                                 (static_cast<std::uint32_t>(detail::to_u8(raw[4])) << 4u) |
                                                 (static_cast<std::uint32_t>(detail::to_u8(raw[5])) >> 4u));

    auto t_fine = std::int32_t{0};
    const auto temp_c_x100 = compensate_temp(adc_t, t_fine);

    auto pressure_q24_8 = std::uint32_t{0u};
    auto pressure_pa = std::uint32_t{0u};
    if (cfg_.press_os != Bme280Oversampling::Skipped) {
      pressure_q24_8 = compensate_pressure_q24_8(adc_p, t_fine);
      pressure_pa = static_cast<std::uint32_t>((static_cast<std::uint64_t>(pressure_q24_8) + 128u) >> 8u);
    }

    auto humidity_pct_x1024 = std::uint32_t{0u};
    if (has_humidity_ && cfg_.hum_os != Bme280Oversampling::Skipped) {
      const auto adc_h = static_cast<std::int32_t>((static_cast<std::uint32_t>(detail::to_u8(raw[6])) << 8u) |
                                                   static_cast<std::uint32_t>(detail::to_u8(raw[7])));
      humidity_pct_x1024 = compensate_humidity_q22_10(adc_h, t_fine);
    }

    return Bme280Reading{
        .temp_c_x100 = temp_c_x100,
        .pressure_pa = pressure_pa,
        .pressure_q24_8 = pressure_q24_8,
        .humidity_pct_x1024 = humidity_pct_x1024,
        .has_humidity = has_humidity_,
    };
  }

  [[nodiscard]] bool has_humidity() const noexcept { return has_humidity_; }
  [[nodiscard]] std::uint8_t chip_id() const noexcept { return chip_id_; }
  [[nodiscard]] std::uint8_t address() const noexcept { return addr_; }
  [[nodiscard]] const Bme280Calibration& calibration() const noexcept { return calib_; }

 private:
  static constexpr auto kRegCalibTpStart = std::uint8_t{0x88u};
  static constexpr auto kRegCalibH1 = std::uint8_t{0xa1u};
  static constexpr auto kRegId = std::uint8_t{0xd0u};
  static constexpr auto kRegCalibH2Start = std::uint8_t{0xe1u};
  static constexpr auto kRegCtrlHum = std::uint8_t{0xf2u};
  static constexpr auto kRegStatus = std::uint8_t{0xf3u};
  static constexpr auto kRegCtrlMeas = std::uint8_t{0xf4u};
  static constexpr auto kRegConfig = std::uint8_t{0xf5u};
  static constexpr auto kRegDataStart = std::uint8_t{0xf7u};

  static constexpr auto kStatusImUpdateMask = std::uint8_t{0x01u};
  static constexpr auto kStatusMeasuringMask = std::uint8_t{0x08u};
  // The chip needs up to 2 ms after power-on to copy its calibration (im_update). The poll has no timer, so the count
  // is what bounds the wait: 200 status reads are over 5 ms even at 1 MHz (about 30 us each) and about 60 ms at 100
  // kHz.
  static constexpr auto kMaxStatusPolls = std::uint8_t{200u};

  using Result = std::expected<void, SensorError>;

  [[nodiscard]] Result write_reg(std::uint8_t reg, std::uint8_t value) noexcept {
    if (const auto res = detail::i2c_write_reg(bus_, addr_, reg, value); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    return {};
  }

  // Finds out which of the two chips it is, and whether that one can do what `cfg` asks for.
  [[nodiscard]] Result identify(const Bme280Config& cfg) noexcept {
    const auto id = detail::i2c_read_reg(bus_, addr_, kRegId);
    if (!id.has_value()) {
      return std::unexpected(to_sensor_error(id.error()));
    }
    if (*id != kChipIdBme280 && *id != kChipIdBmp280) {
      return std::unexpected(SensorError::DeviceIdMismatch);
    }
    has_humidity_ = *id == kChipIdBme280;
    chip_id_ = *id;
    if (!has_humidity_ && (cfg.standby == Bme280Standby::Ms10 || cfg.standby == Bme280Standby::Ms20)) {
      return std::unexpected(SensorError::InvalidArg);  // the BMP280's t_sb codes 6 and 7 are 2 s and 4 s
    }
    return {};
  }

  // Waits for the NVM-to-image-register copy (status bit 0: im_update) to finish.
  [[nodiscard]] Result wait_for_calibration() noexcept {
    for (auto attempt = std::uint8_t{0u}; attempt < kMaxStatusPolls; ++attempt) {
      const auto status = detail::i2c_read_reg(bus_, addr_, kRegStatus);
      if (!status.has_value()) {
        return std::unexpected(to_sensor_error(status.error()));
      }
      if ((*status & kStatusImUpdateMask) == 0u) {
        return {};
      }
    }
    return std::unexpected(SensorError::NotReady);
  }

  // Trim registers 0x88..0x9F (24 bytes).
  [[nodiscard]] Result read_temp_press_calibration() noexcept {
    auto tp_buf = std::array<std::byte, 24>{};
    if (const auto res = detail::i2c_read_regs(bus_, addr_, kRegCalibTpStart, tp_buf); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    calib_ = Bme280Calibration{};
    calib_.dig_t1 = detail::read_u16_le(tp_buf, 0u);
    calib_.dig_t2 = detail::read_i16_le(tp_buf, 2u);
    calib_.dig_t3 = detail::read_i16_le(tp_buf, 4u);
    calib_.dig_p1 = detail::read_u16_le(tp_buf, 6u);
    calib_.dig_p2 = detail::read_i16_le(tp_buf, 8u);
    calib_.dig_p3 = detail::read_i16_le(tp_buf, 10u);
    calib_.dig_p4 = detail::read_i16_le(tp_buf, 12u);
    calib_.dig_p5 = detail::read_i16_le(tp_buf, 14u);
    calib_.dig_p6 = detail::read_i16_le(tp_buf, 16u);
    calib_.dig_p7 = detail::read_i16_le(tp_buf, 18u);
    calib_.dig_p8 = detail::read_i16_le(tp_buf, 20u);
    calib_.dig_p9 = detail::read_i16_le(tp_buf, 22u);
    return {};
  }

  [[nodiscard]] Result read_humidity_calibration() noexcept {
    const auto h1 = detail::i2c_read_reg(bus_, addr_, kRegCalibH1);
    if (!h1.has_value()) {
      return std::unexpected(to_sensor_error(h1.error()));
    }
    calib_.dig_h1 = *h1;

    auto h_buf = std::array<std::byte, 7>{};
    if (const auto res = detail::i2c_read_regs(bus_, addr_, kRegCalibH2Start, h_buf); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    calib_.dig_h2 = detail::read_i16_le(h_buf, 0u);
    calib_.dig_h3 = detail::to_u8(h_buf[2]);

    const auto e4 = detail::to_u8(h_buf[3]);
    const auto e5 = detail::to_u8(h_buf[4]);
    const auto e6 = detail::to_u8(h_buf[5]);
    const auto h4_u = static_cast<std::uint16_t>((static_cast<std::uint16_t>(e4) << 4u) | (e5 & 0x0fu));
    const auto h5_u = static_cast<std::uint16_t>((static_cast<std::uint16_t>(e6) << 4u) | ((e5 >> 4u) & 0x0fu));
    calib_.dig_h4 = detail::sign_extend_12(h4_u);
    calib_.dig_h5 = detail::sign_extend_12(h5_u);
    calib_.dig_h6 = static_cast<std::int8_t>(detail::to_u8(h_buf[6]));
    return {};
  }

  [[nodiscard]] Result write_config(const Bme280Config& cfg) noexcept {
    // Enter sleep mode before writing config (per datasheet, config writes in normal mode may be ignored).
    if (const auto res = write_reg(kRegCtrlMeas, 0x00u); !res.has_value()) {
      return res;
    }
    const auto config_reg = static_cast<std::uint8_t>((static_cast<std::uint8_t>(cfg.standby) << 5u) |
                                                      (static_cast<std::uint8_t>(cfg.filter) << 2u));
    if (const auto res = write_reg(kRegConfig, config_reg); !res.has_value()) {
      return res;
    }
    // Per Bosch datasheet: changes to ctrl_hum only take effect after writing ctrl_meas.
    if (has_humidity_) {
      const auto ctrl_hum = static_cast<std::uint8_t>(static_cast<std::uint8_t>(cfg.hum_os) & 0x07u);
      if (const auto res = write_reg(kRegCtrlHum, ctrl_hum); !res.has_value()) {
        return res;
      }
    }
    return write_reg(kRegCtrlMeas, make_ctrl_meas(cfg.temp_os, cfg.press_os, cfg.mode));
  }

  [[nodiscard]] static constexpr std::uint8_t make_ctrl_meas(Bme280Oversampling temp_os, Bme280Oversampling press_os,
                                                             Bme280Mode mode) noexcept {
    return static_cast<std::uint8_t>((static_cast<std::uint8_t>(temp_os) << 5u) |
                                     (static_cast<std::uint8_t>(press_os) << 2u) |
                                     (static_cast<std::uint8_t>(mode) & 0x03u));
  }

  [[nodiscard]] std::int32_t compensate_temp(std::int32_t adc_t, std::int32_t& t_fine) const noexcept {
    const auto adc_t64 = static_cast<std::int64_t>(adc_t);
    const auto t1 = static_cast<std::int64_t>(calib_.dig_t1);
    const auto t2 = static_cast<std::int64_t>(calib_.dig_t2);
    const auto t3 = static_cast<std::int64_t>(calib_.dig_t3);

    const auto var1 = (((adc_t64 >> 3) - (t1 * 2)) * t2) >> 11;
    const auto diff4 = (adc_t64 >> 4) - t1;
    const auto var2 = (((diff4 * diff4) >> 12) * t3) >> 14;
    const auto t_fine64 = var1 + var2;
    t_fine = static_cast<std::int32_t>(t_fine64);
    return static_cast<std::int32_t>((t_fine64 * 5 + 128) >> 8);
  }

  [[nodiscard]] std::uint32_t compensate_pressure_q24_8(std::int32_t adc_p, std::int32_t t_fine) const noexcept {
    auto var1 = static_cast<std::int64_t>(t_fine) - 128000;
    auto var2 = var1 * var1 * static_cast<std::int64_t>(calib_.dig_p6);
    var2 += (var1 * static_cast<std::int64_t>(calib_.dig_p5)) * (std::int64_t{1} << 17);
    var2 += static_cast<std::int64_t>(calib_.dig_p4) * (std::int64_t{1} << 35);
    var1 = ((var1 * var1 * static_cast<std::int64_t>(calib_.dig_p3)) >> 8) +
           ((var1 * static_cast<std::int64_t>(calib_.dig_p2)) * (std::int64_t{1} << 12));
    var1 = (((std::int64_t{1} << 47) + var1) * static_cast<std::int64_t>(calib_.dig_p1)) >> 33;
    if (var1 == 0) {
      return 0u;
    }

    auto p = std::int64_t{1048576} - static_cast<std::int64_t>(adc_p);
    p = (((p * (std::int64_t{1} << 31)) - var2) * 3125) / var1;
    var1 = (static_cast<std::int64_t>(calib_.dig_p9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (static_cast<std::int64_t>(calib_.dig_p8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (static_cast<std::int64_t>(calib_.dig_p7) * 16);
    if (p < 0) {
      return 0u;
    }
    if (p > 0xffff'ffffLL) {
      return 0xffff'ffffu;
    }
    return static_cast<std::uint32_t>(p);
  }

  [[nodiscard]] std::uint32_t compensate_humidity_q22_10(std::int32_t adc_h, std::int32_t t_fine) const noexcept {
    const auto v_x1_base = static_cast<std::int64_t>(t_fine) - 76800;
    const auto term_a = ((static_cast<std::int64_t>(adc_h) * (std::int64_t{1} << 14)) -
                         (static_cast<std::int64_t>(calib_.dig_h4) * (std::int64_t{1} << 20)) -
                         (static_cast<std::int64_t>(calib_.dig_h5) * v_x1_base) + 16384) >>
                        15;
    const auto term_b = ((((((v_x1_base * static_cast<std::int64_t>(calib_.dig_h6)) >> 10) *
                            (((v_x1_base * static_cast<std::int64_t>(calib_.dig_h3)) >> 11) + 32768)) >>
                           10) +
                          2097152) *
                             static_cast<std::int64_t>(calib_.dig_h2) +
                         8192) >>
                        14;
    auto v_x1 = term_a * term_b;
    v_x1 -= ((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * static_cast<std::int64_t>(calib_.dig_h1)) >> 4;
    if (v_x1 < 0) {
      v_x1 = 0;
    } else if (v_x1 > 419430400) {
      v_x1 = 419430400;
    }
    return static_cast<std::uint32_t>(v_x1 >> 12);
  }

  BusT& bus_;
  std::uint8_t addr_ = kDefaultAddr;
  std::uint8_t chip_id_ = 0u;
  bool initialized_ = false;
  bool has_humidity_ = false;
  Bme280Config cfg_{};
  Bme280Calibration calib_{};
};

}  // namespace drivers

#endif
