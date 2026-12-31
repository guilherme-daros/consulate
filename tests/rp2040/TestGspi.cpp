#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Gspi.hpp"

namespace {

using SimOps = mmio::MemoryOps;
using rp2040::hal::gspi_command;
using rp2040::hal::gspi_swap16;
using Bus = rp2040::hal::Gspi<1, 0, 24, 29, 25, 10, SimOps>;

struct Board {
  rp2040::regs::svd::Pio<SimOps> pio{};
  rp2040::regs::svd::Dma<SimOps> dma{};
  rp2040::regs::svd::IoBank0<SimOps> io{};
  rp2040::regs::svd::PadsBank0<SimOps> pads{};
  rp2040::regs::svd::Sio<SimOps> sio{};
  Bus bus{pio, dma, io, pads, sio};
};

std::uint32_t low32(const void* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); }

template <typename Reg>
std::uint32_t raw(const Reg& reg) {
  return *reinterpret_cast<const volatile std::uint32_t*>(&reg);
}

constexpr bool byte_swap(std::uint32_t ctrl) { return (ctrl & (1u << 22u)) != 0u; }
constexpr unsigned dreq(std::uint32_t ctrl) { return (ctrl >> 15u) & 0x3fu; }
constexpr unsigned wrap_top(std::uint32_t execctrl) { return (execctrl >> 12u) & 0x1fu; }

// Runs the program the way a state machine does, against a device that answers `reply`, and records both directions.
struct Wire {
  std::vector<bool> sent;      // what the device sees on the rising edges while the host drives
  std::vector<bool> received;  // what the host samples
  unsigned turnaround_clocks = 0u;
  bool stalled_low = false;
};

Wire run_program(std::uint32_t command, unsigned rx_bits, unsigned last) {
  auto wire = Wire{};
  auto x = 31u;
  auto y = rx_bits - 1u;
  auto tx_left = 32u;
  auto pc = 0u;
  auto driving = true;
  auto line = false;
  auto clock = false;
  for (auto steps = 0u; steps < 1000u; ++steps) {
    const auto instr = pio_programs::kGspiInstructions[pc];
    const auto next_clock = (instr & 0x1000u) != 0u;  // side-set takes effect even if the instruction stalls
    const auto op = instr >> 13u;
    if (op == 3u && tx_left == 0u) {
      wire.stalled_low = !next_clock;
      return wire;
    }
    if (next_clock && !clock) {
      if (driving) {
        wire.sent.push_back(line);
      } else if (wire.received.empty()) {
        ++wire.turnaround_clocks;
      }
    }
    clock = next_clock;
    auto next = pc == last ? 0u : pc + 1u;
    if (op == 3u) {  // out pins, 1
      --tx_left;
      line = ((command >> tx_left) & 1u) != 0u;
    } else if (op == 0u) {  // jmp x-- / jmp y--
      auto& counter = ((instr >> 5u) & 7u) == 2u ? x : y;
      if (counter-- != 0u) {
        next = instr & 0x1fu;
      }
    } else if (op == 7u) {  // set pindirs, 0
      driving = false;
    } else if (op == 2u) {  // in pins, 1
      wire.received.push_back(true);
    }
    pc = next;
  }
  return wire;
}

}  // namespace

TEST(Rp2040GspiTest, CommandLayout) {
  // The first thing cyw43-driver asks: 4 bytes of the read-only test register, bus function, address 0x14.
  static_assert(gspi_command({.address = 0x14u, .size = 4u}) == 0x4000a004u);
  static_assert(gspi_command({.write = true, .function = 2u, .size = 64u}) == 0xe0000040u);
  static_assert(gspi_command({.increment = false, .function = 1u, .address = 0x1ffffu, .size = 1u}) == 0x1ffff801u);
  static_assert(gspi_command({.address = 0xffff'ffffu}) == 0x4ffff800u);  // does not run into the function
  static_assert(gspi_swap16(0x4000a004u) == 0x004004a0u);
  static_assert(gspi_swap16(gspi_swap16(0x12345678u)) == 0x12345678u);
}

TEST(Rp2040GspiTest, ProgramReadsAfterOneTurnaroundClock) {
  const auto wire = run_program(0xa5000001u, 32u, 5u);
  ASSERT_EQ(wire.sent.size(), 32u);
  for (auto i = 0u; i < 32u; ++i) {
    EXPECT_EQ(wire.sent[i], ((0xa5000001u >> (31u - i)) & 1u) != 0u) << "bit " << i;
  }
  EXPECT_EQ(wire.turnaround_clocks, 1u);
  EXPECT_EQ(wire.received.size(), 32u);
  EXPECT_TRUE(wire.stalled_low);
}

TEST(Rp2040GspiTest, ProgramWritesWithoutLettingGoOfTheLine) {
  const auto wire = run_program(0xa5000001u, 32u, pio_programs::gspi::kWriteEnd - 1u);
  EXPECT_EQ(wire.sent.size(), 32u);
  EXPECT_TRUE(wire.received.empty());
  EXPECT_TRUE(wire.stalled_low);
}

TEST(Rp2040GspiTest, InitSetsUpPinsAndLeavesTheDeviceUnselected) {
  Board board;
  ASSERT_TRUE(board.bus.init().has_value());
  EXPECT_NE(board.sio.gpio_out.read() & (1u << 25u), 0u);
  EXPECT_NE(board.sio.gpio_oe.read() & (1u << 25u), 0u);
  EXPECT_EQ(raw(board.pio.input_sync_bypass), 1u << 24u);
  EXPECT_EQ(raw(board.pio.instr_mem0), pio_programs::kGspiInstructions[0]);
  EXPECT_EQ(raw(board.pio.sm0_clkdiv), 2u << 16u);
  EXPECT_EQ(raw(board.pio.ctrl) & 1u, 0u);
}

TEST(Rp2040GspiTest, InitRejectsAnOffsetWithoutRoom) {
  Board board;
  EXPECT_FALSE(board.bus.init({.integer = 2u}, 27u).has_value());
  EXPECT_TRUE(board.bus.init({.integer = 2u}, 26u).has_value());
}

TEST(Rp2040GspiTest, WriteSendsEveryWordAndStopsBeforeTheReadPart) {
  Board board;
  ASSERT_TRUE(board.bus.init({.integer = 2u}, 4u).has_value());
  const auto words = std::array<std::uint32_t, 3>{1u, 2u, 3u};
  board.bus.write(words);
  EXPECT_EQ(board.dma.ch10_read_addr.read(), low32(words.data()));
  EXPECT_EQ(board.dma.ch10_write_addr.read(), low32(&board.pio.txf0));
  EXPECT_EQ(raw(board.dma.ch10_trans_count), 3u);
  EXPECT_TRUE(byte_swap(raw(board.dma.ch10_ctrl_trig)));
  EXPECT_EQ(dreq(raw(board.dma.ch10_ctrl_trig)), 8u);  // PIO1 TX0
  EXPECT_EQ(raw(board.dma.ch11_ctrl_trig), 0u);        // nothing to receive
  EXPECT_EQ(wrap_top(raw(board.pio.sm0_execctrl)), 5u);
  EXPECT_EQ(raw(board.pio.ctrl) & 1u, 0u);
  EXPECT_NE(board.sio.gpio_out.read() & (1u << 25u), 0u);  // no longer selected
}

TEST(Rp2040GspiTest, ReadSendsOneWordAndReceivesTheRest) {
  Board board;
  ASSERT_TRUE(board.bus.init({.integer = 2u}, 4u).has_value());
  auto response = std::array<std::uint32_t, 5>{};
  board.bus.read(0x4000a004u, response);
  EXPECT_EQ(raw(board.dma.ch10_trans_count), 1u);
  EXPECT_EQ(board.dma.ch11_read_addr.read(), low32(&board.pio.rxf0));
  EXPECT_EQ(board.dma.ch11_write_addr.read(), low32(response.data()));
  EXPECT_EQ(raw(board.dma.ch11_trans_count), 5u);
  EXPECT_TRUE(byte_swap(raw(board.dma.ch11_ctrl_trig)));
  EXPECT_EQ(dreq(raw(board.dma.ch11_ctrl_trig)), 12u);  // PIO1 RX0
  EXPECT_EQ(wrap_top(raw(board.pio.sm0_execctrl)), 9u);
  EXPECT_EQ(raw(board.pio.txf0), 5u * 32u - 1u);  // the last counter loaded is the number of bits to receive
  EXPECT_NE(board.sio.gpio_out.read() & (1u << 25u), 0u);
}

TEST(Rp2040GspiTest, EmptyTransfersDoNothing) {
  Board board;
  ASSERT_TRUE(board.bus.init().has_value());
  board.bus.write({});
  board.bus.read(0u, {});
  EXPECT_EQ(raw(board.dma.ch10_ctrl_trig), 0u);
}

TEST(Rp2040GspiTest, DataLineSelectsTheModeAtPowerUpAndIsTheInterruptLater) {
  Board board;
  ASSERT_TRUE(board.bus.init().has_value());
  board.bus.hold_data_low();
  EXPECT_NE(board.sio.gpio_oe.read() & (1u << 24u), 0u);
  EXPECT_EQ(board.sio.gpio_out.read() & (1u << 24u), 0u);
  board.bus.release_data();
  EXPECT_EQ(board.sio.gpio_oe.read() & (1u << 24u), 0u);
  EXPECT_FALSE(board.bus.irq_line());
  mmio::simulate_hw_state(board.sio.gpio_in, 1u << 24u);
  EXPECT_TRUE(board.bus.irq_line());
}

TEST(Rp2040GspiTest, SleepsUntilTheDataLineIsHigh) {
  auto board = Board{};
  auto timer_regs = rp2040::regs::svd::Timer<SimOps>{};
  auto nvic_regs = rp2040::regs::svd::Nvic<SimOps>{};
  auto timer = rp2040::hal::Timer<SimOps>{timer_regs};
  auto alarm = rp2040::hal::TimerAlarm<3, SimOps>{timer};
  const auto nvic = rp2040::hal::Nvic<SimOps>{nvic_regs};
  auto sleeps = 0;
  const auto wfi = [&] {
    ++sleeps;
    EXPECT_EQ(board.io.proc0_irq_ctrl.inte[3].read(), 0x2u);  // GP24, the data line
  };
  board.bus.wait_irq(alarm, nvic, 500u, wfi);
  EXPECT_EQ(sleeps, 1);
  mmio::simulate_hw_state(board.sio.gpio_in, 1u << 24u);
  board.bus.wait_irq(alarm, nvic, 500u, wfi);
  EXPECT_EQ(sleeps, 1);
}
