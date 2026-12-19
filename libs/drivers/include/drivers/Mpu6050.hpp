#ifndef CONSULATE_DRIVERS_MPU6050_HPP
#define CONSULATE_DRIVERS_MPU6050_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>

#include "drivers/Concepts.hpp"

// Portable, chip-agnostic InvenSense MPU-6050 6-axis IMU driver.
// Integer-only temperature and range scaling (zero floating-point, zero heap).

namespace drivers {

enum class Mpu6050AccelRange : std::uint8_t {
  G2 = 0u,
  G4 = 1u,
  G8 = 2u,
  G16 = 3u,
};

enum class Mpu6050GyroRange : std::uint8_t {
  Dps250 = 0u,
  Dps500 = 1u,
  Dps1000 = 2u,
  Dps2000 = 3u,
};

enum class Mpu6050Dlpf : std::uint8_t {
  Hz260 = 0u,
  Hz184 = 1u,
  Hz94 = 2u,
  Hz44 = 3u,
  Hz21 = 4u,
  Hz10 = 5u,
  Hz5 = 6u,
};

struct Mpu6050Config {
  Mpu6050AccelRange accel_range = Mpu6050AccelRange::G2;
  Mpu6050GyroRange gyro_range = Mpu6050GyroRange::Dps250;
  Mpu6050Dlpf dlpf = Mpu6050Dlpf::Hz44;
  std::uint8_t sample_rate_div = 0u;
};

struct Mpu6050Sample {
  std::int16_t accel_x = 0;
  std::int16_t accel_y = 0;
  std::int16_t accel_z = 0;
  std::int16_t raw_temp = 0;
  std::int16_t gyro_x = 0;
  std::int16_t gyro_y = 0;
  std::int16_t gyro_z = 0;
  std::int32_t temp_c_x100 = 0;  // Temperature in 0.01 degC (raw=0 -> 3653 = 36.53 C)
};

// Pure-integer accelerometer scaling to milli-g (mg): raw * 1000 / LSB_per_g.
[[nodiscard]] constexpr std::int32_t accel_to_mg(std::int16_t raw, Mpu6050AccelRange range) noexcept {
  const auto scaled = static_cast<std::int32_t>(raw) * 1000;
  switch (range) {
    case Mpu6050AccelRange::G2:
      return scaled / 16384;
    case Mpu6050AccelRange::G4:
      return scaled / 8192;
    case Mpu6050AccelRange::G8:
      return scaled / 4096;
    case Mpu6050AccelRange::G16:
      return scaled / 2048;
  }
  return 0;
}

// Pure-integer gyroscope scaling to milli-degrees/sec (mdps): raw * full_scale_mdps / 32768.
// Reduced fraction (250000/32768 = 15625/2048) fits in int32_t with power-of-two divisor.
[[nodiscard]] constexpr std::int32_t gyro_to_mdps(std::int16_t raw, Mpu6050GyroRange range) noexcept {
  const auto scaled = static_cast<std::int32_t>(raw) * 15625;
  switch (range) {
    case Mpu6050GyroRange::Dps250:
      return scaled / 2048;
    case Mpu6050GyroRange::Dps500:
      return scaled / 1024;
    case Mpu6050GyroRange::Dps1000:
      return scaled / 512;
    case Mpu6050GyroRange::Dps2000:
      return scaled / 256;
  }
  return 0;
}

template <I2cBus BusT>
class Mpu6050 {
 public:
  static constexpr auto kDefaultAddr = std::uint8_t{0x68u};
  static constexpr auto kSecondaryAddr = std::uint8_t{0x69u};
  static constexpr auto kWhoAmIExpected = std::uint8_t{0x68u};

  constexpr explicit Mpu6050(BusT& bus, std::uint8_t addr = kDefaultAddr) noexcept : bus_(bus), addr_(addr) {}

  Mpu6050(const Mpu6050&) = delete;
  Mpu6050& operator=(const Mpu6050&) = delete;

  [[nodiscard]] std::expected<void, SensorError> init(const Mpu6050Config& cfg = {}) noexcept {
    const auto who = detail::i2c_read_reg(bus_, addr_, kRegWhoAmI);
    if (!who.has_value()) {
      return std::unexpected(to_sensor_error(who.error()));
    }
    if (*who != kWhoAmIExpected) {
      return std::unexpected(SensorError::DeviceIdMismatch);
    }

    // Wake device and select PLL with X-axis gyroscope reference (SLEEP = 0, CLKSEL = 1).
    if (const auto res = detail::i2c_write_reg(bus_, addr_, kRegPwrMgmt1, kPwrMgmt1PllXGyro); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    if (const auto res = detail::i2c_write_reg(bus_, addr_, kRegSmplrtDiv, cfg.sample_rate_div); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    const auto dlpf_val = static_cast<std::uint8_t>(static_cast<std::uint8_t>(cfg.dlpf) & 0x07u);
    if (const auto res = detail::i2c_write_reg(bus_, addr_, kRegConfig, dlpf_val); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    const auto gyro_cfg = static_cast<std::uint8_t>((static_cast<std::uint8_t>(cfg.gyro_range) & 0x03u) << 3u);
    if (const auto res = detail::i2c_write_reg(bus_, addr_, kRegGyroConfig, gyro_cfg); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }
    const auto accel_cfg = static_cast<std::uint8_t>((static_cast<std::uint8_t>(cfg.accel_range) & 0x03u) << 3u);
    if (const auto res = detail::i2c_write_reg(bus_, addr_, kRegAccelConfig, accel_cfg); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }

    cfg_ = cfg;
    return {};
  }

  [[nodiscard]] std::expected<Mpu6050Sample, SensorError> read() noexcept {
    auto raw = std::array<std::byte, 14>{};
    if (const auto res = detail::i2c_read_regs(bus_, addr_, kRegAccelXoutH, raw); !res.has_value()) {
      return std::unexpected(to_sensor_error(res.error()));
    }

    const auto raw_temp = detail::read_i16_be(raw, 6u);
    const auto temp_c_x100 = (static_cast<std::int32_t>(raw_temp) * 100) / 340 + 3653;

    return Mpu6050Sample{
        .accel_x = detail::read_i16_be(raw, 0u),
        .accel_y = detail::read_i16_be(raw, 2u),
        .accel_z = detail::read_i16_be(raw, 4u),
        .raw_temp = raw_temp,
        .gyro_x = detail::read_i16_be(raw, 8u),
        .gyro_y = detail::read_i16_be(raw, 10u),
        .gyro_z = detail::read_i16_be(raw, 12u),
        .temp_c_x100 = temp_c_x100,
    };
  }

  [[nodiscard]] Mpu6050AccelRange accel_range() const noexcept { return cfg_.accel_range; }
  [[nodiscard]] Mpu6050GyroRange gyro_range() const noexcept { return cfg_.gyro_range; }
  [[nodiscard]] std::uint8_t address() const noexcept { return addr_; }

 private:
  static constexpr auto kRegSmplrtDiv = std::uint8_t{0x19u};
  static constexpr auto kRegConfig = std::uint8_t{0x1au};
  static constexpr auto kRegGyroConfig = std::uint8_t{0x1bu};
  static constexpr auto kRegAccelConfig = std::uint8_t{0x1cu};
  static constexpr auto kRegAccelXoutH = std::uint8_t{0x3bu};
  static constexpr auto kRegPwrMgmt1 = std::uint8_t{0x6bu};
  static constexpr auto kRegWhoAmI = std::uint8_t{0x75u};

  static constexpr auto kPwrMgmt1PllXGyro = std::uint8_t{0x01u};

  BusT& bus_;
  std::uint8_t addr_ = kDefaultAddr;
  Mpu6050Config cfg_{};
};

}  // namespace drivers

#endif
