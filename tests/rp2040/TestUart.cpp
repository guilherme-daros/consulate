#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Uart.hpp"
#include "support/SimulatedPlatform.hpp"

namespace {

using UartRegs = rp2040::regs::Uart<mmio::SimulatedRp2040AtomicOps>;
using Uart = rp2040::hal::Uart<mmio::SimulatedRp2040AtomicOps, test_support::SimulatedPlatform>;

}  // namespace

TEST(Rp2040UartDriverTest, InitConfiguresBaudFormatAndEnablesUart) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  Uart uart(regs, platform);

  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});

  EXPECT_EQ(platform.resets, 1u);
  EXPECT_EQ(platform.unresets, 1u);
  EXPECT_EQ(platform.total_wait_us, 0u);
  EXPECT_EQ(actual_baud, 115207u);
  EXPECT_EQ(regs.ibrd.read(), 67u);
  EXPECT_EQ(regs.fbrd.read(), 52u);
  EXPECT_EQ(regs.lcr_h.read(), 0x00000070u);  // 8N1 + FEN
  EXPECT_EQ(regs.cr.read(), 0x00000301u);     // RXE | TXE | UARTEN
  EXPECT_EQ(regs.dmacr.read(), 0x00000003u);  // TXDMAE | RXDMAE
  EXPECT_TRUE(uart.is_enabled());
}

TEST(Rp2040UartDriverTest, InitReturnsZeroWhenPeriClockStopped) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  platform.peri_clock_hz = 0;
  Uart uart(regs, platform);

  EXPECT_EQ(uart.init(), 0u);
  EXPECT_EQ(platform.resets, 0u);
}

TEST(Rp2040UartDriverTest, SetFormatWhileEnabledTriggersLcrDrainGuard) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  Uart uart(regs, platform);

  uart.init({.baudrate = 115200});
  uart.set_format(rp2040::hal::WordLength::Bits7, rp2040::hal::StopBits::Two, rp2040::hal::Parity::Even);

  EXPECT_GT(platform.total_wait_us, 100u);
  EXPECT_LT(platform.total_wait_us, 160u);
  EXPECT_TRUE(uart.is_enabled());
  EXPECT_EQ(regs.lcr_h.read(), 0x0000005eu);
}

TEST(Rp2040UartDriverTest, FlowControlLoopbackIrqsAndClearFlags) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  Uart uart(regs, platform);

  uart.init();
  uart.set_hw_flow(/*cts=*/true, /*rts=*/true);
  EXPECT_TRUE(regs.cr.read<UartRegs::Cr::CtsEn>());
  EXPECT_TRUE(regs.cr.read<UartRegs::Cr::RtsEn>());

  uart.set_loopback(true);
  EXPECT_TRUE(regs.cr.read<UartRegs::Cr::Lbe>());
  uart.set_loopback(false);
  EXPECT_FALSE(regs.cr.read<UartRegs::Cr::Lbe>());

  uart.set_irqs_enabled(/*rx_has_data=*/true, /*tx_needs_data=*/false);
  EXPECT_EQ(regs.imsc.read(), 0x00000050u);  // RTIM | RXIM
  EXPECT_EQ(regs.ifls.read<UartRegs::Ifls::RxIflSel>(), rp2040::hal::FifoLevel::Eighth);

  uart.clear_irqs<UartRegs::Icr::RxIc, UartRegs::Icr::RtIc>();
  const auto icr_written = *reinterpret_cast<const volatile std::uint32_t*>(&regs.icr);
  EXPECT_EQ(icr_written, 0x00000050u);
}

TEST(Rp2040UartDriverTest, BlockingTxAndRxFrameErrorDecoding) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  Uart uart(regs, platform);

  uart.init();
  uart.puts("Hi");
  EXPECT_EQ(regs.dr.read<UartRegs::Dr::Data>(), static_cast<std::uint32_t>('i'));

  mmio::simulate_hw_state(regs.fr, 0x00000080u);  // RXFE=0 (data available)
  mmio::simulate_hw_state(regs.dr, UartRegs::Dr::Pe::shifted_mask | static_cast<std::uint32_t>('Z'));

  const rp2040::hal::RxFrame frame = uart.read_frame_blocking();
  EXPECT_EQ(frame.data, static_cast<std::uint8_t>('Z'));
  EXPECT_TRUE(frame.has_error());
  EXPECT_TRUE(frame.parity_error);
  EXPECT_FALSE(frame.framing_error);
  EXPECT_FALSE(frame.break_error);
  EXPECT_FALSE(frame.overrun_error);
}
