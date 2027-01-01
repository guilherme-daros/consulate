#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "hardware/irq.h"
#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2c.hpp"
#include "rp2040/hal/I2cSlaveMemEngine.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"

// pico-sdk comparison build of the I2C bus scan & in-memory slave demo:
// uses our rp2040::hal::I2c + boost::sml I2cSlaveMemEngine on top of pico_stdlib USB stdio.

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

void print_banner() {
  std::printf("\r\n================================================\r\n");
  std::printf(" Consulate — pico-sdk I2C Scan & Slave\r\n");
  std::printf(" I2C0 master: GP4(SDA) / GP5(SCL) @ 100 kHz\r\n");
  std::printf(" I2C1 slave : GP6(SDA) / GP7(SCL) @ 0x%02x (%u B)\r\n", static_cast<unsigned>(kSlaveAddr),
              static_cast<unsigned>(kSlaveMemBytes));
  std::printf(" Commands   : [s]can, [m]em dump, [w]rite_read, [h]elp\r\n");
  std::printf("================================================\r\n");
}

void end_cell(std::uint8_t addr) {
  if ((addr % 16u) == 15u) {
    std::printf("\r\n");
  } else {
    std::printf("  ");
  }
}

void scan_i2c_bus(rp2040::hal::I2c<0>& i2c0, const auto& timer) {
  std::printf("\r\nI2C0 Bus Scan (0x00..0x7F):\r\n");
  std::printf("   0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F\r\n");

  auto found = std::size_t{0u};
  for (auto addr = std::uint8_t{0u}; addr < 0x80u; ++addr) {
    if ((addr % 16u) == 0u) {
      std::printf("%02x ", static_cast<unsigned>(addr));
    }

    if (rp2040::hal::I2c<0>::is_reserved_addr(addr)) {
      std::printf("-");
    } else {
      const auto deadline = timer.now_us() + kProbeTimeoutUs;
      const auto res = i2c0.probe(addr, [&] {
        return timer.now_us() < deadline;
      });
      if (!res.has_value()) {
        std::printf("!\r\nScan aborted at 0x%02x: %s (resetting I2C0)\r\n", static_cast<unsigned>(addr),
                    drivers::name(res.error()));
        init_i2c0_master(i2c0);
        return;
      }
      if (*res) {
        std::printf("@");
        ++found;
      } else {
        std::printf(".");
      }
    }

    end_cell(addr);
  }
  std::printf("Done. %u device(s) responded.\r\n", static_cast<unsigned>(found));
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

  std::printf("\r\nI2C1 Slave Memory (addr=0x%02x, ptr=0x%02x, writes=%lu, reads=%lu):\r\n",
              static_cast<unsigned>(kSlaveAddr), static_cast<unsigned>(reg_addr), static_cast<unsigned long>(writes),
              static_cast<unsigned long>(reads));
  for (auto row = std::size_t{0u}; row < kSlaveMemBytes; row += 16u) {
    std::printf("  %02x:", static_cast<unsigned>(row));
    for (auto col = std::size_t{0u}; col < 16u; ++col) {
      std::printf(" %02x", static_cast<unsigned>(snapshot[row + col]));
    }
    std::printf("\r\n");
  }
}

void test_loopback_write_read(rp2040::hal::I2c<0>& i2c0, const auto& timer, std::uint8_t& counter) {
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
    return timer.now_us() < wr_deadline;
  });
  if (!wr.has_value()) {
    std::printf("Write to 0x%02x failed: %s (jumper GP4<->GP6 and GP5<->GP7)\r\n", static_cast<unsigned>(kSlaveAddr),
                drivers::name(wr.error()));
    if (wr.error() == drivers::BusError::Timeout) {
      init_i2c0_master(i2c0);
    }
    return;
  }

  timer.busy_wait_us(200u);

  const auto reg_ptr = std::array<std::byte, 1>{std::byte{0x00u}};
  auto rx = std::array<std::byte, 4>{};
  const auto rd_deadline = timer.now_us() + kTransferTimeoutUs;
  const auto rd = i2c0.write_read(kSlaveAddr, reg_ptr, rx, [&] {
    return timer.now_us() < rd_deadline;
  });
  if (!rd.has_value()) {
    std::printf("write_read from 0x%02x failed: %s\r\n", static_cast<unsigned>(kSlaveAddr), drivers::name(rd.error()));
    if (rd.error() == drivers::BusError::Timeout) {
      init_i2c0_master(i2c0);
    }
    return;
  }

  const auto match =
      (rx[0] == tx_frame[1]) && (rx[1] == tx_frame[2]) && (rx[2] == tx_frame[3]) && (rx[3] == tx_frame[4]);
  std::printf("I2C0 -> 0x%02x [0x00]: tx=%02x %02x %02x %02x | rx=%02x %02x %02x %02x [%s]\r\n",
              static_cast<unsigned>(kSlaveAddr), static_cast<unsigned>(std::to_integer<std::uint8_t>(tx_frame[1])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(tx_frame[2])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(tx_frame[3])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(tx_frame[4])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(rx[0])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(rx[1])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(rx[2])),
              static_cast<unsigned>(std::to_integer<std::uint8_t>(rx[3])), match ? "OK" : "MISMATCH");
}

void run_command(int ch, auto& i2c0, const auto& timer, std::uint8_t& counter) {
  switch (ch) {
    case 's':
      scan_i2c_bus(i2c0, timer);
      break;
    case 'm':
      dump_slave_memory();
      break;
    case 'w':
      test_loopback_write_read(i2c0, timer, counter);
      break;
    case 'h':
      print_banner();
      break;
    default:
      break;
  }
}

}  // namespace

static_assert(
    rp2040::hal::pins_are_exclusive<rp2040::board::pico::LedPin, rp2040::hal::GpioPin<4>, rp2040::hal::GpioPin<5>,
                                    rp2040::hal::GpioPin<6>, rp2040::hal::GpioPin<7>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Scans I2C0, with a memory slave on I2C1 to find">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>,
                                     info::Port<rp2040::board::pico::I2c0>, info::Port<rp2040::board::pico::I2c1>>;

int main() {
  stdio_init_all();

  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  const auto timer = rp2040::hal::Timer{};

  const auto slave_mem = g_slave_mem.memory();
  for (auto i = std::size_t{0u}; i < kSlaveMemBytes; ++i) {
    slave_mem[i] = static_cast<std::uint8_t>(i);
  }

  const auto resets = rp2040::hal::Resets{};
  resets.reset_unreset_block_blocking<rp2040::hal::ResetBlock::I2c0, rp2040::hal::ResetBlock::I2c1>();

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

  irq_set_exclusive_handler(I2C1_IRQ, on_i2c1_irq);
  irq_set_enabled(I2C1_IRQ, true);

  auto counter = std::uint8_t{0x10u};
  auto banner_printed = false;
  auto next_blink_us = timer.now_us() + 500'000u;

  while (true) {
    if (!banner_printed && stdio_usb_connected()) {
      banner_printed = true;
      print_banner();
    }

    const auto now_us = timer.now_us();
    if (now_us >= next_blink_us) {
      next_blink_us = now_us + 500'000u;
      led.toggle();
    }

    const auto ch = getchar_timeout_us(10'000);
    if (ch == PICO_ERROR_TIMEOUT) {
      continue;
    }
    run_command(ch, i2c0, timer, counter);
  }
}
