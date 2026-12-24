#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/NativeUart.hpp"
#include "rp2040/hal/Uart.hpp"
#include "support/PinBoard.hpp"
#include "support/SimulatedBoard.hpp"
#include "support/SimulatedPlatform.hpp"

namespace {

using UartRegs = rp2040::regs::svd::Uart<mmio::SimulatedRp2040AtomicOps>;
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
  EXPECT_TRUE(regs.cr.read<UartRegs::Cr::Ctsen>());
  EXPECT_TRUE(regs.cr.read<UartRegs::Cr::Rtsen>());

  uart.set_loopback(true);
  EXPECT_TRUE(regs.cr.read<UartRegs::Cr::Lbe>());
  uart.set_loopback(false);
  EXPECT_FALSE(regs.cr.read<UartRegs::Cr::Lbe>());

  uart.set_irqs_enabled(/*rx_has_data=*/true, /*tx_needs_data=*/false);
  EXPECT_EQ(regs.imsc.read(), 0x00000050u);  // RTIM | RXIM
  EXPECT_EQ(regs.ifls.read<UartRegs::Ifls::Rxiflsel>(), rp2040::hal::FifoLevel::Eighth);

  uart.clear_irqs<UartRegs::Icr::Rxic, UartRegs::Icr::Rtic>();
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

// --- Pin-aware init ---

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;

struct Uart1Platform : test_support::SimulatedPlatform {
  static constexpr unsigned kInstance = 1u;
};

struct PlatformWithoutInstance {
  std::uint32_t clock_hz() const noexcept { return 125'000'000u; }
  void reset() noexcept {}
  void unreset() noexcept {}
};

template <typename Platform, unsigned Tx, unsigned Rx>
concept CanInitOn = requires(rp2040::hal::Uart<SimOps, Platform>& uart, rp2040::hal::GpioPin<Tx, SimOps>& tx,
                             rp2040::hal::GpioPin<Rx, SimOps>& rx) { uart.init(tx, rx); };

}  // namespace

TEST(Rp2040UartPins, OnlyThePinsOfThisUartAreAccepted) {
  // UART0: TX on GP0, 12, 16, 28 and RX on GP1, 13, 17, 29. UART1: TX on GP4, 8, 20, 24 and RX on GP5, 9, 21, 25.
  using Uart0Platform = test_support::SimulatedPlatform;
  static_assert(CanInitOn<Uart0Platform, 0, 1> && CanInitOn<Uart0Platform, 12, 13> && CanInitOn<Uart0Platform, 28, 29>);
  static_assert(CanInitOn<Uart1Platform, 4, 5> && CanInitOn<Uart1Platform, 8, 9> && CanInitOn<Uart1Platform, 24, 25>);

  static_assert(!CanInitOn<Uart0Platform, 4, 5>, "GP4/GP5 are UART1's");
  static_assert(!CanInitOn<Uart1Platform, 0, 1>, "GP0/GP1 are UART0's");
  static_assert(!CanInitOn<Uart0Platform, 1, 0>, "TX and RX swapped");
  static_assert(!CanInitOn<Uart0Platform, 0, 5>, "TX of one UART with RX of the other");
  static_assert(!CanInitOn<Uart0Platform, 2, 3>, "CTS/RTS pads are not TX/RX");
  static_assert(!CanInitOn<PlatformWithoutInstance, 0, 1>, "a platform that does not say which UART it is");
  SUCCEED();
}

TEST(Rp2040UartPins, InitMuxesTxAndRxAndBringsTheUartUp) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  Uart uart(regs, platform);
  auto board = test_support::PinBoard{};
  auto tx = board.pin<0>();
  auto rx = board.pin<1>();

  const auto actual_baud = uart.init(tx, rx, {.baudrate = 115200});

  EXPECT_EQ(actual_baud, 115207u);
  EXPECT_TRUE(uart.is_enabled());
  EXPECT_EQ(tx.function(), rp2040::hal::GpioFunction::Uart);
  EXPECT_EQ(rx.function(), rp2040::hal::GpioFunction::Uart);
}

TEST(Rp2040UartPins, ThePinsAreReadyBeforeTheUartIsTouched) {
  // A receiver enabled on an unconnected input can take the low line for a start bit, so the mux (and pull-up) must be
  // in place before the block is reset and enabled. reset() is the first thing init() does to the block.
  struct RecordingPlatform : test_support::SimulatedPlatform {
    std::function<void()> on_reset;
    void reset() noexcept {
      on_reset();
      SimulatedPlatform::reset();
    }
  };
  using namespace rp2040::hal;
  UartRegs regs{};
  RecordingPlatform platform{{regs}, {}};
  rp2040::hal::Uart<SimOps, RecordingPlatform> uart(regs, platform);
  auto board = test_support::PinBoard{};
  auto tx = board.pin<0>();
  auto rx = board.pin<1>();
  auto tx_at_reset = GpioFunction::Null;
  auto rx_at_reset = GpioFunction::Null;
  auto rx_pull_at_reset = Pull::None;
  platform.on_reset = [&] {
    tx_at_reset = tx.function();
    rx_at_reset = rx.function();
    rx_pull_at_reset = rx.pull();
  };

  ASSERT_NE(uart.init(tx, rx, {.baudrate = 115200, .rx_pull_up = true}), 0u);

  EXPECT_EQ(tx_at_reset, GpioFunction::Uart);
  EXPECT_EQ(rx_at_reset, GpioFunction::Uart);
  EXPECT_EQ(rx_pull_at_reset, Pull::Up);
}

TEST(Rp2040UartPins, AStoppedClockOrZeroBaudLeavesThePinsAlone) {
  UartRegs regs{};
  test_support::SimulatedPlatform platform{regs};
  Uart uart(regs, platform);
  auto board = test_support::PinBoard{};
  auto tx = board.pin<0>();
  auto rx = board.pin<1>();
  const auto before = tx.function();

  EXPECT_EQ(uart.init(tx, rx, {.baudrate = 0}), 0u);
  platform.peri_clock_hz = 0;
  EXPECT_EQ(uart.init(tx, rx), 0u);

  EXPECT_EQ(tx.function(), before);
  EXPECT_EQ(rx.function(), before);
  EXPECT_EQ(platform.resets, 0u);
}

TEST(Rp2040NativeUart, TheHardwarePlatformNamesItsInstance) {
  // Compile-time only: the hardware platform touches real registers, which the host cannot.
  static_assert(rp2040::hal::Uart0Platform::kInstance == 0u && rp2040::hal::Uart1Platform::kInstance == 1u);
  static_assert(rp2040::hal::UartPlatformWithInstance<rp2040::hal::Uart0Platform>);
  static_assert(rp2040::hal::UartPlatformWithInstance<rp2040::hal::Uart1Platform>);
  static_assert(CanInitOn<rp2040::hal::Uart1Platform, 4, 5> && !CanInitOn<rp2040::hal::Uart1Platform, 0, 1>);
  // The board's UART is the hardware type, built from nothing.
  static_assert(std::is_default_constructible_v<rp2040::board::pico::Uart0>);
  static_assert(!std::is_default_constructible_v<test_support::SimulatedBoard::Uart0>,
                "simulated: needs its registers");
  SUCCEED();
}

TEST(Rp2040NativeUart, TheSimulatedBoardBuildsTheSameTypeAsTheBoardWithSimulatedRegisters) {
  auto board = test_support::SimulatedBoard{};
  auto uart = board.uart0();
  using namespace rp2040::hal;

  const auto baud = uart.init({.baudrate = 115200, .rx_pull_up = true});

  EXPECT_EQ(baud, 115207u);
  EXPECT_TRUE(uart.is_enabled());
  EXPECT_EQ(uart.tx().function(), GpioFunction::Uart);
  EXPECT_EQ(uart.rx().function(), GpioFunction::Uart);
  EXPECT_EQ(uart.rx().pull(), Pull::Up);
  EXPECT_EQ(board.pins.pin<rp2040::board::pico::kDefaultUart0TxPin>().function(), GpioFunction::Uart);
}

TEST(Rp2040NativeUart, ARejectedConfigLeavesThePinsAlone) {
  auto board = test_support::SimulatedBoard{};
  auto uart = board.uart0();
  const auto before = uart.tx().function();

  EXPECT_EQ(uart.init({.baudrate = 0}), 0u);

  EXPECT_EQ(uart.tx().function(), before);
  EXPECT_EQ(uart.rx().function(), before);
}

TEST(Rp2040NativeUart, WrongPinsDoNotCompile) {
  // The static_asserts in NativeUart fire for these, so they are checked through the pin map the class uses.
  using namespace rp2040;
  static_assert(pinmap::is_uart_tx(board::pico::kDefaultUart0TxPin, 0) &&
                pinmap::is_uart_rx(board::pico::kDefaultUart0RxPin, 0));
  static_assert(!pinmap::is_uart_tx(board::pico::kDefaultUart0TxPin, 1));
  SUCCEED();
}
