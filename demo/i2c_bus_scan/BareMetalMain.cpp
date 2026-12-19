#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2c.hpp"
#include "rp2040/hal/I2cSlave.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 I2C bus scan & in-memory I2C slave demo
// (zero pico-sdk, zero newlib, zero printf, zero heap).
//
//   I2C0 (master): GP4 = SDA, GP5 = SCL (100 kHz, internal pull-ups enabled)
//   I2C1 (slave):  GP6 = SDA, GP7 = SCL (address 0x42, 64-byte boost::sml memory engine via I2C1_IRQ)
//
// Jumper GP4 <-> GP6 (SDA) and GP5 <-> GP7 (SCL) to let the Pico scan and read/write
// its own I2C1 slave memory live on a single board.

namespace {

constexpr auto kSlaveAddr = std::uint8_t{0x42u};
constexpr auto kI2cBaudHz = std::uint32_t{100'000u};
constexpr auto kSlaveMemBytes = std::size_t{64u};
constexpr auto kProbeTimeoutUs = std::uint64_t{5'000u};
constexpr auto kTransferTimeoutUs = std::uint64_t{20'000u};

rp2040::hal::I2cSlaveMemEngine<kSlaveMemBytes> g_slave_mem;

void on_i2c1_irq() {
  auto slave = rp2040::hal::I2c<1>{};
  g_slave_mem.service_irq(slave);
}

void init_i2c0_master(rp2040::hal::I2c<0>& i2c0) noexcept {
  const auto resets = rp2040::hal::Resets{};
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::I2c0>();
  (void)i2c0.init({.baudrate_hz = kI2cBaudHz});
}

[[nodiscard]] const char* bus_error_name(drivers::BusError err) noexcept {
  switch (err) {
    case drivers::BusError::InvalidArg:
      return "InvalidArg";
    case drivers::BusError::NotEnabled:
      return "NotEnabled";
    case drivers::BusError::Timeout:
      return "Timeout";
    case drivers::BusError::NackAddress:
      return "NackAddress";
    case drivers::BusError::NackData:
      return "NackData";
    case drivers::BusError::ArbitrationLost:
      return "ArbitrationLost";
    case drivers::BusError::Overrun:
      return "Overrun";
    case drivers::BusError::Busy:
      return "Busy";
  }
  return "Unknown";
}

void print_banner() {
  io::println();
  io::println("================================================");
  io::println(" Consulate — RP2040 Bare-Metal I2C Scan & Slave");
  io::println(" I2C0 master: GP4(SDA) / GP5(SCL) @ 100 kHz");
  io::println(" I2C1 slave : GP6(SDA) / GP7(SCL) @ {:#04x} ({} B)", kSlaveAddr, kSlaveMemBytes);
  io::println(" Loopback   : jumper GP4<->GP6 and GP5<->GP7");
  io::println("================================================");
}

void scan_i2c_bus(rp2040::hal::I2c<0>& i2c0, const auto& timer, rp2040::usb::UsbSerial& usb) {
  io::println();
  io::println("I2C0 Bus Scan (0x00..0x7F):");
  io::println("   0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F");

  auto found = std::size_t{0u};
  for (auto addr = std::uint8_t{0u}; addr < 0x80u; ++addr) {
    if ((addr % 16u) == 0u) {
      io::print("{:02x} ", addr);
    }

    if (rp2040::hal::I2c<0>::is_reserved_addr(addr)) {
      io::print("-");
    } else {
      const auto deadline = timer.now_us() + kProbeTimeoutUs;
      const auto res = i2c0.probe(addr, [&] {
        usb.poll();
        return timer.now_us() < deadline;
      });
      if (!res.has_value()) {
        io::println("!");
        io::println("Scan aborted at {:#04x}: {} (resetting I2C0; check wiring/pull-ups)", addr,
                    bus_error_name(res.error()));
        init_i2c0_master(i2c0);
        return;
      }
      if (*res) {
        io::print("@");
        ++found;
      } else {
        io::print(".");
      }
    }

    if ((addr % 16u) == 15u) {
      io::println();
    } else {
      io::print("  ");
    }
  }
  io::println("Done. {} device(s) responded.", found);
}

void dump_slave_memory() {
  auto snapshot = std::array<std::uint8_t, kSlaveMemBytes>{};
  auto reg_addr = std::size_t{0u};
  auto writes = std::uint32_t{0u};
  auto reads = std::uint32_t{0u};
  {
    const auto lock = rp2040::hal::ScopedIrqDisable{};
    const auto mem = g_slave_mem.memory();
    for (auto i = std::size_t{0u}; i < kSlaveMemBytes; ++i) {
      snapshot[i] = mem[i];
    }
    reg_addr = g_slave_mem.reg_addr();
    writes = g_slave_mem.write_count();
    reads = g_slave_mem.read_count();
  }

  io::println();
  io::println("I2C1 Slave Memory (addr={:#04x}, ptr={:#04x}, writes={}, reads={}):", kSlaveAddr, reg_addr, writes,
              reads);
  for (auto row = std::size_t{0u}; row < kSlaveMemBytes; row += 16u) {
    io::print("  {:02x}:", row);
    for (auto col = std::size_t{0u}; col < 16u; ++col) {
      io::print(" {:02x}", snapshot[row + col]);
    }
    io::println();
  }
}

void test_loopback_write_read(rp2040::hal::I2c<0>& i2c0, const auto& timer, rp2040::usb::UsbSerial& usb,
                              std::uint8_t& counter) {
  const auto base = counter;
  counter = static_cast<std::uint8_t>(counter + 4u);

  const auto tx_frame = std::array<std::byte, 5>{
      std::byte{0x00u},
      std::byte{base},
      std::byte{static_cast<std::uint8_t>(base + 1u)},
      std::byte{static_cast<std::uint8_t>(base + 2u)},
      std::byte{static_cast<std::uint8_t>(base + 3u)},
  };

  const auto wr_deadline = timer.now_us() + kTransferTimeoutUs;
  const auto wr = i2c0.write(kSlaveAddr, tx_frame, [&] {
    usb.poll();
    return timer.now_us() < wr_deadline;
  });
  if (!wr.has_value()) {
    io::println("Write to {:#04x} failed: {} (jumper GP4<->GP6 and GP5<->GP7)", kSlaveAddr, bus_error_name(wr.error()));
    if (wr.error() == drivers::BusError::Timeout) {
      init_i2c0_master(i2c0);
    }
    return;
  }

  // Allow STOP condition to settle on the wire before starting the repeated-START readback.
  timer.busy_wait_us(200u);

  const auto reg_ptr = std::array<std::byte, 1>{std::byte{0x00u}};
  auto rx = std::array<std::byte, 4>{};
  const auto rd_deadline = timer.now_us() + kTransferTimeoutUs;
  const auto rd = i2c0.write_read(kSlaveAddr, reg_ptr, rx, [&] {
    usb.poll();
    return timer.now_us() < rd_deadline;
  });
  if (!rd.has_value()) {
    io::println("write_read from {:#04x} failed: {}", kSlaveAddr, bus_error_name(rd.error()));
    if (rd.error() == drivers::BusError::Timeout) {
      init_i2c0_master(i2c0);
    }
    return;
  }

  const auto match =
      (rx[0] == tx_frame[1]) && (rx[1] == tx_frame[2]) && (rx[2] == tx_frame[3]) && (rx[3] == tx_frame[4]);
  io::println("I2C0 -> {:#04x} [0x00]: tx={:02x} {:02x} {:02x} {:02x} | rx={:02x} {:02x} {:02x} {:02x} [{}]",
              kSlaveAddr, std::to_integer<std::uint8_t>(tx_frame[1]), std::to_integer<std::uint8_t>(tx_frame[2]),
              std::to_integer<std::uint8_t>(tx_frame[3]), std::to_integer<std::uint8_t>(tx_frame[4]),
              std::to_integer<std::uint8_t>(rx[0]), std::to_integer<std::uint8_t>(rx[1]),
              std::to_integer<std::uint8_t>(rx[2]), std::to_integer<std::uint8_t>(rx[3]), match ? "OK" : "MISMATCH");
}

}  // namespace

int main() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  // Pre-seed slave memory with a recognizable ramp pattern.
  const auto slave_mem = g_slave_mem.memory();
  for (auto i = std::size_t{0u}; i < kSlaveMemBytes; ++i) {
    slave_mem[i] = static_cast<std::uint8_t>(i);
  }

  // Bring I2C0 and I2C1 out of reset.
  const auto resets = rp2040::hal::Resets{};
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::I2c0, rp2040::hal::ResetBlock::I2c1>();

  // Mux GP4/GP5 -> I2C0 and GP6/GP7 -> I2C1 with internal pull-ups enabled.
  auto gp4 = rp2040::hal::GpioPin<4>{};
  auto gp5 = rp2040::hal::GpioPin<5>{};
  auto gp6 = rp2040::hal::GpioPin<6>{};
  auto gp7 = rp2040::hal::GpioPin<7>{};
  gp4.set_pulls(rp2040::hal::Pull::Up).set_function(rp2040::hal::GpioFunction::I2c);
  gp5.set_pulls(rp2040::hal::Pull::Up).set_function(rp2040::hal::GpioFunction::I2c);
  gp6.set_pulls(rp2040::hal::Pull::Up).set_function(rp2040::hal::GpioFunction::I2c);
  gp7.set_pulls(rp2040::hal::Pull::Up).set_function(rp2040::hal::GpioFunction::I2c);

  auto i2c0 = rp2040::hal::I2c<0>{};
  auto i2c1 = rp2040::hal::I2c<1>{};
  (void)i2c0.init({.baudrate_hz = kI2cBaudHz});
  (void)i2c1.init_slave(kSlaveAddr, {.baudrate_hz = kI2cBaudHz});

  const auto nvic = rp2040::hal::Nvic{};
  nvic.attach<rp2040::hal::Irq::I2c1>(on_i2c1_irq);

  auto counter = std::uint8_t{0x10u};
  auto link = io::EdgeDetector{};
  auto heartbeat = time::Periodic{500ms, timer.now_us()};

  auto commands = io::CommandTable{
      io::Command{"s", "scan I2C0 bus (GP4/GP5)", [&] { scan_i2c_bus(i2c0, timer, usb); }},
      io::Command{"m", "dump I2C1 slave memory (0x42)", [&] { dump_slave_memory(); }},
      io::Command{"w", "write counter to 0x42 and write_read back",
                  [&] { test_loopback_write_read(i2c0, timer, usb, counter); }},
      io::HelpCommand{"h"},
  };

  while (true) {
    usb.poll();

    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      print_banner();
      commands.print_help();
    }

    commands.poll();

    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
