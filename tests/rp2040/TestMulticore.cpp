#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "mmio/Ops.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Scb.hpp"

namespace {

using SimOps = mmio::MemoryOps;
using SimSioRegs = rp2040::regs::svd::Sio<SimOps>;
using SimPsmRegs = rp2040::regs::svd::Psm<SimOps>;
using SimScbRegs = rp2040::regs::svd::Scb<SimOps>;
using SimNvicRegs = rp2040::regs::svd::Nvic<SimOps>;
using rp2040::hal::Core1LaunchError;
using rp2040::hal::Irq;

constexpr std::uint32_t kFifoVld = 1u << 0u;
constexpr std::uint32_t kFifoRdy = 1u << 1u;
constexpr std::uint32_t kFifoWof = 1u << 2u;
constexpr std::uint32_t kFifoRoe = 1u << 3u;

void core1_entry() {}

template <typename RegT>
std::uint32_t get_raw_reg(const RegT& reg) noexcept {
  return *reinterpret_cast<const volatile std::uint32_t*>(&reg);
}

// Scripted stand-in for Core 1: echoes whatever it was sent unless told to misbehave.
struct ScriptedCore1 {
  std::vector<std::uint32_t> pushed;
  std::uint32_t last = 0u;
  unsigned drains = 0u;
  bool always_wrong = false;
  std::size_t corrupt_push_index = static_cast<std::size_t>(-1);
  std::function<void()> on_push;

  void push_blocking(std::uint32_t word) {
    pushed.push_back(word);
    last = word;
    if (on_push) {
      on_push();
    }
  }

  std::uint32_t pop_blocking() {
    if (always_wrong || pushed.size() - 1u == corrupt_push_index) {
      return last ^ 0xdead0000u;
    }
    return last;
  }

  void drain() { ++drains; }
};

static_assert(rp2040::hal::detail::CoreFifo<ScriptedCore1>);
static_assert(rp2040::hal::detail::CoreFifo<rp2040::hal::SioFifo<SimOps>>);

struct MulticoreFixture : ::testing::Test {
  SimSioRegs sio{};
  SimPsmRegs psm{};
  SimScbRegs scb{};
  SimNvicRegs nvic_regs{};
  rp2040::hal::Multicore<SimOps> mc{sio, psm, scb, nvic_regs};
  alignas(8) std::array<std::uint32_t, 128> stack{};

  [[nodiscard]] std::uint32_t stack_top() const noexcept {
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(stack.data() + stack.size()));
  }
};

// --- SioFifo ---

TEST(Rp2040SioFifoTest, StatusFlagsMapToFifoSt) {
  SimSioRegs sio{};
  rp2040::hal::SioFifo<SimOps> fifo{sio};

  EXPECT_FALSE(fifo.can_push());
  EXPECT_FALSE(fifo.can_pop());

  mmio::simulate_hw_state(sio.fifo_st, kFifoRdy);
  EXPECT_TRUE(fifo.can_push());
  EXPECT_FALSE(fifo.can_pop());

  mmio::simulate_hw_state(sio.fifo_st, kFifoVld | kFifoWof | kFifoRoe);
  EXPECT_FALSE(fifo.can_push());
  EXPECT_TRUE(fifo.can_pop());
  EXPECT_TRUE(fifo.overflowed());
  EXPECT_TRUE(fifo.underflowed());

  // Any write clears the sticky WOF/ROE flags on hardware; the simulation just records the write.
  fifo.clear_status();
  EXPECT_EQ(get_raw_reg(sio.fifo_st), 0u);
}

TEST(Rp2040SioFifoTest, TryPushWritesOnlyWhenTxHasSpace) {
  SimSioRegs sio{};
  rp2040::hal::SioFifo<SimOps> fifo{sio};

  EXPECT_FALSE(fifo.try_push(0x1234u));
  EXPECT_EQ(get_raw_reg(sio.fifo_wr), 0u);

  mmio::simulate_hw_state(sio.fifo_st, kFifoRdy);
  EXPECT_TRUE(fifo.try_push(0xcafef00du));
  EXPECT_EQ(get_raw_reg(sio.fifo_wr), 0xcafef00du);
}

TEST(Rp2040SioFifoTest, TryPopReadsOnlyWhenRxHasData) {
  SimSioRegs sio{};
  rp2040::hal::SioFifo<SimOps> fifo{sio};

  mmio::simulate_hw_state(sio.fifo_rd, 0xabcd0123u);
  EXPECT_FALSE(fifo.try_pop().has_value());

  mmio::simulate_hw_state(sio.fifo_st, kFifoVld);
  const auto word = fifo.try_pop();
  ASSERT_TRUE(word.has_value());
  EXPECT_EQ(*word, 0xabcd0123u);
}

TEST(Rp2040SioFifoTest, BlockingOpsInvokeWaitHookUntilReady) {
  SimSioRegs sio{};
  rp2040::hal::SioFifo<SimOps> fifo{sio};

  auto push_spins = 0;
  fifo.push_blocking(0x55u, [&] {
    if (++push_spins == 3) {
      mmio::simulate_hw_state(sio.fifo_st, kFifoRdy);
    }
  });
  EXPECT_EQ(push_spins, 3);
  EXPECT_EQ(get_raw_reg(sio.fifo_wr), 0x55u);

  auto pop_spins = 0;
  const auto word = fifo.pop_blocking([&] {
    if (++pop_spins == 2) {
      mmio::simulate_hw_state(sio.fifo_rd, 0x77u);
      mmio::simulate_hw_state(sio.fifo_st, kFifoVld);
    }
  });
  EXPECT_EQ(pop_spins, 2);
  EXPECT_EQ(word, 0x77u);
}

TEST(Rp2040SioFifoTest, DrainIsBoundedByHardwareDepth) {
  SimSioRegs sio{};
  rp2040::hal::SioFifo<SimOps> fifo{sio};

  EXPECT_EQ(fifo.drain(), 0u);

  // In simulation VLD never clears on read, so only the depth bound stops the loop.
  mmio::simulate_hw_state(sio.fifo_st, kFifoVld);
  EXPECT_EQ(fifo.drain(), rp2040::hal::kSioFifoDepth);
}

TEST(Rp2040SioFifoTest, IrqLineIsCoreLocal) {
  EXPECT_EQ(rp2040::hal::SioFifo<SimOps>::irq_for_core(0u), Irq::SioProc0);
  EXPECT_EQ(rp2040::hal::SioFifo<SimOps>::irq_for_core(1u), Irq::SioProc1);
}

// --- Core 1 handshake ---

TEST(Rp2040MulticoreHandshakeTest, SendsExpectedSixWordSequence) {
  ScriptedCore1 core1;
  ASSERT_TRUE(rp2040::hal::core1_handshake(core1, 0x20000100u, 0x20041000u, 0x10000201u));

  const auto expected = std::vector<std::uint32_t>{0u, 0u, 1u, 0x20000100u, 0x20041000u, 0x10000201u};
  EXPECT_EQ(core1.pushed, expected);
  // The mailbox is drained before each 0 word.
  EXPECT_EQ(core1.drains, 2u);
}

TEST(Rp2040MulticoreHandshakeTest, MismatchedEchoRestartsSequence) {
  ScriptedCore1 core1;
  core1.corrupt_push_index = 2u;  // Core 1 fumbles the "1" word once.
  ASSERT_TRUE(rp2040::hal::core1_handshake(core1, 0xaau, 0xbbu, 0xccu));

  const auto expected = std::vector<std::uint32_t>{0u, 0u, 1u, 0u, 0u, 1u, 0xaau, 0xbbu, 0xccu};
  EXPECT_EQ(core1.pushed, expected);
  EXPECT_EQ(core1.drains, 4u);
}

TEST(Rp2040MulticoreHandshakeTest, GivesUpAfterRetryBudget) {
  ScriptedCore1 core1;
  core1.always_wrong = true;
  EXPECT_FALSE(rp2040::hal::core1_handshake(core1, 1u, 2u, 3u, /*max_attempts=*/3u));
  EXPECT_EQ(core1.pushed.size(), 3u);
}

// --- Multicore ---

TEST_F(MulticoreFixture, CoreNumAndFifoIrqFollowCpuid) {
  mmio::simulate_hw_state(sio.cpuid, 0u);
  EXPECT_EQ(mc.core_num(), 0u);
  EXPECT_EQ(mc.fifo_irq(), Irq::SioProc0);

  mmio::simulate_hw_state(sio.cpuid, 1u);
  EXPECT_EQ(mc.core_num(), 1u);
  EXPECT_EQ(mc.fifo_irq(), Irq::SioProc1);
}

TEST_F(MulticoreFixture, ResetCore1PulsesProc1AndPreservesOtherBits) {
  const auto other_bits = std::uint32_t{1u << 3u};  // PSM.FRCE_OFF.RESETS, unrelated to Core 1
  mmio::simulate_hw_state(psm.frce_off, other_bits);

  mc.reset_core1();

  EXPECT_EQ(psm.frce_off.read(), other_bits);
  EXPECT_FALSE(psm.frce_off.read<SimPsmRegs::FrceOff::Proc1>());
}

// Core 1 may have been stopped while it claimed a pin; its other locks are the program's business.
TEST_F(MulticoreFixture, ResetCore1FreesThePinClaimLock) {
  mmio::simulate_hw_state(sio.spinlock_st, (1u << rp2040::hal::kPinClaimLockId) | 1u);
  mc.reset_core1();
  EXPECT_EQ(sio.spinlock_st.read(), 1u);
}

TEST_F(MulticoreFixture, LaunchRejectsNullEntry) {
  ScriptedCore1 core1;
  const auto result = mc.launch_core1(nullptr, stack, 0u, core1);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), Core1LaunchError::NullEntry);
  EXPECT_TRUE(core1.pushed.empty());
}

TEST_F(MulticoreFixture, LaunchRejectsBadStacks) {
  ScriptedCore1 core1;

  const auto empty = mc.launch_core1(core1_entry, std::span<std::uint32_t>{}, 0u, core1);
  ASSERT_FALSE(empty.has_value());
  EXPECT_EQ(empty.error(), Core1LaunchError::InvalidStack);

  const auto tiny =
      mc.launch_core1(core1_entry, std::span{stack}.first(rp2040::hal::kMinCore1StackWords - 1u), 0u, core1);
  ASSERT_FALSE(tiny.has_value());
  EXPECT_EQ(tiny.error(), Core1LaunchError::InvalidStack);

  // An odd number of 32-bit words puts the stack top on a 4-byte (not 8-byte) boundary.
  const auto misaligned =
      mc.launch_core1(core1_entry, std::span{stack}.first(rp2040::hal::kMinCore1StackWords + 1u), 0u, core1);
  ASSERT_FALSE(misaligned.has_value());
  EXPECT_EQ(misaligned.error(), Core1LaunchError::InvalidStack);

  EXPECT_TRUE(core1.pushed.empty());
}

TEST_F(MulticoreFixture, LaunchResetsCore1ThenHandshakesWithStackTopAndVtor) {
  ScriptedCore1 core1;
  const auto result = mc.launch_core1(core1_entry, stack, 0x20000100u, core1);
  ASSERT_TRUE(result.has_value());

  ASSERT_EQ(core1.pushed.size(), rp2040::hal::kCore1HandshakeWords);
  EXPECT_EQ(core1.pushed[3], 0x20000100u);
  EXPECT_EQ(core1.pushed[4], stack_top());
  EXPECT_EQ(core1.pushed[5], static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&core1_entry)));
  // Core 1 was released from forced-off after the reset pulse.
  EXPECT_EQ(psm.frce_off.read() & rp2040::hal::kPsmProc1Mask, 0u);
}

TEST_F(MulticoreFixture, LaunchPassesVtorWordThrough) {
  ScriptedCore1 core1;
  const auto result = mc.launch_core1(core1_entry, stack, 0x20000400u, core1);
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(core1.pushed[3], 0x20000400u);
}

TEST_F(MulticoreFixture, LaunchReportsHandshakeFailure) {
  ScriptedCore1 core1;
  core1.always_wrong = true;
  const auto result = mc.launch_core1(core1_entry, stack, 0u, core1);
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), Core1LaunchError::HandshakeFailed);
}

TEST_F(MulticoreFixture, LaunchMasksFifoIrqDuringHandshakeAndRestoresIt) {
  rp2040::hal::Nvic<SimOps> nvic{nvic_regs};
  nvic.enable(Irq::SioProc0);

  auto enabled_during_handshake = true;
  ScriptedCore1 core1;
  core1.on_push = [&] {
    enabled_during_handshake = nvic.is_enabled(Irq::SioProc0);
  };

  ASSERT_TRUE(mc.launch_core1(core1_entry, stack, 0u, core1).has_value());
  EXPECT_FALSE(enabled_during_handshake);
  EXPECT_TRUE(nvic.is_enabled(Irq::SioProc0));
}

TEST_F(MulticoreFixture, LaunchLeavesDisabledFifoIrqDisabled) {
  rp2040::hal::Nvic<SimOps> nvic{nvic_regs};
  ScriptedCore1 core1;
  ASSERT_TRUE(mc.launch_core1(core1_entry, stack, 0u, core1).has_value());
  EXPECT_FALSE(nvic.is_enabled(Irq::SioProc0));
}

TEST(Rp2040Core1StackTest, IsEightByteAlignedAndConvertsToSpan) {
  rp2040::hal::Core1Stack<128> stack;
  EXPECT_EQ(reinterpret_cast<std::uintptr_t>(stack.words.data()) % 8u, 0u);
  EXPECT_EQ(sizeof(stack) % 8u, 0u);
  const std::span<std::uint32_t> view = stack;
  EXPECT_EQ(view.size(), 128u);
  EXPECT_EQ(view.data(), stack.words.data());
}

}  // namespace
