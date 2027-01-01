#ifndef CONSULATE_DRIVERS_BME280_COMPENSATION_HPP
#define CONSULATE_DRIVERS_BME280_COMPENSATION_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include "drivers/Concepts.hpp"

// Bosch's integer compensation formulas for Bme280.hpp: raw measurement bytes and trim values in, a reading out.

namespace drivers {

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

namespace detail {

// Three registers, most significant first, holding 20 bits at the top.
[[nodiscard]] constexpr std::int32_t bme280_adc20(std::byte msb, std::byte lsb, std::byte xlsb) noexcept {
  return static_cast<std::int32_t>((static_cast<std::uint32_t>(to_u8(msb)) << 12u) |
                                   (static_cast<std::uint32_t>(to_u8(lsb)) << 4u) |
                                   (static_cast<std::uint32_t>(to_u8(xlsb)) >> 4u));
}

// The temperature at full resolution, which the other two formulas also need.
[[nodiscard]] constexpr std::int64_t bme280_fine_temp(std::int32_t adc_t, const Bme280Calibration& calib) noexcept {
  const auto adc_t64 = static_cast<std::int64_t>(adc_t);
  const auto t1 = static_cast<std::int64_t>(calib.dig_t1);
  const auto t2 = static_cast<std::int64_t>(calib.dig_t2);
  const auto t3 = static_cast<std::int64_t>(calib.dig_t3);

  const auto var1 = (((adc_t64 >> 3) - (t1 * 2)) * t2) >> 11;
  const auto diff4 = (adc_t64 >> 4) - t1;
  const auto var2 = (((diff4 * diff4) >> 12) * t3) >> 14;
  return var1 + var2;
}

[[nodiscard]] constexpr std::uint32_t bme280_pressure_q24_8(std::int32_t adc_p, std::int32_t t_fine,
                                                            const Bme280Calibration& calib) noexcept {
  auto var1 = static_cast<std::int64_t>(t_fine) - 128000;
  auto var2 = var1 * var1 * static_cast<std::int64_t>(calib.dig_p6);
  var2 += (var1 * static_cast<std::int64_t>(calib.dig_p5)) * (std::int64_t{1} << 17);
  var2 += static_cast<std::int64_t>(calib.dig_p4) * (std::int64_t{1} << 35);
  var1 = ((var1 * var1 * static_cast<std::int64_t>(calib.dig_p3)) >> 8) +
         ((var1 * static_cast<std::int64_t>(calib.dig_p2)) * (std::int64_t{1} << 12));
  var1 = (((std::int64_t{1} << 47) + var1) * static_cast<std::int64_t>(calib.dig_p1)) >> 33;
  if (var1 == 0) {
    return 0u;
  }

  auto p = std::int64_t{1048576} - static_cast<std::int64_t>(adc_p);
  p = (((p * (std::int64_t{1} << 31)) - var2) * 3125) / var1;
  var1 = (static_cast<std::int64_t>(calib.dig_p9) * (p >> 13) * (p >> 13)) >> 25;
  var2 = (static_cast<std::int64_t>(calib.dig_p8) * p) >> 19;
  p = ((p + var1 + var2) >> 8) + (static_cast<std::int64_t>(calib.dig_p7) * 16);
  if (p < 0) {
    return 0u;
  }
  if (p > 0xffff'ffffLL) {
    return 0xffff'ffffu;
  }
  return static_cast<std::uint32_t>(p);
}

[[nodiscard]] constexpr std::uint32_t bme280_humidity_q22_10(std::int32_t adc_h, std::int32_t t_fine,
                                                             const Bme280Calibration& calib) noexcept {
  const auto v_x1_base = static_cast<std::int64_t>(t_fine) - 76800;
  const auto term_a = ((static_cast<std::int64_t>(adc_h) * (std::int64_t{1} << 14)) -
                       (static_cast<std::int64_t>(calib.dig_h4) * (std::int64_t{1} << 20)) -
                       (static_cast<std::int64_t>(calib.dig_h5) * v_x1_base) + 16384) >>
                      15;
  const auto term_b = ((((((v_x1_base * static_cast<std::int64_t>(calib.dig_h6)) >> 10) *
                          (((v_x1_base * static_cast<std::int64_t>(calib.dig_h3)) >> 11) + 32768)) >>
                         10) +
                        2097152) *
                           static_cast<std::int64_t>(calib.dig_h2) +
                       8192) >>
                      14;
  auto v_x1 = term_a * term_b;
  v_x1 -= ((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * static_cast<std::int64_t>(calib.dig_h1)) >> 4;
  if (v_x1 < 0) {
    v_x1 = 0;
  } else if (v_x1 > 419430400) {
    v_x1 = 419430400;
  }
  return static_cast<std::uint32_t>(v_x1 >> 12);
}

// `raw` is the data registers from 0xF7. A channel that was not measured reads as 0. The caller sets has_humidity.
[[nodiscard]] constexpr Bme280Reading bme280_compensate(const std::array<std::byte, 8>& raw,
                                                        const Bme280Calibration& calib, bool with_pressure,
                                                        bool with_humidity) noexcept {
  auto reading = Bme280Reading{};
  const auto t_fine64 = bme280_fine_temp(bme280_adc20(raw[3], raw[4], raw[5]), calib);
  const auto t_fine = static_cast<std::int32_t>(t_fine64);
  reading.temp_c_x100 = static_cast<std::int32_t>((t_fine64 * 5 + 128) >> 8);
  if (with_pressure) {
    reading.pressure_q24_8 = bme280_pressure_q24_8(bme280_adc20(raw[0], raw[1], raw[2]), t_fine, calib);
    reading.pressure_pa = static_cast<std::uint32_t>((static_cast<std::uint64_t>(reading.pressure_q24_8) + 128u) >> 8u);
  }
  if (with_humidity) {
    reading.humidity_pct_x1024 = bme280_humidity_q22_10(static_cast<std::int32_t>(read_u16_be(raw, 6u)), t_fine, calib);
  }
  return reading;
}

}  // namespace detail

}  // namespace drivers

#endif
