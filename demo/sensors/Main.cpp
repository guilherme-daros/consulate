#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "drivers/Bme280.hpp"
#include "drivers/Concepts.hpp"
#include "drivers/Ina219.hpp"
#include "drivers/Mpu6050.hpp"
#include "drivers/Ssd1306.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2c.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 portable sensor & OLED telemetry demo
// (zero pico-sdk, zero newlib, zero printf, zero floating-point, zero heap).
//
//   I2C0 (master): GP4 = SDA, GP5 = SCL (100 kHz, internal pull-ups enabled)
//   Optional attached peripherals auto-probed on I2C0:
//     - BME280 / BMP280 @ 0x76 or 0x77
//     - INA219          @ 0x40
//     - MPU-6050        @ 0x68
//     - SSD1306 OLED    @ 0x3C (128x64)

namespace {

constexpr auto kI2cBaudHz = std::uint32_t{100'000u};
constexpr auto kTransferTimeoutUs = std::uint64_t{20'000u};

// A slave that was cut off mid-byte can keep SDA low until it sees enough clocks to finish that byte. Nine SCL pulses
// (the I2C bus-clear procedure) let it go; SCL is driven open-drain style (low, or released to the pull-up).
void clear_stuck_bus(auto& sda, auto& scl) noexcept {
  const auto timer = rp2040::hal::Timer<rp2040::HwAtomicOps>{};
  sda.init_input(rp2040::hal::Pull::Up);
  scl.init_input(rp2040::hal::Pull::Up);
  timer.busy_wait_us(10u);
  for (auto pulse = 0u; pulse < 9u && !sda.read_in(); ++pulse) {
    scl.init_output(false);
    timer.busy_wait_us(5u);
    scl.init_input(rp2040::hal::Pull::Up);
    timer.busy_wait_us(5u);
  }
}

void reset_i2c0(rp2040::board::pico::I2c0& i2c0) noexcept {
  const auto resets = rp2040::hal::Resets{};
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::I2c0>();
  // The block owns its pins (GP4 SDA / GP5 SCL on this board); init() muxes them back to I2C (pull-ups on) after the
  // bus clear.
  clear_stuck_bus(i2c0.sda(), i2c0.scl());
  (void)i2c0.init({.baudrate_hz = kI2cBaudHz});
}

// Bounded-timeout I2C0 adapter satisfying drivers::I2cBus + write_read().
// Keeps USB CDC polling alive during transfers and recovers I2C0 on Timeout.
class BoundedI2c0Bus {
 public:
  BoundedI2c0Bus(rp2040::board::pico::I2c0& i2c0, const rp2040::hal::Timer<rp2040::HwAtomicOps>& timer,
                 rp2040::usb::UsbSerial& usb) noexcept
      : i2c0_(i2c0), timer_(timer), usb_(usb) {}

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr,
                                                                    std::span<const std::byte> tx) noexcept {
    const auto deadline = timer_.now_us() + kTransferTimeoutUs;
    const auto res = i2c0_.write(addr, tx, [&] {
      usb_.poll();
      return timer_.now_us() < deadline;
    });
    if (!res.has_value() && res.error() == drivers::BusError::Timeout) {
      reset_i2c0(i2c0_);
    }
    return res;
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t addr,
                                                                   std::span<std::byte> rx) noexcept {
    const auto deadline = timer_.now_us() + kTransferTimeoutUs;
    const auto res = i2c0_.read(addr, rx, [&] {
      usb_.poll();
      return timer_.now_us() < deadline;
    });
    if (!res.has_value() && res.error() == drivers::BusError::Timeout) {
      reset_i2c0(i2c0_);
    }
    return res;
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(std::uint8_t addr,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx) noexcept {
    const auto deadline = timer_.now_us() + kTransferTimeoutUs;
    const auto res = i2c0_.write_read(addr, tx, rx, [&] {
      usb_.poll();
      return timer_.now_us() < deadline;
    });
    if (!res.has_value() && res.error() == drivers::BusError::Timeout) {
      reset_i2c0(i2c0_);
    }
    return res;
  }

 private:
  rp2040::board::pico::I2c0& i2c0_;
  const rp2040::hal::Timer<rp2040::HwAtomicOps>& timer_;
  rp2040::usb::UsbSerial& usb_;
};

static_assert(drivers::I2cBus<BoundedI2c0Bus>);

struct SensorRig {
  std::optional<drivers::Bme280<BoundedI2c0Bus>> bme{};
  std::optional<drivers::Ina219<BoundedI2c0Bus>> ina{};
  std::optional<drivers::Mpu6050<BoundedI2c0Bus>> imu{};
  std::optional<drivers::Ssd1306<BoundedI2c0Bus, 128u, 64u>> oled{};
};

void print_banner() {
  io::println();
  io::println("================================================");
  io::println(" Consulate — RP2040 Portable Sensors & OLED Demo");
  io::println(" I2C0: GP4(SDA) / GP5(SCL) @ 100 kHz");
  io::println(" Devices: BME280/BMP280, INA219, MPU6050, SSD1306");
  io::println("================================================");
}

void probe_bme(BoundedI2c0Bus& bus, SensorRig& rig) {
  // BME280 / BMP280 at 0x76 or 0x77
  for (const auto addr : std::array<std::uint8_t, 2>{drivers::Bme280<BoundedI2c0Bus>::kDefaultAddr,
                                                     drivers::Bme280<BoundedI2c0Bus>::kSecondaryAddr}) {
    auto& candidate = rig.bme.emplace(bus, addr);
    if (const auto res = candidate.init(); res.has_value()) {
      io::println("  [ ok ] {} @ {:#04x} (id={:#04x})", candidate.has_humidity() ? "BME280" : "BMP280", addr,
                  candidate.chip_id());
      break;
    }
    rig.bme.reset();
  }
  if (!rig.bme.has_value()) {
    io::println("  [ -- ] BME280/BMP280 not found (0x76/0x77)");
  }
}

// SSD1306 128x64 OLED at 0x3C
void probe_oled(BoundedI2c0Bus& bus, SensorRig& rig) {
  auto& candidate = rig.oled.emplace(bus);
  if (const auto res = candidate.init(); !res.has_value()) {
    io::println("  [ -- ] SSD1306 @ 0x3c: {}", drivers::name(res.error()));
    rig.oled.reset();
    return;
  }
  candidate.clear(false);
  candidate.draw_text(0, 0, "Consulate Sensors");
  candidate.draw_hline(0, 10, 128, true);
  candidate.draw_text(0, 16, "Ready on I2C0");
  if (const auto fl = candidate.flush(); fl.has_value()) {
    io::println("  [ ok ] SSD1306 128x64 @ {:#04x}", candidate.address());
  } else {
    io::println("  [ -- ] SSD1306 @ 0x3c flush failed: {}", drivers::name(fl.error()));
    rig.oled.reset();
  }
}

void probe_all(BoundedI2c0Bus& bus, SensorRig& rig) {
  rig.bme.reset();
  rig.ina.reset();
  rig.imu.reset();
  rig.oled.reset();

  io::println();
  io::println("Probing I2C0 peripherals...");

  probe_bme(bus, rig);

  // INA219 at 0x40
  {
    auto& candidate = rig.ina.emplace(bus);
    if (const auto res = candidate.init(); res.has_value()) {
      io::println("  [ ok ] INA219 @ {:#04x} (cal={})", candidate.address(), candidate.calibration_reg());
    } else {
      io::println("  [ -- ] INA219 @ 0x40: {}", drivers::name(res.error()));
      rig.ina.reset();
    }
  }

  // MPU-6050 at 0x68
  {
    auto& candidate = rig.imu.emplace(bus);
    if (const auto res = candidate.init(); res.has_value()) {
      io::println("  [ ok ] MPU6050 @ {:#04x}", candidate.address());
    } else {
      io::println("  [ -- ] MPU6050 @ 0x68: {}", drivers::name(res.error()));
      rig.imu.reset();
    }
  }

  probe_oled(bus, rig);
}

// The row that the next line of text goes to on the OLED.
struct OledRow {
  int y = 16;
};

// Below the line that is there already. Nothing happens without an OLED, or with one that is full.
void add_oled_line(SensorRig& rig, OledRow& row, std::string_view text) {
  if (rig.oled.has_value() && row.y <= 52) {
    rig.oled->draw_text(0, row.y, text);
    row.y += 12;
  }
}

void show_bme(SensorRig& rig, OledRow& row) {
  const auto r = rig.bme->read();
  if (!r.has_value()) {
    io::println("BME280 read error: {}", drivers::name(r.error()));
    return;
  }
  const auto rh_x10 = static_cast<std::int32_t>((static_cast<std::uint64_t>(r->humidity_pct_x1024) * 10u) >> 10u);
  if (r->has_humidity) {
    io::println("BME280: T={} C  P={} Pa  RH={}%", io::Fixed<2>{r->temp_c_x100}, r->pressure_pa, io::Fixed<1>{rh_x10});
  } else {
    io::println("BMP280: T={} C  P={} Pa", io::Fixed<2>{r->temp_c_x100}, r->pressure_pa);
  }
  auto line = io::BufferSink<24>{};
  io::print(line, "T:{}C P:{}hPa", io::Fixed<2>{r->temp_c_x100}, r->pressure_pa / 100u);
  add_oled_line(rig, row, line.view());
}

void show_ina(SensorRig& rig, OledRow& row) {
  const auto r = rig.ina->read();
  if (!r.has_value()) {
    io::println("INA219 read error: {}", drivers::name(r.error()));
    return;
  }
  io::println("INA219: Vbus={} mV  I={} mA  P={} mW  shunt={} uV{}", r->bus_mv, r->current_ma, r->power_mw, r->shunt_uv,
              r->overflow ? " [OVF]" : "");
  auto line = io::BufferSink<24>{};
  io::print(line, "V:{}mV I:{}mA", r->bus_mv, r->current_ma);
  add_oled_line(rig, row, line.view());
}

void show_imu(SensorRig& rig, OledRow& row) {
  const auto s = rig.imu->read();
  if (!s.has_value()) {
    io::println("MPU6050 read error: {}", drivers::name(s.error()));
    return;
  }
  const auto ax = drivers::accel_to_mg(s->accel_x, rig.imu->accel_range());
  const auto ay = drivers::accel_to_mg(s->accel_y, rig.imu->accel_range());
  const auto az = drivers::accel_to_mg(s->accel_z, rig.imu->accel_range());
  const auto gx = drivers::gyro_to_mdps(s->gyro_x, rig.imu->gyro_range());
  const auto gy = drivers::gyro_to_mdps(s->gyro_y, rig.imu->gyro_range());
  const auto gz = drivers::gyro_to_mdps(s->gyro_z, rig.imu->gyro_range());
  io::println("MPU6050: A=({},{},{}) mg  G=({},{},{}) mdps  T={} C", ax, ay, az, gx, gy, gz,
              io::Fixed<2>{s->temp_c_x100});
  auto line = io::BufferSink<24>{};
  io::print(line, "A:{},{},{}", ax, ay, az);
  add_oled_line(rig, row, line.view());
}

void read_and_display(SensorRig& rig) {
  auto row = OledRow{};

  if (rig.oled.has_value()) {
    rig.oled->clear(false);
    rig.oled->draw_text(0, 0, "Consulate Telemetry");
    rig.oled->draw_hline(0, 10, 128, true);
  }

  if (rig.bme.has_value()) {
    show_bme(rig, row);
  }
  if (rig.ina.has_value()) {
    show_ina(rig, row);
  }
  if (rig.imu.has_value()) {
    show_imu(rig, row);
  }
  if (!rig.bme.has_value() && !rig.ina.has_value() && !rig.imu.has_value()) {
    io::println("No sensors detected (press 'p' to re-probe I2C0).");
    add_oled_line(rig, row, "No sensors found");
  }

  if (rig.oled.has_value()) {
    if (const auto fl = rig.oled->flush(); !fl.has_value()) {
      io::println("SSD1306 flush error: {}", drivers::name(fl.error()));
    }
  }
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::board::pico::I2c0>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Reads I2C sensors and shows them on an OLED">,
                  info::Pins<"LED", rp2040::board::StatusLedPin>, info::Port<rp2040::board::pico::I2c0>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto i2c0 = rp2040::board::pico::I2c0{};
  reset_i2c0(i2c0);

  auto bus = BoundedI2c0Bus{i2c0, timer, usb};
  auto rig = SensorRig{};
  auto streaming = false;
  auto link = io::EdgeDetector{};
  auto heartbeat = time::Periodic{500ms, timer.now_us()};
  auto telemetry_tick = time::Periodic{1000ms, timer.now_us()};

  auto commands = io::CommandTable{
      io::Command{"p", "probe / re-initialize sensors & OLED on I2C0",
                  [&] {
                    probe_all(bus, rig);
                  }},
      io::Command{"r", "read single telemetry snapshot",
                  [&] {
                    read_and_display(rig);
                  }},
      io::Command{"c", "toggle continuous 1 Hz telemetry stream",
                  [&] {
                    streaming = !streaming;
                    io::println("Continuous streaming: {}", streaming ? "ON" : "OFF");
                  }},
      io::HelpCommand{"h"},
  };

  while (true) {
    usb.poll();

    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      print_banner();
      probe_all(bus, rig);
      commands.print_help();
    }

    commands.poll();

    const auto now_us = timer.now_us();
    if (streaming && telemetry_tick.due(now_us)) {
      read_and_display(rig);
    }

    if (heartbeat.due(now_us)) {
      led.toggle();
    }
  }
}
