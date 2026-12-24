#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/regs/svd/Nvic.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimNvicRegs = rp2040::regs::svd::Nvic<SimOps>;

int g_handler_calls = 0;

void dummy_handler_a() { g_handler_calls += 1; }
void dummy_handler_b() { g_handler_calls += 10; }

}  // namespace

TEST(Rp2040NvicTest, EnableDisableAndMaskOperations) {
  SimNvicRegs regs{};
  rp2040::hal::Nvic<SimOps> nvic(regs);

  EXPECT_FALSE(nvic.is_enabled<rp2040::hal::Irq::IoBank0>());
  EXPECT_EQ(nvic.enabled_mask(), 0u);

  // Enabling an IRQ must clear any stale pending bit before setting ISER.
  nvic.set_pending<rp2040::hal::Irq::IoBank0>();
  EXPECT_TRUE(nvic.is_pending<rp2040::hal::Irq::IoBank0>());

  nvic.enable<rp2040::hal::Irq::IoBank0>();
  EXPECT_TRUE(nvic.is_enabled<rp2040::hal::Irq::IoBank0>());
  EXPECT_FALSE(nvic.is_pending<rp2040::hal::Irq::IoBank0>());
  EXPECT_EQ(nvic.enabled_mask(), 1u << 13u);

  nvic.enable(rp2040::hal::Irq::Uart0);
  EXPECT_EQ(nvic.enabled_mask(), (1u << 13u) | (1u << 20u));

  nvic.disable<rp2040::hal::Irq::IoBank0>();
  EXPECT_FALSE(nvic.is_enabled<rp2040::hal::Irq::IoBank0>());
  EXPECT_TRUE(nvic.is_enabled(rp2040::hal::Irq::Uart0));

  nvic.set_enabled<rp2040::hal::Irq::Uart0>(false);
  EXPECT_EQ(nvic.enabled_mask(), 0u);
}

TEST(Rp2040NvicTest, PendingFlagSetAndClear) {
  SimNvicRegs regs{};
  rp2040::hal::Nvic<SimOps> nvic(regs);

  EXPECT_FALSE(nvic.is_pending<rp2040::hal::Irq::Timer0>());
  nvic.set_pending<rp2040::hal::Irq::Timer0>();
  nvic.set_pending(rp2040::hal::Irq::PwmWrap);

  EXPECT_TRUE(nvic.is_pending<rp2040::hal::Irq::Timer0>());
  EXPECT_TRUE(nvic.is_pending(rp2040::hal::Irq::PwmWrap));
  EXPECT_FALSE(nvic.is_pending<rp2040::hal::Irq::IoBank0>());

  nvic.clear_pending<rp2040::hal::Irq::Timer0>();
  EXPECT_FALSE(nvic.is_pending<rp2040::hal::Irq::Timer0>());
  EXPECT_TRUE(nvic.is_pending(rp2040::hal::Irq::PwmWrap));
}

TEST(Rp2040NvicTest, PriorityEncodingAcrossIprWordsAndLanes) {
  SimNvicRegs regs{};
  rp2040::hal::Nvic<SimOps> nvic(regs);

  // IO_IRQ_BANK0 = 13 -> IPR3 (word 3), byte lane 1 (bits [15:14])
  nvic.set_priority<rp2040::hal::Irq::IoBank0>(rp2040::hal::IrqPriority::Low);
  EXPECT_EQ(nvic.priority<rp2040::hal::Irq::IoBank0>(), rp2040::hal::IrqPriority::Low);
  EXPECT_EQ(regs.ipr[3].read(), 0x00008000u);

  // DMA_IRQ_1 = 12 -> IPR3 (word 3), byte lane 0 (bits [7:6]); must preserve lane 1!
  nvic.set_priority<rp2040::hal::Irq::Dma1>(rp2040::hal::IrqPriority::Lowest);
  EXPECT_EQ(regs.ipr[3].read(), 0x000080c0u);
  EXPECT_EQ(nvic.priority<rp2040::hal::Irq::Dma1>(), rp2040::hal::IrqPriority::Lowest);
  EXPECT_EQ(nvic.priority<rp2040::hal::Irq::IoBank0>(), rp2040::hal::IrqPriority::Low);

  // SPARE_IRQ_5 = 31 -> IPR7 (word 7), byte lane 3 (bits [31:30])
  nvic.set_priority(rp2040::hal::Irq::Spare5, rp2040::hal::IrqPriority::High);
  EXPECT_EQ(regs.ipr[7].read(), 0x40000000u);
  EXPECT_EQ(nvic.priority(rp2040::hal::Irq::Spare5), rp2040::hal::IrqPriority::High);

  // Lowering back to Highest clears the lane cleanly.
  nvic.set_priority<rp2040::hal::Irq::IoBank0>(rp2040::hal::IrqPriority::Highest);
  EXPECT_EQ(regs.ipr[3].read(), 0x000000c0u);
  EXPECT_EQ(nvic.priority<rp2040::hal::Irq::IoBank0>(), rp2040::hal::IrqPriority::Highest);
}

TEST(Rp2040NvicTest, VectorTableHandlerInstallAndDispatch) {
  SimNvicRegs regs{};
  std::array<rp2040::hal::IrqHandler, rp2040::regs::kVtableEntryCount> vtable{};
  rp2040::hal::Nvic<SimOps> nvic(regs, vtable);

  EXPECT_EQ(nvic.handler<rp2040::hal::Irq::IoBank0>(), nullptr);

  nvic.set_handler<rp2040::hal::Irq::IoBank0>(dummy_handler_a);
  nvic.set_handler(rp2040::hal::Irq::Uart0, dummy_handler_b);

  EXPECT_EQ(vtable[16u + 13u], dummy_handler_a);
  EXPECT_EQ(vtable[16u + 20u], dummy_handler_b);
  EXPECT_EQ(nvic.handler<rp2040::hal::Irq::IoBank0>(), dummy_handler_a);
  EXPECT_EQ(nvic.handler(rp2040::hal::Irq::Uart0), dummy_handler_b);

  g_handler_calls = 0;
  {
    rp2040::hal::ScopedIrqDisable guard;
    nvic.handler<rp2040::hal::Irq::IoBank0>()();
    nvic.handler(rp2040::hal::Irq::Uart0)();
  }
  EXPECT_EQ(g_handler_calls, 11);
}

TEST(Rp2040NvicTest, SettersReturnTheNvicSoSeveralLinesCanBeWiredInOneExpression) {
  SimNvicRegs regs{};
  std::array<rp2040::hal::IrqHandler, rp2040::regs::kVtableEntryCount> vtable{};
  rp2040::hal::Nvic<SimOps> nvic(regs, vtable);
  using rp2040::hal::Irq;

  EXPECT_EQ(&nvic.enable(Irq::Uart0), &nvic);

  nvic.set_handler<Irq::IoBank0>(dummy_handler_a)
      .set_handler(Irq::Uart1, dummy_handler_b)
      .enable<Irq::IoBank0>()
      .disable<Irq::Uart0>()
      .set_pending<Irq::Uart1>();
  EXPECT_EQ(nvic.handler<Irq::IoBank0>(), dummy_handler_a);
  EXPECT_EQ(nvic.handler(Irq::Uart1), dummy_handler_b);
  EXPECT_TRUE(nvic.is_enabled<Irq::IoBank0>());
  EXPECT_FALSE(nvic.is_enabled<Irq::Uart0>());
  EXPECT_TRUE(nvic.is_pending<Irq::Uart1>());
}

TEST(Rp2040NvicTest, AttachInstallsTheHandlerAndUnmasksTheLine) {
  SimNvicRegs regs{};
  std::array<rp2040::hal::IrqHandler, rp2040::regs::kVtableEntryCount> vtable{};
  rp2040::hal::Nvic<SimOps> nvic(regs, vtable);
  using rp2040::hal::Irq;

  nvic.attach<Irq::IoBank0>(dummy_handler_a).attach(Irq::Uart0, dummy_handler_b);

  EXPECT_EQ(nvic.handler<Irq::IoBank0>(), dummy_handler_a);
  EXPECT_EQ(nvic.handler(Irq::Uart0), dummy_handler_b);
  EXPECT_TRUE(nvic.is_enabled<Irq::IoBank0>());
  EXPECT_TRUE(nvic.is_enabled(Irq::Uart0));
}

TEST(Rp2040NvicTest, WithoutAVectorTableSetHandlerStillReturnsTheNvic) {
  SimNvicRegs regs{};
  rp2040::hal::Nvic<SimOps> nvic(regs);

  EXPECT_EQ(&nvic.set_handler(rp2040::hal::Irq::Uart0, dummy_handler_a), &nvic);
}
