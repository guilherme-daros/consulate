#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "drivers/Bme280.hpp"
#include "drivers/Concepts.hpp"
#include "drivers/Ina219.hpp"
#include "drivers/Lcd1602.hpp"
#include "drivers/Max7219.hpp"
#include "drivers/Mpu6050.hpp"
#include "drivers/Ssd1306.hpp"

namespace {

// --- Generic Mocks (100% chip-agnostic) ---

struct MockI2cNoWriteRead {
  struct WriteRec {
    std::uint8_t addr = 0u;
    std::vector<std::uint8_t> data{};
  };

  std::vector<WriteRec> writes{};
  std::vector<std::uint8_t> next_read{};
  std::optional<drivers::BusError> write_error{};
  std::optional<drivers::BusError> read_error{};
  std::optional<std::size_t> short_write_len{};
  std::optional<std::size_t> short_read_len{};
  std::size_t write_calls = 0u;
  std::size_t read_calls = 0u;

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr,
                                                                    std::span<const std::byte> tx) noexcept {
    ++write_calls;
    if (write_error.has_value()) {
      return std::unexpected(*write_error);
    }
    auto bytes = std::vector<std::uint8_t>{};
    bytes.reserve(tx.size());
    for (const auto b : tx) {
      bytes.push_back(std::to_integer<std::uint8_t>(b));
    }
    writes.push_back(WriteRec{.addr = addr, .data = std::move(bytes)});
    return short_write_len.value_or(tx.size());
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t /*addr*/,
                                                                   std::span<std::byte> rx) noexcept {
    ++read_calls;
    if (read_error.has_value()) {
      return std::unexpected(*read_error);
    }
    for (auto i = std::size_t{0u}; i < rx.size(); ++i) {
      const auto val = i < next_read.size() ? next_read[i] : std::uint8_t{0u};
      rx[i] = std::byte{val};
    }
    return short_read_len.value_or(rx.size());
  }
};

static_assert(drivers::I2cBus<MockI2cNoWriteRead>);

// Register-mapped I2C mock supporting write_read() (repeated-START) + write/read logging.
struct MockRegisterI2c {
  struct RegWrite {
    std::uint8_t addr = 0u;
    std::vector<std::uint8_t> bytes{};
  };

  std::array<std::uint8_t, 256> regs{};
  std::vector<RegWrite> write_log{};
  std::vector<std::pair<std::uint8_t, std::size_t>> read_log{};
  std::optional<drivers::BusError> forced_error{};
  std::optional<std::size_t> short_write_len{};
  std::optional<std::size_t> short_read_len{};
  std::uint8_t expected_addr = 0u;
  bool check_addr = false;
  std::uint8_t last_reg = 0u;
  std::size_t write_read_calls = 0u;
  std::size_t write_calls = 0u;
  std::size_t read_calls = 0u;

  // Optional sequence of values returned for successive reads of a single status register.
  std::optional<std::uint8_t> seq_reg{};
  std::vector<std::uint8_t> seq_values{};
  std::size_t seq_index = 0u;

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr,
                                                                    std::span<const std::byte> tx) noexcept {
    ++write_calls;
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    if (check_addr && addr != expected_addr) {
      return std::unexpected(drivers::BusError::NackAddress);
    }
    auto bytes = std::vector<std::uint8_t>{};
    bytes.reserve(tx.size());
    for (const auto b : tx) {
      bytes.push_back(std::to_integer<std::uint8_t>(b));
    }
    if (!bytes.empty()) {
      last_reg = bytes[0];
      if (bytes.size() >= 2u) {
        for (auto i = std::size_t{1u}; i < bytes.size(); ++i) {
          regs[static_cast<std::uint8_t>(last_reg + i - 1u)] = bytes[i];
        }
      }
    }
    write_log.push_back(RegWrite{.addr = addr, .bytes = std::move(bytes)});
    return short_write_len.value_or(tx.size());
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t addr,
                                                                   std::span<std::byte> rx) noexcept {
    ++read_calls;
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    if (check_addr && addr != expected_addr) {
      return std::unexpected(drivers::BusError::NackAddress);
    }
    fill_from_regs(last_reg, rx);
    return short_read_len.value_or(rx.size());
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(std::uint8_t addr,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx) noexcept {
    ++write_read_calls;
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    if (check_addr && addr != expected_addr) {
      return std::unexpected(drivers::BusError::NackAddress);
    }
    if (!tx.empty()) {
      last_reg = std::to_integer<std::uint8_t>(tx[0]);
    }
    read_log.emplace_back(last_reg, rx.size());
    fill_from_regs(last_reg, rx);
    return short_read_len.value_or(rx.size());
  }

  void set_u16_le(std::uint8_t reg, std::uint16_t val) noexcept {
    regs[reg] = static_cast<std::uint8_t>(val & 0xffu);
    regs[static_cast<std::uint8_t>(reg + 1u)] = static_cast<std::uint8_t>((val >> 8u) & 0xffu);
  }

  void set_i16_le(std::uint8_t reg, std::int16_t val) noexcept { set_u16_le(reg, static_cast<std::uint16_t>(val)); }

  void set_u16_be(std::uint8_t reg, std::uint16_t val) noexcept {
    regs[reg] = static_cast<std::uint8_t>((val >> 8u) & 0xffu);
    regs[static_cast<std::uint8_t>(reg + 1u)] = static_cast<std::uint8_t>(val & 0xffu);
  }

  void set_i16_be(std::uint8_t reg, std::int16_t val) noexcept { set_u16_be(reg, static_cast<std::uint16_t>(val)); }

 private:
  void fill_from_regs(std::uint8_t start_reg, std::span<std::byte> rx) noexcept {
    for (auto i = std::size_t{0u}; i < rx.size(); ++i) {
      const auto reg = static_cast<std::uint8_t>(start_reg + i);
      if (seq_reg.has_value() && reg == *seq_reg && !seq_values.empty()) {
        const auto idx = seq_index < seq_values.size() ? seq_index : (seq_values.size() - 1u);
        rx[i] = std::byte{seq_values[idx]};
        ++seq_index;
      } else {
        rx[i] = std::byte{regs[reg]};
      }
    }
  }
};

static_assert(drivers::I2cBus<MockRegisterI2c>);

// INA219 stores 16-bit words per register address (register index 0x00..0x05), not byte-addressed.
struct MockWordRegI2c {
  std::array<std::uint16_t, 8> regs{};
  std::vector<std::pair<std::uint8_t, std::uint16_t>> writes{};
  std::optional<drivers::BusError> forced_error{};
  std::uint8_t expected_addr = 0x40u;
  bool ignore_writes = false;  // a device that ACKs but has no such registers (not an INA219)

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr,
                                                                    std::span<const std::byte> tx) noexcept {
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    if (addr != expected_addr) {
      return std::unexpected(drivers::BusError::NackAddress);
    }
    if (tx.size() == 3u && !ignore_writes) {
      const auto reg = std::to_integer<std::uint8_t>(tx[0]);
      const auto hi = static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(tx[1]));
      const auto lo = static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(tx[2]));
      const auto word = static_cast<std::uint16_t>((hi << 8u) | lo);
      if (reg < regs.size()) {
        regs[reg] = word;
      }
      writes.emplace_back(reg, word);
    }
    return tx.size();
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t /*addr*/,
                                                                   std::span<std::byte> /*rx*/) noexcept {
    return std::unexpected(drivers::BusError::InvalidArg);
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(std::uint8_t addr,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx) noexcept {
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    if (addr != expected_addr) {
      return std::unexpected(drivers::BusError::NackAddress);
    }
    if (tx.empty() || rx.size() != 2u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    const auto reg = std::to_integer<std::uint8_t>(tx[0]);
    const auto word = reg < regs.size() ? regs[reg] : std::uint16_t{0u};
    rx[0] = std::byte{static_cast<std::uint8_t>((word >> 8u) & 0xffu)};
    rx[1] = std::byte{static_cast<std::uint8_t>(word & 0xffu)};
    return rx.size();
  }
};

static_assert(drivers::I2cBus<MockWordRegI2c>);

struct MockCsPin {
  bool initialized = false;
  bool level = false;
  std::vector<bool> transitions{};

  void init_output(bool initial_high) noexcept {
    initialized = true;
    level = initial_high;
    transitions.push_back(initial_high);
  }

  void write(bool high) noexcept {
    level = high;
    transitions.push_back(high);
  }

  void toggle() noexcept { write(!level); }

  [[nodiscard]] bool read_out() const noexcept { return level; }
};

static_assert(drivers::OutputPin<MockCsPin>);

struct MockSpiBus {
  struct TxRecord {
    std::vector<std::uint8_t> bytes{};
    bool cs_level_during_tx = true;
  };

  MockCsPin* cs_observer = nullptr;
  std::vector<TxRecord> tx_log{};
  std::optional<drivers::BusError> forced_error{};
  std::optional<std::size_t> short_write_len{};

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> transfer(std::span<const std::byte> tx,
                                                                       std::span<std::byte> rx) noexcept {
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    for (auto& b : rx) {
      b = std::byte{0u};
    }
    return write(tx);
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::span<const std::byte> tx) noexcept {
    if (forced_error.has_value()) {
      return std::unexpected(*forced_error);
    }
    auto bytes = std::vector<std::uint8_t>{};
    bytes.reserve(tx.size());
    for (const auto b : tx) {
      bytes.push_back(std::to_integer<std::uint8_t>(b));
    }
    const auto cs_lvl = cs_observer != nullptr ? cs_observer->level : true;
    tx_log.push_back(TxRecord{.bytes = std::move(bytes), .cs_level_during_tx = cs_lvl});
    return short_write_len.value_or(tx.size());
  }
};

static_assert(drivers::SpiBus<MockSpiBus>);

struct MockDelayTimer {
  mutable std::uint64_t elapsed_us = 0u;
  mutable std::vector<std::uint32_t> waits{};

  [[nodiscard]] std::uint64_t now_us() const noexcept { return elapsed_us; }

  void busy_wait_us(std::uint32_t us) const noexcept {
    elapsed_us += us;
    waits.push_back(us);
  }
};

static_assert(drivers::DelayTimer<MockDelayTimer>);

// Helper to populate Bosch BME280 datasheet §4.2.3 reference calibration values.
void populate_bosch_reference_bme280(MockRegisterI2c& bus) {
  bus.regs[0xd0u] = 0x60u;  // BME280
  bus.regs[0xf3u] = 0x00u;  // im_update = 0

  bus.set_u16_le(0x88u, 27504u);  // dig_T1
  bus.set_i16_le(0x8au, 26435);   // dig_T2
  bus.set_i16_le(0x8cu, -1000);   // dig_T3
  bus.set_u16_le(0x8eu, 36477u);  // dig_P1
  bus.set_i16_le(0x90u, -10685);  // dig_P2
  bus.set_i16_le(0x92u, 3024);    // dig_P3
  bus.set_i16_le(0x94u, 2855);    // dig_P4
  bus.set_i16_le(0x96u, 140);     // dig_P5
  bus.set_i16_le(0x98u, -7);      // dig_P6
  bus.set_i16_le(0x9au, 15500);   // dig_P7
  bus.set_i16_le(0x9cu, -14600);  // dig_P8
  bus.set_i16_le(0x9eu, 6000);    // dig_P9

  bus.regs[0xa1u] = 75u;       // dig_H1
  bus.set_i16_le(0xe1u, 361);  // dig_H2
  bus.regs[0xe3u] = 0u;        // dig_H3
  // dig_H4 = 334 (0x14E), dig_H5 = 50 (0x032)
  bus.regs[0xe4u] = 0x14u;  // H4[11:4]
  bus.regs[0xe5u] = 0x2eu;  // H5[3:0]=0x2 (upper), H4[3:0]=0xE (lower)
  bus.regs[0xe6u] = 0x03u;  // H5[11:4]
  bus.regs[0xe7u] = 30u;    // dig_H6
}

void set_bme280_raw_adc(MockRegisterI2c& bus, std::uint32_t adc_p, std::uint32_t adc_t, std::uint16_t adc_h) {
  bus.regs[0xf7u] = static_cast<std::uint8_t>((adc_p >> 12u) & 0xffu);
  bus.regs[0xf8u] = static_cast<std::uint8_t>((adc_p >> 4u) & 0xffu);
  bus.regs[0xf9u] = static_cast<std::uint8_t>((adc_p & 0x0fu) << 4u);
  bus.regs[0xfau] = static_cast<std::uint8_t>((adc_t >> 12u) & 0xffu);
  bus.regs[0xfbu] = static_cast<std::uint8_t>((adc_t >> 4u) & 0xffu);
  bus.regs[0xfcu] = static_cast<std::uint8_t>((adc_t & 0x0fu) << 4u);
  bus.regs[0xfdu] = static_cast<std::uint8_t>((adc_h >> 8u) & 0xffu);
  bus.regs[0xfeu] = static_cast<std::uint8_t>(adc_h & 0xffu);
}

// Decodes PCF8574 write bytes into latched (rs, nibble) events on EN falling edge.
struct LcdNibbleEvent {
  bool rs = false;
  bool backlight = false;
  std::uint8_t nibble = 0u;  // Upper nibble in bits [7:4]
};

std::vector<LcdNibbleEvent> decode_lcd_nibbles(const std::vector<MockRegisterI2c::RegWrite>& writes) {
  auto events = std::vector<LcdNibbleEvent>{};
  auto prev_en = false;
  auto prev_byte = std::uint8_t{0u};
  for (const auto& w : writes) {
    if (w.bytes.size() != 1u) {
      continue;
    }
    const auto cur = w.bytes[0];
    const auto cur_en = (cur & 0x04u) != 0u;
    if (prev_en && !cur_en) {
      events.push_back(LcdNibbleEvent{
          .rs = (prev_byte & 0x01u) != 0u,
          .backlight = (prev_byte & 0x08u) != 0u,
          .nibble = static_cast<std::uint8_t>(prev_byte & 0xf0u),
      });
    }
    prev_en = cur_en;
    prev_byte = cur;
  }
  return events;
}

}  // namespace

// ============================================================================
// 1. Concepts: drivers::i2c_write_read dispatch & fallback
// ============================================================================

TEST(DriversConceptsTest, I2cWriteReadUsesRepeatedStartWhenAvailable) {
  auto bus = MockRegisterI2c{};
  bus.regs[0x42u] = 0xabu;
  bus.regs[0x43u] = 0xcdu;

  const auto tx = std::array<std::byte, 1>{std::byte{0x42u}};
  auto rx = std::array<std::byte, 2>{};
  const auto res = drivers::i2c_write_read(bus, 0x50u, tx, rx);

  ASSERT_TRUE(res.has_value());
  EXPECT_EQ(*res, 2u);
  EXPECT_EQ(bus.write_read_calls, 1u);
  EXPECT_EQ(bus.write_calls, 0u);
  EXPECT_EQ(bus.read_calls, 0u);
  EXPECT_EQ(std::to_integer<std::uint8_t>(rx[0]), 0xabu);
  EXPECT_EQ(std::to_integer<std::uint8_t>(rx[1]), 0xcdu);
}

TEST(DriversConceptsTest, I2cWriteReadFallsBackToWriteThenRead) {
  auto bus = MockI2cNoWriteRead{};
  bus.next_read = {0x12u, 0x34u};

  const auto tx = std::array<std::byte, 1>{std::byte{0x0fu}};
  auto rx = std::array<std::byte, 2>{};
  const auto res = drivers::i2c_write_read(bus, 0x50u, tx, rx);

  ASSERT_TRUE(res.has_value());
  EXPECT_EQ(*res, 2u);
  EXPECT_EQ(bus.write_calls, 1u);
  EXPECT_EQ(bus.read_calls, 1u);
  ASSERT_EQ(bus.writes.size(), 1u);
  EXPECT_EQ(bus.writes[0].addr, 0x50u);
  EXPECT_EQ(bus.writes[0].data, (std::vector<std::uint8_t>{0x0fu}));
  EXPECT_EQ(std::to_integer<std::uint8_t>(rx[0]), 0x12u);
  EXPECT_EQ(std::to_integer<std::uint8_t>(rx[1]), 0x34u);
}

TEST(DriversConceptsTest, I2cWriteReadPropagatesWriteAndReadErrors) {
  auto bus = MockI2cNoWriteRead{};
  bus.write_error = drivers::BusError::NackAddress;

  const auto tx = std::array<std::byte, 1>{std::byte{0x01u}};
  auto rx = std::array<std::byte, 1>{};
  const auto wr_err = drivers::i2c_write_read(bus, 0x50u, tx, rx);
  ASSERT_FALSE(wr_err.has_value());
  EXPECT_EQ(wr_err.error(), drivers::BusError::NackAddress);
  EXPECT_EQ(bus.read_calls, 0u);

  bus.write_error.reset();
  bus.read_error = drivers::BusError::Timeout;
  const auto rd_err = drivers::i2c_write_read(bus, 0x50u, tx, rx);
  ASSERT_FALSE(rd_err.has_value());
  EXPECT_EQ(rd_err.error(), drivers::BusError::Timeout);
}

TEST(DriversConceptsTest, RejectsShortWritesAndShortReads) {
  const auto tx = std::array<std::byte, 2>{std::byte{0x01u}, std::byte{0x02u}};
  auto rx = std::array<std::byte, 2>{};

  // Repeated-START path short read -> Timeout
  auto reg_bus = MockRegisterI2c{};
  reg_bus.short_read_len = 1u;
  const auto short_rr = drivers::i2c_write_read(reg_bus, 0x50u, tx, rx);
  ASSERT_FALSE(short_rr.has_value());
  EXPECT_EQ(short_rr.error(), drivers::BusError::Timeout);

  // Fallback path short write -> NackData (read must not run)
  auto fb_bus = MockI2cNoWriteRead{};
  fb_bus.short_write_len = 1u;
  const auto short_wr = drivers::i2c_write_read(fb_bus, 0x50u, tx, rx);
  ASSERT_FALSE(short_wr.has_value());
  EXPECT_EQ(short_wr.error(), drivers::BusError::NackData);
  EXPECT_EQ(fb_bus.read_calls, 0u);

  // Fallback path short read -> Timeout
  fb_bus.short_write_len.reset();
  fb_bus.short_read_len = 1u;
  const auto short_rd = drivers::i2c_write_read(fb_bus, 0x50u, tx, rx);
  ASSERT_FALSE(short_rd.has_value());
  EXPECT_EQ(short_rd.error(), drivers::BusError::Timeout);

  // i2c_write_all rejects short write -> NackData
  reg_bus.short_write_len = 1u;
  const auto short_all = drivers::detail::i2c_write_all(reg_bus, 0x50u, tx);
  ASSERT_FALSE(short_all.has_value());
  EXPECT_EQ(short_all.error(), drivers::BusError::NackData);
}

// ============================================================================
// 2. BME280 / BMP280 Environmental Sensor
// ============================================================================

TEST(DriversBme280Test, BoschReferenceCompensationVector) {
  auto bus = MockRegisterI2c{};
  bus.expected_addr = drivers::Bme280<MockRegisterI2c>::kDefaultAddr;
  bus.check_addr = true;
  populate_bosch_reference_bme280(bus);
  set_bme280_raw_adc(bus, 415148u, 519888u, 26850u);

  auto sensor = drivers::Bme280{bus};
  ASSERT_TRUE(sensor.init().has_value());
  EXPECT_TRUE(sensor.has_humidity());
  EXPECT_EQ(sensor.chip_id(), 0x60u);

  // Verify ctrl_hum (0xF2) was written BEFORE final ctrl_meas (0xF4).
  auto ctrl_hum_pos = std::optional<std::size_t>{};
  auto last_ctrl_meas_pos = std::optional<std::size_t>{};
  for (auto i = std::size_t{0u}; i < bus.write_log.size(); ++i) {
    if (!bus.write_log[i].bytes.empty()) {
      if (bus.write_log[i].bytes[0] == 0xf2u) {
        ctrl_hum_pos = i;
      } else if (bus.write_log[i].bytes[0] == 0xf4u) {
        last_ctrl_meas_pos = i;
      }
    }
  }
  ASSERT_TRUE(ctrl_hum_pos.has_value());
  ASSERT_TRUE(last_ctrl_meas_pos.has_value());
  EXPECT_LT(*ctrl_hum_pos, *last_ctrl_meas_pos);

  const auto reading = sensor.read();
  ASSERT_TRUE(reading.has_value());
  EXPECT_EQ(reading->temp_c_x100, 2508);          // 25.08 degC (Bosch float ref: 25.082 C)
  EXPECT_EQ(reading->pressure_q24_8, 25767233u);  // 100653.25 Pa in Q24.8 (Bosch float ref: 100653.27 Pa)
  EXPECT_EQ(reading->pressure_pa, 100653u);
  EXPECT_TRUE(reading->has_humidity);
  EXPECT_EQ(reading->humidity_pct_x1024, 30545u);  // 29.83% RH in Q22.10 (Bosch float ref: 29.833% RH)
}

TEST(DriversBme280Test, NegativeSigned12BitHumidityTrimUnpacking) {
  auto bus = MockRegisterI2c{};
  populate_bosch_reference_bme280(bus);
  // Pack dig_H4 = -341 (12-bit two's complement = 4096 - 341 = 3755 = 0xEAB)
  // Pack dig_H5 = -50  (12-bit two's complement = 4096 - 50  = 4046 = 0xFCE)
  bus.regs[0xe4u] = 0xeau;  // H4[11:4]
  bus.regs[0xe5u] = 0xebu;  // H5[3:0] = 0xE (upper nibble), H4[3:0] = 0xB (lower nibble)
  bus.regs[0xe6u] = 0xfcu;  // H5[11:4]
  bus.regs[0xe7u] = static_cast<std::uint8_t>(static_cast<std::int8_t>(-15));

  auto sensor = drivers::Bme280{bus};
  ASSERT_TRUE(sensor.init().has_value());
  EXPECT_EQ(sensor.calibration().dig_h4, -341);
  EXPECT_EQ(sensor.calibration().dig_h5, -50);
  EXPECT_EQ(sensor.calibration().dig_h6, -15);
}

TEST(DriversBme280Test, Bmp280RefusesTheStandbyCodesThatMeanSecondsThere) {
  auto bus = MockRegisterI2c{};
  populate_bosch_reference_bme280(bus);
  bus.regs[0xd0u] = 0x58u;  // BMP280: t_sb 6 and 7 are 2 s and 4 s, not 10 ms and 20 ms
  for (const auto standby : {drivers::Bme280Standby::Ms10, drivers::Bme280Standby::Ms20}) {
    auto sensor = drivers::Bme280{bus};
    const auto res = sensor.init({.standby = standby});
    ASSERT_FALSE(res.has_value());
    EXPECT_EQ(res.error(), drivers::SensorError::InvalidArg);
  }
  bus.regs[0xd0u] = 0x60u;  // on a BME280 they are 10 ms and 20 ms
  auto bme = drivers::Bme280{bus};
  EXPECT_TRUE(bme.init({.standby = drivers::Bme280Standby::Ms10}).has_value());
}

TEST(DriversBme280Test, Bmp280SkipsHumidityAndReadsSixBytes) {
  auto bus = MockRegisterI2c{};
  populate_bosch_reference_bme280(bus);
  bus.regs[0xd0u] = 0x58u;  // BMP280
  set_bme280_raw_adc(bus, 415148u, 519888u, 0xffffu);

  auto sensor = drivers::Bme280{bus};
  ASSERT_TRUE(sensor.init().has_value());
  EXPECT_FALSE(sensor.has_humidity());
  EXPECT_EQ(sensor.chip_id(), 0x58u);

  // Ensure ctrl_hum (0xF2) was never written for BMP280.
  for (const auto& w : bus.write_log) {
    ASSERT_FALSE(w.bytes.empty());
    EXPECT_NE(w.bytes[0], 0xf2u);
  }

  bus.read_log.clear();
  const auto reading = sensor.read();
  ASSERT_TRUE(reading.has_value());
  ASSERT_EQ(bus.read_log.size(), 1u);
  EXPECT_EQ(bus.read_log[0].first, 0xf7u);
  EXPECT_EQ(bus.read_log[0].second, 6u);
  EXPECT_EQ(reading->temp_c_x100, 2508);
  EXPECT_EQ(reading->pressure_pa, 100653u);
  EXPECT_FALSE(reading->has_humidity);
  EXPECT_EQ(reading->humidity_pct_x1024, 0u);
}

TEST(DriversBme280Test, RejectsWrongChipIdAndStuckImUpdateAndSkippedAdc) {
  auto bus = MockRegisterI2c{};
  bus.regs[0xd0u] = 0x42u;
  auto sensor = drivers::Bme280{bus};
  const auto bad_id = sensor.init();
  ASSERT_FALSE(bad_id.has_value());
  EXPECT_EQ(bad_id.error(), drivers::SensorError::DeviceIdMismatch);

  // Stuck im_update = 1
  populate_bosch_reference_bme280(bus);
  bus.regs[0xf3u] = 0x01u;
  const auto not_ready = sensor.init();
  ASSERT_FALSE(not_ready.has_value());
  EXPECT_EQ(not_ready.error(), drivers::SensorError::NotReady);

  // im_update clears after 3 polls -> succeeds
  bus.seq_reg = 0xf3u;
  bus.seq_values = {0x01u, 0x01u, 0x01u, 0x00u};
  bus.seq_index = 0u;
  ASSERT_TRUE(sensor.init().has_value());
  EXPECT_EQ(bus.seq_index, 4u);

  // Valid mid-scale ADC readings 0x80000 / 0x8000 MUST succeed when oversampling is enabled!
  // On Bosch reference trim, adc_T = 0x80000 (524288) -> +26.46 degC (2646).
  set_bme280_raw_adc(bus, 0x80000u, 0x80000u, 0x8000u);
  const auto midscale = sensor.read();
  ASSERT_TRUE(midscale.has_value());
  EXPECT_EQ(midscale->temp_c_x100, 2646);
  EXPECT_GT(midscale->pressure_pa, 0u);
  EXPECT_GT(midscale->humidity_pct_x1024, 0u);

  // Configured temp_os == Skipped -> InvalidData
  bus.seq_reg.reset();
  bus.regs[0xf3u] = 0x00u;
  ASSERT_TRUE(sensor.init({.temp_os = drivers::Bme280Oversampling::Skipped}).has_value());
  const auto skipped_t = sensor.read();
  ASSERT_FALSE(skipped_t.has_value());
  EXPECT_EQ(skipped_t.error(), drivers::SensorError::InvalidData);
}

TEST(DriversBme280Test, UninitializedSkippedChannelsIsMeasuringAndExtremeTempNoOverflow) {
  auto bus = MockRegisterI2c{};
  populate_bosch_reference_bme280(bus);
  auto sensor = drivers::Bme280{bus};

  // read() and trigger_forced() before init() return NotEnabled
  const auto uninit_read = sensor.read();
  ASSERT_FALSE(uninit_read.has_value());
  EXPECT_EQ(uninit_read.error(), drivers::SensorError::NotEnabled);
  const auto uninit_trig = sensor.trigger_forced();
  ASSERT_FALSE(uninit_trig.has_value());
  EXPECT_EQ(uninit_trig.error(), drivers::SensorError::NotEnabled);

  // press_os == Skipped zeroes only pressure; hum_os == Skipped zeroes only humidity
  set_bme280_raw_adc(bus, 415148u, 519888u, 26850u);
  ASSERT_TRUE(sensor.init({.press_os = drivers::Bme280Oversampling::Skipped}).has_value());
  const auto no_press = sensor.read();
  ASSERT_TRUE(no_press.has_value());
  EXPECT_EQ(no_press->temp_c_x100, 2508);
  EXPECT_EQ(no_press->pressure_pa, 0u);
  EXPECT_EQ(no_press->pressure_q24_8, 0u);
  EXPECT_EQ(no_press->humidity_pct_x1024, 30545u);

  ASSERT_TRUE(sensor.init({.hum_os = drivers::Bme280Oversampling::Skipped}).has_value());
  const auto no_hum = sensor.read();
  ASSERT_TRUE(no_hum.has_value());
  EXPECT_EQ(no_hum->temp_c_x100, 2508);
  EXPECT_EQ(no_hum->pressure_pa, 100653u);
  EXPECT_EQ(no_hum->humidity_pct_x1024, 0u);

  // is_measuring() reflects status register (0xF3) bit 3 (0x08)
  bus.regs[0xf3u] = 0x08u;
  const auto busy = sensor.is_measuring();
  ASSERT_TRUE(busy.has_value());
  EXPECT_TRUE(*busy);
  bus.regs[0xf3u] = 0x00u;
  const auto idle = sensor.is_measuring();
  ASSERT_TRUE(idle.has_value());
  EXPECT_FALSE(*idle);

  // Extreme 20-bit/16-bit trim & ADC inputs in compensate_temp (no 32-bit signed overflow UB)
  bus.set_u16_le(0x88u, 0u);
  bus.set_i16_le(0x8au, 32767);
  bus.set_i16_le(0x8cu, 32767);
  set_bme280_raw_adc(bus, 0u, 0xfffffu, 0u);
  ASSERT_TRUE(sensor.init().has_value());
  const auto extreme_hi = sensor.read();
  ASSERT_TRUE(extreme_hi.has_value());
  EXPECT_GT(extreme_hi->temp_c_x100, 0);

  bus.set_u16_le(0x88u, 65535u);
  bus.set_i16_le(0x8au, -32768);
  bus.set_i16_le(0x8cu, -32768);
  set_bme280_raw_adc(bus, 0xfffffu, 0u, 0u);
  ASSERT_TRUE(sensor.init().has_value());
  const auto extreme_lo = sensor.read();
  ASSERT_TRUE(extreme_lo.has_value());
}

TEST(DriversBme280Test, GuardsPressureZeroDivisorAndClampsHumidityAndTriggersForced) {
  auto bus = MockRegisterI2c{};
  populate_bosch_reference_bme280(bus);
  bus.set_u16_le(0x8eu, 0u);  // dig_P1 = 0 forces var1 == 0 in pressure compensation

  auto sensor = drivers::Bme280{bus};
  const auto cfg = drivers::Bme280Config{
      .temp_os = drivers::Bme280Oversampling::X2,
      .press_os = drivers::Bme280Oversampling::X4,
      .hum_os = drivers::Bme280Oversampling::X1,
      .mode = drivers::Bme280Mode::Forced,
  };
  ASSERT_TRUE(sensor.init(cfg).has_value());

  // Humidity low clamp -> 0
  set_bme280_raw_adc(bus, 415148u, 519888u, 0u);
  const auto low_r = sensor.read();
  ASSERT_TRUE(low_r.has_value());
  EXPECT_EQ(low_r->pressure_pa, 0u);
  EXPECT_EQ(low_r->humidity_pct_x1024, 0u);

  // Humidity high clamp -> 102400 (100% * 1024)
  set_bme280_raw_adc(bus, 415148u, 519888u, 0xffffu);
  const auto high_r = sensor.read();
  ASSERT_TRUE(high_r.has_value());
  EXPECT_EQ(high_r->humidity_pct_x1024, 102400u);

  // trigger_forced writes ctrl_meas with mode=Forced (0x01)
  bus.write_log.clear();
  ASSERT_TRUE(sensor.trigger_forced().has_value());
  ASSERT_EQ(bus.write_log.size(), 1u);
  EXPECT_EQ(bus.write_log[0].bytes[0], 0xf4u);
  EXPECT_EQ(bus.write_log[0].bytes[1], static_cast<std::uint8_t>((2u << 5u) | (3u << 2u) | 1u));

  // NACK propagation
  bus.forced_error = drivers::BusError::NackAddress;
  const auto nack = sensor.read();
  ASSERT_FALSE(nack.has_value());
  EXPECT_EQ(nack.error(), drivers::SensorError::NackAddress);
}

// ============================================================================
// 3. INA219 Current / Voltage / Power Monitor
// ============================================================================

TEST(DriversIna219Test, CalibrationAndPositiveNegativeReadings) {
  auto bus = MockWordRegI2c{};
  auto ina = drivers::Ina219{bus};

  // Default 100 mOhm shunt, 100 uA/LSB -> CAL = 4096 (0x1000)
  ASSERT_TRUE(ina.init().has_value());
  EXPECT_EQ(ina.calibration_reg(), 4096u);
  EXPECT_EQ(bus.regs[0x05u], 4096u);
  EXPECT_EQ(bus.regs[0x00u], 0x399fu);  // the datasheet's power-on value, not whatever encode_config() says
  EXPECT_EQ(drivers::Ina219<MockWordRegI2c>::encode_config(drivers::Ina219Config{}), 0x399fu);

  // Verify odd raw calibration clears bit 0 (FS0 void bit): 40960000 / (100 * 133) = 3079 -> 3078
  const auto odd_cal = drivers::Ina219<MockWordRegI2c>::compute_calibration(100u, 133u);
  ASSERT_TRUE(odd_cal.has_value());
  EXPECT_EQ(*odd_cal, 3078u);

  // Positive measurement: Vbus = 12000 mV (raw_bits=3000 -> 3000<<3 | CNVR(0x2)),
  // Vshunt = +100000 uV (raw=+10000), I = +1000 mA (raw=+10000), P = 12000 mW (raw=6000)
  bus.regs[0x01u] = 10000u;
  bus.regs[0x02u] = static_cast<std::uint16_t>((3000u << 3u) | 0x0002u);
  bus.regs[0x03u] = 6000u;
  bus.regs[0x04u] = 10000u;

  const auto pos = ina.read();
  ASSERT_TRUE(pos.has_value());
  EXPECT_EQ(pos->shunt_uv, 100'000);
  EXPECT_EQ(pos->bus_mv, 12'000u);
  EXPECT_EQ(pos->current_ua, 1'000'000);
  EXPECT_EQ(pos->current_ma, 1'000);
  EXPECT_EQ(pos->power_uw, 12'000'000u);
  EXPECT_EQ(pos->power_mw, 12'000u);
  EXPECT_TRUE(pos->conversion_ready);
  EXPECT_FALSE(pos->overflow);

  // Negative bidirectional current: Vshunt = -25000 uV (raw = -2500), I = -250 mA (raw = -2500), OVF set
  bus.regs[0x01u] = static_cast<std::uint16_t>(static_cast<std::int16_t>(-2500));
  bus.regs[0x02u] = static_cast<std::uint16_t>((1250u << 3u) | 0x0001u);  // 5000 mV, OVF=1, CNVR=0
  bus.regs[0x03u] = 625u;
  bus.regs[0x04u] = static_cast<std::uint16_t>(static_cast<std::int16_t>(-2500));

  const auto neg = ina.read();
  ASSERT_TRUE(neg.has_value());
  EXPECT_EQ(neg->shunt_uv, -25'000);
  EXPECT_EQ(neg->bus_mv, 5'000u);
  EXPECT_EQ(neg->current_ua, -250'000);
  EXPECT_EQ(neg->current_ma, -250);
  EXPECT_EQ(neg->power_mw, 1'250u);
  EXPECT_FALSE(neg->conversion_ready);
  EXPECT_TRUE(neg->overflow);

  const auto shunt_only = ina.read_shunt_uv();
  ASSERT_TRUE(shunt_only.has_value());
  EXPECT_EQ(*shunt_only, -25'000);

  const auto bus_only = ina.read_bus_mv();
  ASSERT_TRUE(bus_only.has_value());
  EXPECT_EQ(*bus_only, 5'000u);
}

TEST(DriversIna219Test, RejectsInvalidConfigAndPropagatesNack) {
  auto bus = MockWordRegI2c{};
  auto ina = drivers::Ina219{bus};

  const auto zero_shunt = ina.init({.shunt_milliohms = 0u, .current_lsb_ua = 100u});
  ASSERT_FALSE(zero_shunt.has_value());
  EXPECT_EQ(zero_shunt.error(), drivers::SensorError::InvalidArg);

  const auto zero_lsb = ina.init({.shunt_milliohms = 100u, .current_lsb_ua = 0u});
  ASSERT_FALSE(zero_lsb.has_value());
  EXPECT_EQ(zero_lsb.error(), drivers::SensorError::InvalidArg);

  // Overflow: 40960000 / (1 * 1) > 0xFFFE
  const auto huge_cal = ina.init({.shunt_milliohms = 1u, .current_lsb_ua = 1u});
  ASSERT_FALSE(huge_cal.has_value());
  EXPECT_EQ(huge_cal.error(), drivers::SensorError::InvalidArg);

  bus.forced_error = drivers::BusError::NackAddress;
  const auto nack = ina.init();
  ASSERT_FALSE(nack.has_value());
  EXPECT_EQ(nack.error(), drivers::SensorError::NackAddress);
}

TEST(DriversIna219Test, InitRefusesADeviceThatDoesNotHoldTheWordsItWasGiven) {
  auto bus = MockWordRegI2c{};
  bus.ignore_writes = true;  // something else answers at 0x40
  auto ina = drivers::Ina219{bus};
  const auto res = ina.init();
  ASSERT_FALSE(res.has_value());
  EXPECT_EQ(res.error(), drivers::SensorError::DeviceIdMismatch);
  EXPECT_EQ(ina.read().error(), drivers::SensorError::NotEnabled);  // and it stays uninitialised
}

TEST(DriversIna219Test, UninitializedPorRecoveryBrngMaskAnd64BitDynamicRange) {
  auto bus = MockWordRegI2c{};
  auto ina = drivers::Ina219{bus};

  // read() before init() -> NotEnabled
  const auto uninit = ina.read();
  ASSERT_FALSE(uninit.has_value());
  EXPECT_EQ(uninit.error(), drivers::SensorError::NotEnabled);

  // Out-of-range bus_range enum value must never set bit 15 (RST)
  const auto bogus_cfg = drivers::Ina219Config{.bus_range = static_cast<drivers::Ina219BusRange>(0xffu)};
  const auto encoded = drivers::Ina219<MockWordRegI2c>::encode_config(bogus_cfg);
  EXPECT_EQ(encoded & 0x8000u, 0u);
  EXPECT_EQ(encoded & 0x4000u, 0u);
  EXPECT_NE(encoded & 0x2000u, 0u);

  // POR calibration-loss detection & automatic recovery
  ASSERT_TRUE(ina.init().has_value());
  const auto expected_cfg = bus.regs[0x00u];
  const auto expected_cal = bus.regs[0x05u];
  bus.regs[0x00u] = 0x399fu;  // Simulated POR default config
  bus.regs[0x05u] = 0x0000u;  // POR cleared CALIBRATION
  bus.regs[0x01u] = 5000u;    // Non-zero shunt voltage
  bus.regs[0x02u] = static_cast<std::uint16_t>((3000u << 3u) | 0x0002u);
  bus.regs[0x03u] = 0u;
  bus.regs[0x04u] = 0u;

  const auto por_res = ina.read();
  ASSERT_FALSE(por_res.has_value());
  EXPECT_EQ(por_res.error(), drivers::SensorError::NotReady);
  EXPECT_EQ(bus.regs[0x00u], expected_cfg);
  EXPECT_EQ(bus.regs[0x05u], expected_cal);

  // 64-bit dynamic range at INT16_MIN = -32768 with large current_lsb_ua (100 mA/LSB, 1 mOhm shunt -> CAL = 408)
  ASSERT_TRUE(ina.init({.shunt_milliohms = 1u, .current_lsb_ua = 100'000u}).has_value());
  EXPECT_EQ(ina.calibration_reg(), 408u);
  bus.regs[0x01u] = static_cast<std::uint16_t>(std::numeric_limits<std::int16_t>::min());
  bus.regs[0x02u] = static_cast<std::uint16_t>((8000u << 3u) | 0x0002u);  // 32 V
  bus.regs[0x03u] = 65535u;
  bus.regs[0x04u] = static_cast<std::uint16_t>(std::numeric_limits<std::int16_t>::min());

  const auto big = ina.read();
  ASSERT_TRUE(big.has_value());
  EXPECT_EQ(big->current_ua, std::int64_t{-3'276'800'000LL});
  EXPECT_EQ(big->current_ma, std::int64_t{-3'276'800LL});
  EXPECT_EQ(big->power_uw, std::uint64_t{131'070'000'000ULL});
  EXPECT_EQ(big->power_mw, std::uint64_t{131'070'000ULL});
}

// ============================================================================
// 4. MPU-6050 6-Axis IMU
// ============================================================================

TEST(DriversMpu6050Test, InitBurstReadAndIntegerScaling) {
  auto bus = MockRegisterI2c{};
  bus.regs[0x75u] = 0x68u;

  auto imu = drivers::Mpu6050{bus};
  const auto cfg = drivers::Mpu6050Config{
      .accel_range = drivers::Mpu6050AccelRange::G4,
      .gyro_range = drivers::Mpu6050GyroRange::Dps500,
      .dlpf = drivers::Mpu6050Dlpf::Hz21,
      .sample_rate_div = 9u,
  };
  ASSERT_TRUE(imu.init(cfg).has_value());
  EXPECT_EQ(bus.regs[0x6bu], 0x01u);  // Wake + PLL X gyro
  EXPECT_EQ(bus.regs[0x19u], 9u);     // SMPLRT_DIV
  EXPECT_EQ(bus.regs[0x1au], 4u);     // DLPF = Hz21
  EXPECT_EQ(bus.regs[0x1bu], 0x08u);  // FS_SEL = 1 (500 dps)
  EXPECT_EQ(bus.regs[0x1cu], 0x08u);  // AFS_SEL = 1 (4g)

  // Seed 14-byte burst (0x3B..0x48) with positive and negative values
  bus.set_i16_be(0x3bu, 8192);    // accel_x = +1g at G4
  bus.set_i16_be(0x3du, -4096);   // accel_y = -0.5g at G4
  bus.set_i16_be(0x3fu, -16384);  // accel_z = -2g at G4
  bus.set_i16_be(0x41u, 0);       // raw_temp = 0 -> 36.53 C (3653)
  bus.set_i16_be(0x43u, 16384);   // gyro_x = +250 dps at Dps500
  bus.set_i16_be(0x45u, -8192);   // gyro_y = -125 dps at Dps500
  bus.set_i16_be(0x47u, -32768);  // gyro_z = -500 dps at Dps500

  bus.read_log.clear();
  const auto sample = imu.read();
  ASSERT_TRUE(sample.has_value());
  ASSERT_EQ(bus.read_log.size(), 1u);
  EXPECT_EQ(bus.read_log[0].first, 0x3bu);
  EXPECT_EQ(bus.read_log[0].second, 14u);

  EXPECT_EQ(sample->accel_x, 8192);
  EXPECT_EQ(sample->accel_y, -4096);
  EXPECT_EQ(sample->accel_z, -16384);
  EXPECT_EQ(sample->raw_temp, 0);
  EXPECT_EQ(sample->temp_c_x100, 3653);
  EXPECT_EQ(sample->gyro_x, 16384);
  EXPECT_EQ(sample->gyro_y, -8192);
  EXPECT_EQ(sample->gyro_z, -32768);

  // Negative temperature: raw = -13600 -> -4000 + 3653 = -347 (-3.47 C)
  bus.set_i16_be(0x41u, -13600);
  const auto cold = imu.read();
  ASSERT_TRUE(cold.has_value());
  EXPECT_EQ(cold->temp_c_x100, -347);

  // Verify scaling across all 4 accel and gyro ranges
  EXPECT_EQ(drivers::accel_to_mg(16384, drivers::Mpu6050AccelRange::G2), 1000);
  EXPECT_EQ(drivers::accel_to_mg(-16384, drivers::Mpu6050AccelRange::G2), -1000);
  EXPECT_EQ(drivers::accel_to_mg(8192, drivers::Mpu6050AccelRange::G4), 1000);
  EXPECT_EQ(drivers::accel_to_mg(4096, drivers::Mpu6050AccelRange::G8), 1000);
  EXPECT_EQ(drivers::accel_to_mg(2048, drivers::Mpu6050AccelRange::G16), 1000);

  EXPECT_EQ(drivers::gyro_to_mdps(16384, drivers::Mpu6050GyroRange::Dps250), 125'000);
  EXPECT_EQ(drivers::gyro_to_mdps(-16384, drivers::Mpu6050GyroRange::Dps250), -125'000);
  EXPECT_EQ(drivers::gyro_to_mdps(16384, drivers::Mpu6050GyroRange::Dps500), 250'000);
  EXPECT_EQ(drivers::gyro_to_mdps(16384, drivers::Mpu6050GyroRange::Dps1000), 500'000);
  EXPECT_EQ(drivers::gyro_to_mdps(16384, drivers::Mpu6050GyroRange::Dps2000), 1'000'000);
  EXPECT_EQ(drivers::gyro_to_mdps(-32768, drivers::Mpu6050GyroRange::Dps2000), -2'000'000);
}

TEST(DriversMpu6050Test, RejectsWrongWhoAmIAndPropagatesNack) {
  auto bus = MockRegisterI2c{};
  bus.regs[0x75u] = 0x71u;
  auto imu = drivers::Mpu6050{bus};

  const auto bad = imu.init();
  ASSERT_FALSE(bad.has_value());
  EXPECT_EQ(bad.error(), drivers::SensorError::DeviceIdMismatch);

  bus.forced_error = drivers::BusError::NackAddress;
  const auto nack = imu.init();
  ASSERT_FALSE(nack.has_value());
  EXPECT_EQ(nack.error(), drivers::SensorError::NackAddress);
}

// ============================================================================
// 5. SSD1306 Monochrome OLED Display
// ============================================================================

TEST(DriversSsd1306Test, InitSequenceMatches128x64And128x32) {
  auto bus64 = MockRegisterI2c{};
  auto oled64 = drivers::Ssd1306<MockRegisterI2c, 128u, 64u>{bus64};
  ASSERT_TRUE(oled64.init().has_value());
  ASSERT_GE(bus64.write_log.size(), 2u);

  const auto& init64 = bus64.write_log[0].bytes;
  EXPECT_EQ(init64[0], 0x00u);  // Command stream control byte
  // Find MUX (0xA8) and COM pins (0xDA)
  auto found_mux64 = false;
  auto found_com64 = false;
  for (auto i = std::size_t{1u}; i + 1u < init64.size(); ++i) {
    if (init64[i] == 0xa8u && init64[i + 1u] == 0x3fu) {
      found_mux64 = true;
    }
    if (init64[i] == 0xdau && init64[i + 1u] == 0x12u) {
      found_com64 = true;
    }
  }
  EXPECT_TRUE(found_mux64);
  EXPECT_TRUE(found_com64);
  EXPECT_EQ(bus64.write_log[1].bytes, (std::vector<std::uint8_t>{0x00u, 0xafu}));

  auto bus32 = MockRegisterI2c{};
  auto oled32 = drivers::Ssd1306<MockRegisterI2c, 128u, 32u>{bus32};
  ASSERT_TRUE(oled32.init().has_value());
  const auto& init32 = bus32.write_log[0].bytes;
  auto found_mux32 = false;
  auto found_com32 = false;
  for (auto i = std::size_t{1u}; i + 1u < init32.size(); ++i) {
    if (init32[i] == 0xa8u && init32[i + 1u] == 0x1fu) {
      found_mux32 = true;
    }
    if (init32[i] == 0xdau && init32[i + 1u] == 0x02u) {
      found_com32 = true;
    }
  }
  EXPECT_TRUE(found_mux32);
  EXPECT_TRUE(found_com32);
}

TEST(DriversSsd1306Test, DrawingClippingTextAndChunkedFlush) {
  auto bus = MockRegisterI2c{};
  auto oled = drivers::Ssd1306{bus};

  oled.clear(false);
  oled.set_pixel(0, 0, true);
  oled.set_pixel(0, 7, true);
  oled.set_pixel(0, 8, true);
  oled.set_pixel(127, 63, true);
  EXPECT_TRUE(oled.get_pixel(0, 0));
  EXPECT_TRUE(oled.get_pixel(0, 7));
  EXPECT_TRUE(oled.get_pixel(0, 8));
  EXPECT_TRUE(oled.get_pixel(127, 63));
  EXPECT_EQ(oled.framebuffer()[0], 0x81u);  // bits 0 and 7 in page 0, col 0
  EXPECT_EQ(oled.framebuffer()[128], 0x01u);

  // Out-of-bounds clipping safety
  oled.set_pixel(-5, -1, true);
  oled.set_pixel(128, 0, true);
  oled.set_pixel(0, 64, true);
  EXPECT_FALSE(oled.get_pixel(-1, 0));
  EXPECT_FALSE(oled.get_pixel(128, 64));

  oled.clear(false);
  oled.fill_rect(-2, -2, 5, 5, true);  // Clips to [0..2] x [0..2]
  for (auto y = 0; y < 4; ++y) {
    for (auto x = 0; x < 4; ++x) {
      EXPECT_EQ(oled.get_pixel(x, y), x < 3 && y < 3);
    }
  }

  oled.clear(false);
  oled.draw_text(2, 0, "A0");
  // 'A' glyph columns: {0x7E, 0x11, 0x11, 0x11, 0x7E} at x=2..6, y=0..6
  EXPECT_EQ(oled.framebuffer()[2], 0x7eu);
  EXPECT_EQ(oled.framebuffer()[3], 0x11u);
  EXPECT_EQ(oled.framebuffer()[6], 0x7eu);
  EXPECT_EQ(oled.framebuffer()[7], 0x00u);  // 1px spacing
  // '0' glyph starts at x = 2 + 6 = 8: {0x3E, 0x51, 0x49, 0x45, 0x3E}
  EXPECT_EQ(oled.framebuffer()[8], 0x3eu);
  EXPECT_EQ(oled.framebuffer()[10], 0x49u);

  // Non-printable character maps cleanly to '?'
  oled.clear(false);
  oled.draw_char(0, 0, '\x01');
  EXPECT_EQ(oled.framebuffer()[2], 0x51u);  // Center column of '?'

  // Flush and reassemble all 0x40 data chunks -> must match framebuffer() byte-for-byte
  bus.write_log.clear();
  ASSERT_TRUE(oled.flush().has_value());
  ASSERT_GT(bus.write_log.size(), 1u);
  EXPECT_EQ(bus.write_log[0].bytes, (std::vector<std::uint8_t>{0x00u, 0x21u, 0x00u, 127u, 0x22u, 0x00u, 7u}));

  auto reassembled = std::vector<std::uint8_t>{};
  for (auto i = std::size_t{1u}; i < bus.write_log.size(); ++i) {
    ASSERT_GT(bus.write_log[i].bytes.size(), 1u);
    EXPECT_EQ(bus.write_log[i].bytes[0], 0x40u);
    for (auto j = std::size_t{1u}; j < bus.write_log[i].bytes.size(); ++j) {
      reassembled.push_back(bus.write_log[i].bytes[j]);
    }
  }
  ASSERT_EQ(reassembled.size(), oled.framebuffer().size());
  for (auto i = std::size_t{0u}; i < reassembled.size(); ++i) {
    EXPECT_EQ(reassembled[i], oled.framebuffer()[i]);
  }

  // Control commands: invert & set_contrast
  bus.write_log.clear();
  ASSERT_TRUE(oled.invert(true).has_value());
  ASSERT_TRUE(oled.invert(false).has_value());
  ASSERT_TRUE(oled.set_contrast(0x7fu).has_value());
  ASSERT_EQ(bus.write_log.size(), 3u);
  EXPECT_EQ(bus.write_log[0].bytes, (std::vector<std::uint8_t>{0x00u, 0xa7u}));
  EXPECT_EQ(bus.write_log[1].bytes, (std::vector<std::uint8_t>{0x00u, 0xa6u}));
  EXPECT_EQ(bus.write_log[2].bytes, (std::vector<std::uint8_t>{0x00u, 0x81u, 0x7fu}));

  // Short-write rejection in Ssd1306
  bus.short_write_len = 1u;
  const auto short_flush = oled.flush();
  ASSERT_FALSE(short_flush.has_value());
  EXPECT_EQ(short_flush.error(), drivers::BusError::NackData);
}

TEST(DriversSsd1306Test, ExtremeCoordinatesClipWithoutSignedOverflow) {
  auto bus = MockRegisterI2c{};
  auto oled = drivers::Ssd1306{bus};
  constexpr auto kIntMax = std::numeric_limits<int>::max();
  constexpr auto kIntMin = std::numeric_limits<int>::min();

  oled.clear(false);
  oled.draw_hline(kIntMin, 0, kIntMax, true);  // end_x = -1 -> nothing drawn
  oled.draw_hline(kIntMax, 0, 10, true);       // off-screen right
  oled.draw_vline(0, kIntMin, kIntMax, true);  // end_y = -1 -> nothing drawn
  oled.draw_vline(0, kIntMax, 10, true);       // off-screen bottom
  oled.fill_rect(kIntMin, kIntMin, kIntMax, kIntMax, true);
  oled.fill_rect(kIntMax, kIntMax, kIntMax, kIntMax, true);
  oled.draw_char(kIntMax, 0, 'A', true);
  oled.draw_char(kIntMin, 0, 'A', true);
  oled.draw_text(kIntMax, 0, "Overflow\nTest", true);
  oled.draw_text(kIntMin, kIntMin, "Overflow\nTest", true);
  for (const auto b : oled.framebuffer()) {
    EXPECT_EQ(b, 0x00u);
  }

  // Span from x=120 with width INT_MAX clips cleanly to [120..127]
  oled.draw_hline(120, 3, kIntMax, true);
  for (auto x = 0; x < 128; ++x) {
    EXPECT_EQ(oled.get_pixel(x, 3), x >= 120);
  }

  // draw_rect with huge w/h draws only top and left visible edges without overflowing bottom/right
  oled.clear(false);
  oled.draw_rect(10, 5, kIntMax, kIntMax, true);
  EXPECT_TRUE(oled.get_pixel(10, 5));
  EXPECT_TRUE(oled.get_pixel(127, 5));
  EXPECT_TRUE(oled.get_pixel(10, 63));
  EXPECT_FALSE(oled.get_pixel(11, 6));
}

// ============================================================================
// 6. MAX7219 SPI 8x8 LED Matrix Driver
// ============================================================================

TEST(DriversMax7219Test, InitFramingRowBoundsIntensityAndCsRecoveryOnError) {
  auto cs = MockCsPin{};
  auto spi = MockSpiBus{.cs_observer = &cs};
  auto matrix = drivers::Max7219{spi, cs};

  ASSERT_TRUE(matrix.init(0x0au).has_value());
  EXPECT_TRUE(cs.initialized);
  EXPECT_TRUE(cs.read_out());  // CS idle HIGH after init

  // Expected 13 register writes: test(0), scan(7), decode(0), intensity(0x0A), 8 clear rows, shutdown(1)
  ASSERT_EQ(spi.tx_log.size(), 13u);
  EXPECT_EQ(spi.tx_log[0].bytes, (std::vector<std::uint8_t>{0x0fu, 0x00u}));
  EXPECT_EQ(spi.tx_log[1].bytes, (std::vector<std::uint8_t>{0x0bu, 0x07u}));
  EXPECT_EQ(spi.tx_log[2].bytes, (std::vector<std::uint8_t>{0x09u, 0x00u}));
  EXPECT_EQ(spi.tx_log[3].bytes, (std::vector<std::uint8_t>{0x0au, 0x0au}));
  for (auto row = std::uint8_t{0u}; row < 8u; ++row) {
    EXPECT_EQ(spi.tx_log[4u + row].bytes, (std::vector<std::uint8_t>{static_cast<std::uint8_t>(row + 1u), 0x00u}));
  }
  EXPECT_EQ(spi.tx_log[12].bytes, (std::vector<std::uint8_t>{0x0cu, 0x01u}));
  for (const auto& rec : spi.tx_log) {
    EXPECT_FALSE(rec.cs_level_during_tx);  // CS must be LOW during every SPI write
  }

  // Row & scan limit bounds checks
  spi.tx_log.clear();
  const auto bad_row = matrix.set_row(8u, 0xffu);
  ASSERT_FALSE(bad_row.has_value());
  EXPECT_EQ(bad_row.error(), drivers::BusError::InvalidArg);
  const auto bad_scan = matrix.set_scan_limit(8u);
  ASSERT_FALSE(bad_scan.has_value());
  EXPECT_EQ(bad_scan.error(), drivers::BusError::InvalidArg);
  EXPECT_TRUE(spi.tx_log.empty());

  // Intensity clamping (>15 -> 15)
  ASSERT_TRUE(matrix.set_intensity(0x25u).has_value());
  ASSERT_EQ(spi.tx_log.size(), 1u);
  EXPECT_EQ(spi.tx_log[0].bytes, (std::vector<std::uint8_t>{0x0au, 0x0fu}));

  // write_frame writes all 8 rows
  spi.tx_log.clear();
  const auto frame = std::array<std::uint8_t, 8>{0x81u, 0x42u, 0x24u, 0x18u, 0x18u, 0x24u, 0x42u, 0x81u};
  ASSERT_TRUE(matrix.write_frame(frame).has_value());
  ASSERT_EQ(spi.tx_log.size(), 8u);
  for (auto row = std::uint8_t{0u}; row < 8u; ++row) {
    EXPECT_EQ(spi.tx_log[row].bytes, (std::vector<std::uint8_t>{static_cast<std::uint8_t>(row + 1u), frame[row]}));
  }

  // CS must be restored HIGH even when SPI write fails or returns a short count!
  spi.forced_error = drivers::BusError::Timeout;
  const auto err = matrix.set_row(0u, 0xffu);
  ASSERT_FALSE(err.has_value());
  EXPECT_EQ(err.error(), drivers::BusError::Timeout);
  EXPECT_TRUE(cs.read_out());

  spi.forced_error.reset();
  spi.short_write_len = 1u;
  const auto short_err = matrix.set_row(0u, 0x55u);
  ASSERT_FALSE(short_err.has_value());
  EXPECT_EQ(short_err.error(), drivers::BusError::Timeout);
  EXPECT_TRUE(cs.read_out());
}

// ============================================================================
// 7. LCD1602 (HD44780 over PCF8574 I2C Backpack)
// ============================================================================

TEST(DriversLcd1602Test, InitSequenceDelaysPrintCursorBacklightAndCgram) {
  auto bus = MockRegisterI2c{};
  auto timer = MockDelayTimer{};
  auto lcd = drivers::Lcd1602{bus, timer};

  ASSERT_TRUE(lcd.init(/*backlight=*/true).has_value());
  // Power-up delay (50ms) + POR settle (1ms) + 4.5ms + 3*200us + clear (2ms) + per-nibble strobe delays
  EXPECT_GE(timer.now_us(), 58'100u);

  // Verify 3-write strobe sequence (EN=0 setup with RS/D4..D7 stable, EN=1, EN=0) after initial idle byte
  ASSERT_EQ(bus.write_log.size(), 1u + 14u * 3u);
  for (auto n = std::size_t{0u}; n < 14u; ++n) {
    const auto setup_byte = bus.write_log[1u + n * 3u].bytes[0];
    const auto en_hi_byte = bus.write_log[1u + n * 3u + 1u].bytes[0];
    const auto en_lo_byte = bus.write_log[1u + n * 3u + 2u].bytes[0];
    EXPECT_EQ(setup_byte & 0x04u, 0u);  // EN=0 setup before rising edge (tAS >= 60ns)
    EXPECT_EQ(en_hi_byte, static_cast<std::uint8_t>(setup_byte | 0x04u));
    EXPECT_EQ(en_lo_byte, setup_byte);
  }

  const auto init_nibbles = decode_lcd_nibbles(bus.write_log);
  // First 4 nibbles: 0x30, 0x30, 0x30, 0x20 (HD44780 4-bit power-up handshake)
  // Followed by 5 full 8-bit commands (10 nibbles): 0x28, 0x08, 0x01, 0x06, 0x0C
  ASSERT_EQ(init_nibbles.size(), 14u);
  EXPECT_EQ(init_nibbles[0].nibble, 0x30u);
  EXPECT_EQ(init_nibbles[1].nibble, 0x30u);
  EXPECT_EQ(init_nibbles[2].nibble, 0x30u);
  EXPECT_EQ(init_nibbles[3].nibble, 0x20u);
  for (const auto& ev : init_nibbles) {
    EXPECT_FALSE(ev.rs);
    EXPECT_TRUE(ev.backlight);
  }
  const auto decode_byte = [](const LcdNibbleEvent& hi, const LcdNibbleEvent& lo) {
    return static_cast<std::uint8_t>(hi.nibble | (lo.nibble >> 4u));
  };
  EXPECT_EQ(decode_byte(init_nibbles[4], init_nibbles[5]), 0x28u);    // Function set: 4-bit, 2-line
  EXPECT_EQ(decode_byte(init_nibbles[6], init_nibbles[7]), 0x08u);    // Display off
  EXPECT_EQ(decode_byte(init_nibbles[8], init_nibbles[9]), 0x01u);    // Clear
  EXPECT_EQ(decode_byte(init_nibbles[10], init_nibbles[11]), 0x06u);  // Entry mode
  EXPECT_EQ(decode_byte(init_nibbles[12], init_nibbles[13]), 0x0cu);  // Display on

  // After a line's 40 characters the HD44780 jumps to the other line (0x27 -> 0x40, 0x67 -> 0x00).
  using Lcd = std::remove_cvref_t<decltype(lcd)>;
  EXPECT_EQ(Lcd::next_ddram_addr(0x00u), 0x01u);
  EXPECT_EQ(Lcd::next_ddram_addr(0x27u), 0x40u);
  EXPECT_EQ(Lcd::next_ddram_addr(0x67u), 0x00u);

  // Cursor positioning + bounds check
  bus.write_log.clear();
  ASSERT_TRUE(lcd.set_cursor(3u, 0u).has_value());
  ASSERT_TRUE(lcd.set_cursor(5u, 1u).has_value());
  EXPECT_FALSE(lcd.set_cursor(16u, 0u).has_value());
  EXPECT_FALSE(lcd.set_cursor(0u, 2u).has_value());

  const auto cur_nibbles = decode_lcd_nibbles(bus.write_log);
  ASSERT_EQ(cur_nibbles.size(), 4u);
  EXPECT_EQ(decode_byte(cur_nibbles[0], cur_nibbles[1]), static_cast<std::uint8_t>(0x80u | 0x03u));
  EXPECT_EQ(decode_byte(cur_nibbles[2], cur_nibbles[3]), static_cast<std::uint8_t>(0x80u | 0x45u));

  // Print "Hi" with backlight turned OFF and verify exact RS=1 data bytes & backlight=0
  // Cursor advances from 0x45 -> 0x47
  ASSERT_TRUE(lcd.set_backlight(false).has_value());
  EXPECT_FALSE(lcd.backlight());
  bus.write_log.clear();
  ASSERT_TRUE(lcd.print("Hi").has_value());
  const auto text_nibbles = decode_lcd_nibbles(bus.write_log);
  ASSERT_EQ(text_nibbles.size(), 4u);
  for (const auto& ev : text_nibbles) {
    EXPECT_TRUE(ev.rs);
    EXPECT_FALSE(ev.backlight);
  }
  EXPECT_EQ(decode_byte(text_nibbles[0], text_nibbles[1]), static_cast<std::uint8_t>('H'));
  EXPECT_EQ(decode_byte(text_nibbles[2], text_nibbles[3]), static_cast<std::uint8_t>('i'));

  // Custom CGRAM character upload + DDRAM address restoration + subsequent print()
  bus.write_log.clear();
  const auto heart = std::array<std::uint8_t, 8>{0x00u, 0x0au, 0x1fu, 0x1fu, 0x1fu, 0x0eu, 0x04u, 0x00u};
  ASSERT_TRUE(lcd.create_char(2u, heart).has_value());
  EXPECT_FALSE(lcd.create_char(8u, heart).has_value());
  ASSERT_TRUE(lcd.print("!").has_value());

  const auto cg_nibbles = decode_lcd_nibbles(bus.write_log);
  // 1 CGRAM cmd + 8 bitmap bytes + 1 DDRAM restore cmd + 1 printed char = 11 bytes = 22 nibbles
  ASSERT_EQ(cg_nibbles.size(), 22u);
  EXPECT_FALSE(cg_nibbles[0].rs);
  EXPECT_EQ(decode_byte(cg_nibbles[0], cg_nibbles[1]), static_cast<std::uint8_t>(0x40u | (2u << 3u)));
  for (auto row = std::size_t{0u}; row < 8u; ++row) {
    EXPECT_TRUE(cg_nibbles[2u + row * 2u].rs);
    EXPECT_EQ(decode_byte(cg_nibbles[2u + row * 2u], cg_nibbles[3u + row * 2u]), heart[row]);
  }
  // Trailing DDRAM restoration command restores cursor at 0x45 + 2 = 0x47
  EXPECT_FALSE(cg_nibbles[18].rs);
  EXPECT_EQ(decode_byte(cg_nibbles[18], cg_nibbles[19]), static_cast<std::uint8_t>(0x80u | 0x47u));
  // Immediately printed '!' goes to DDRAM (RS=1) after DDRAM mode was restored
  EXPECT_TRUE(cg_nibbles[20].rs);
  EXPECT_EQ(decode_byte(cg_nibbles[20], cg_nibbles[21]), static_cast<std::uint8_t>('!'));

  // Short-write rejection in Lcd1602
  bus.short_write_len = 0u;
  const auto short_wr = lcd.clear();
  ASSERT_FALSE(short_wr.has_value());
  EXPECT_EQ(short_wr.error(), drivers::BusError::NackData);
}

// --- Error names (drivers::name) ---

namespace {

// The library looks these up in a table. This switch is what notices a new enumerator: without a case it does not
// compile.
constexpr const char* expected_name(drivers::SensorError error) {
  switch (error) {
    case drivers::SensorError::InvalidArg:
      return "InvalidArg";
    case drivers::SensorError::NotEnabled:
      return "NotEnabled";
    case drivers::SensorError::Timeout:
      return "Timeout";
    case drivers::SensorError::NackAddress:
      return "NackAddress";
    case drivers::SensorError::NackData:
      return "NackData";
    case drivers::SensorError::ArbitrationLost:
      return "ArbitrationLost";
    case drivers::SensorError::Overrun:
      return "Overrun";
    case drivers::SensorError::Busy:
      return "Busy";
    case drivers::SensorError::DeviceIdMismatch:
      return "DeviceIdMismatch";
    case drivers::SensorError::NotReady:
      return "NotReady";
    case drivers::SensorError::InvalidData:
      return "InvalidData";
  }
  return "Unknown";
}

}  // namespace

TEST(ErrorNames, EverySensorErrorHasTheRightName) {
  for (auto index = 0u; index <= static_cast<unsigned>(drivers::SensorError::InvalidData) + 1u; ++index) {
    const auto error = static_cast<drivers::SensorError>(index);
    EXPECT_STREQ(drivers::name(error), expected_name(error)) << index;
  }
}

TEST(ErrorNames, EveryBusAndSensorErrorHasItsOwnName) {
  // A new enumerator is a -Wswitch error in name() or expected_name(), which is what catches an appended one. These
  // static_asserts catch one inserted before the current last; extend the list below with any new value.
  static_assert(static_cast<int>(drivers::BusError::Busy) == 7, "a BusError was added: extend this test");
  static_assert(static_cast<int>(drivers::SensorError::InvalidData) == 10, "a SensorError was added: extend this test");

  constexpr auto kBus =
      std::array{drivers::BusError::InvalidArg,  drivers::BusError::NotEnabled, drivers::BusError::Timeout,
                 drivers::BusError::NackAddress, drivers::BusError::NackData,   drivers::BusError::ArbitrationLost,
                 drivers::BusError::Overrun,     drivers::BusError::Busy};
  constexpr auto kSensor = std::array{
      drivers::SensorError::InvalidArg,  drivers::SensorError::NotEnabled, drivers::SensorError::Timeout,
      drivers::SensorError::NackAddress, drivers::SensorError::NackData,   drivers::SensorError::ArbitrationLost,
      drivers::SensorError::Overrun,     drivers::SensorError::Busy,       drivers::SensorError::DeviceIdMismatch,
      drivers::SensorError::NotReady,    drivers::SensorError::InvalidData};

  auto bus_names = std::set<std::string_view>{};
  for (const auto err : kBus) {
    const auto text = std::string_view{drivers::name(err)};
    EXPECT_FALSE(text.empty());
    EXPECT_NE(text, "Unknown");
    EXPECT_TRUE(bus_names.insert(text).second) << "duplicate BusError name " << text;
    // A bus error keeps its name when a sensor driver reports it.
    EXPECT_EQ(text, std::string_view{drivers::name(drivers::to_sensor_error(err))});
  }

  auto sensor_names = std::set<std::string_view>{};
  for (const auto err : kSensor) {
    const auto text = std::string_view{drivers::name(err)};
    EXPECT_FALSE(text.empty());
    EXPECT_NE(text, "Unknown");
    EXPECT_TRUE(sensor_names.insert(text).second) << "duplicate SensorError name " << text;
  }

  EXPECT_EQ(std::string_view{drivers::name(drivers::BusError::NackAddress)}, "NackAddress");
  EXPECT_EQ(std::string_view{drivers::name(drivers::SensorError::DeviceIdMismatch)}, "DeviceIdMismatch");
  EXPECT_EQ(std::string_view{drivers::name(static_cast<drivers::BusError>(200))}, "Unknown");
}
