#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/Uart.hpp"
#include "rp2040/UartDriver.hpp"
#include "support/SimulatedPlatform.hpp"

namespace {

using Uart = rp2040::UartHw<mmio::SimulatedRp2040AtomicOps>;
using Driver = rp2040::UartDriver<mmio::SimulatedRp2040AtomicOps, test_support::SimulatedPlatform>;

}  // namespace

TEST(Rp2040UartDriverTest, InitConfiguresBaudFormatAndEnablesUart) {
  Uart hw{};
  test_support::SimulatedPlatform platform{hw};
  Driver uart(hw, platform);

  const std::uint32_t actual_baud = uart.init({.baudrate = 115200});

  EXPECT_EQ(platform.resets, 1u);
  EXPECT_EQ(platform.unresets, 1u);
  EXPECT_EQ(platform.total_wait_us, 0u);  // Disabled during init -> no drain wait
  EXPECT_EQ(actual_baud, 115207u);        // 125 MHz / (16 * 67.8125)
  EXPECT_EQ(hw.ibrd.read(), 67u);
  EXPECT_EQ(hw.fbrd.read(), 52u);
  EXPECT_EQ(hw.lcr_h.read(), 0x00000070u);  // 8N1 + FEN
  EXPECT_EQ(hw.cr.read(), 0x00000301u);     // RXE | TXE | UARTEN
  EXPECT_EQ(hw.dmacr.read(), 0x00000003u);  // TXDMAE | RXDMAE
  EXPECT_TRUE(uart.is_enabled());
}

TEST(Rp2040UartDriverTest, InitReturnsZeroWhenPeriClockStopped) {
  Uart hw{};
  test_support::SimulatedPlatform platform{hw};
  platform.peri_clock_hz = 0;
  Driver uart(hw, platform);

  EXPECT_EQ(uart.init(), 0u);
  EXPECT_EQ(platform.resets, 0u);
}

TEST(Rp2040UartDriverTest, SetFormatWhileEnabledTriggersLcrDrainGuard) {
  Uart hw{};
  test_support::SimulatedPlatform platform{hw};
  Driver uart(hw, platform);

  uart.init({.baudrate = 115200});
  uart.set_format(rp2040::WordLength::Bits7, rp2040::StopBits::Two, rp2040::Parity::Even);

  // 15 baud periods @ 115200 baud ~= 130 us
  EXPECT_GT(platform.total_wait_us, 100u);
  EXPECT_LT(platform.total_wait_us, 160u);
  EXPECT_TRUE(uart.is_enabled());           // LcrGuard restored UARTCR
  EXPECT_EQ(hw.lcr_h.read(), 0x0000005eu);  // WLEN=7 | FEN | STP2 | EPS | PEN
}

TEST(Rp2040UartDriverTest, FlowControlIrqsAndClearFlags) {
  Uart hw{};
  test_support::SimulatedPlatform platform{hw};
  Driver uart(hw, platform);

  uart.init();
  uart.set_hw_flow(/*cts=*/true, /*rts=*/true);
  EXPECT_TRUE(hw.cr.read<Uart::Cr::CtsEn>());
  EXPECT_TRUE(hw.cr.read<Uart::Cr::RtsEn>());

  uart.set_irqs_enabled(/*rx_has_data=*/true, /*tx_needs_data=*/false);
  EXPECT_EQ(hw.imsc.read(), 0x00000050u);  // RTIM | RXIM
  EXPECT_EQ(hw.ifls.read<Uart::Ifls::RxIflSel>(), rp2040::FifoLevel::Eighth);

  uart.clear_irqs<Uart::Icr::RxIc, Uart::Icr::RtIc>();
  const auto icr_written = *reinterpret_cast<const volatile std::uint32_t*>(&hw.icr);
  EXPECT_EQ(icr_written, 0x00000050u);
}

TEST(Rp2040UartDriverTest, BlockingTxAndRxFrameErrorDecoding) {
  Uart hw{};
  test_support::SimulatedPlatform platform{hw};
  Driver uart(hw, platform);

  uart.init();
  uart.puts("Hi");
  EXPECT_EQ(hw.dr.read<Uart::Dr::Data>(), static_cast<std::uint32_t>('i'));

  // Emulate an incoming byte 'Z' with parity error set in UARTDR
  mmio::simulate_hw_state(hw.fr, 0x00000080u);  // RXFE=0 (data available)
  mmio::simulate_hw_state(hw.dr, Uart::Dr::Pe::shifted_mask | static_cast<std::uint32_t>('Z'));

  const rp2040::RxFrame frame = uart.read_frame_blocking();
  EXPECT_EQ(frame.data, static_cast<std::uint8_t>('Z'));
  EXPECT_TRUE(frame.has_error());
  EXPECT_TRUE(frame.parity_error);
  EXPECT_FALSE(frame.framing_error);
  EXPECT_FALSE(frame.break_error);
  EXPECT_FALSE(frame.overrun_error);
}
