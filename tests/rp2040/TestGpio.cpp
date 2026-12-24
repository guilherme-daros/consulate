#include <gtest/gtest.h>

#include <cstdint>
#include <utility>
#include <vector>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimIo = rp2040::regs::svd::IoBank0<SimOps>;
using SimPads = rp2040::regs::svd::PadsBank0<SimOps>;
using SimSio = rp2040::regs::svd::Sio<SimOps>;

struct MockGpioHardware {
  SimIo io{};
  SimPads pads{};
  SimSio sio{};

  MockGpioHardware() {
    for (unsigned i = 0; i < rp2040::regs::kNumBank0Gpios; ++i) {
      mmio::simulate_hw_state(pads.io[i], 0x00000056u);
      mmio::simulate_hw_state(io.io[i].ctrl, static_cast<std::uint32_t>(rp2040::hal::GpioFunction::Null));
    }
  }
};

}  // namespace

TEST(Rp2040PinMapTest, CompileTimePeripheralMappingsMatchDatasheet) {
  using namespace rp2040::pinmap;

  // UART0 / UART1
  static_assert(is_uart_tx(0, 0) && is_uart_rx(1, 0) && is_uart_cts(2, 0) && is_uart_rts(3, 0));
  static_assert(is_uart_tx(12, 0) && is_uart_rx(13, 0) && is_uart_tx(16, 0) && is_uart_rx(29, 0));
  static_assert(is_uart_tx(4, 1) && is_uart_rx(5, 1) && is_uart_tx(8, 1) && is_uart_rts(27, 1));
  static_assert(!is_uart_tx(1, 0) && !is_uart_tx(4, 0) && !is_uart_tx(30, 0));

  // I2C0 / I2C1
  static_assert(is_i2c_sda(0, 0) && is_i2c_scl(1, 0) && is_i2c_sda(2, 1) && is_i2c_scl(3, 1));
  static_assert(is_i2c_sda(20, 0) && is_i2c_scl(21, 0) && is_i2c_sda(26, 1) && is_i2c_scl(27, 1));

  // SPI0 / SPI1
  static_assert(is_spi_rx(0, 0) && is_spi_csn(1, 0) && is_spi_sck(2, 0) && is_spi_tx(3, 0));
  static_assert(is_spi_rx(8, 1) && is_spi_csn(9, 1) && is_spi_sck(10, 1) && is_spi_tx(11, 1));
  static_assert(is_spi_rx(16, 0) && is_spi_tx(19, 0) && is_spi_rx(24, 1) && is_spi_csn(29, 1));

  // PWM slices & channels
  static_assert(pwm_slice(0) == 0 && pwm_channel(0) == PwmChannel::A);
  static_assert(pwm_slice(1) == 0 && pwm_channel(1) == PwmChannel::B);
  static_assert(pwm_slice(15) == 7 && pwm_channel(15) == PwmChannel::B);
  static_assert(pwm_slice(16) == 0 && pwm_channel(16) == PwmChannel::A);
  static_assert(pwm_slice(25) == 4 && pwm_channel(25) == PwmChannel::B);

  // ADC
  static_assert(!is_adc_pin(25) && is_adc_pin(26) && is_adc_pin(29) && !is_adc_pin(30));
  static_assert(adc_channel(26) == 0 && adc_channel(29) == 3);

  SUCCEED();
}

TEST(Rp2040GpioTest, SetFunctionDeinitAndSignalOverrides) {
  MockGpioHardware hw;
  mmio::simulate_hw_state(hw.pads.io[0], 0x00000080u);  // OD=1, IE=0

  rp2040::hal::GpioPin<0, SimOps> pin(hw.io, hw.pads, hw.sio);
  pin.set_function(rp2040::hal::GpioFunction::Uart);

  EXPECT_EQ(pin.function(), rp2040::hal::GpioFunction::Uart);
  EXPECT_TRUE(pin.input_enabled());
  EXPECT_FALSE(pin.output_disabled());

  pin.set_out_override(rp2040::hal::SignalOverride::Invert);
  pin.set_oe_override(rp2040::hal::SignalOverride::High);
  pin.set_in_override(rp2040::hal::SignalOverride::Low);
  pin.set_irq_override(rp2040::hal::SignalOverride::Invert);

  EXPECT_EQ(pin.out_override(), rp2040::hal::SignalOverride::Invert);
  EXPECT_EQ(pin.oe_override(), rp2040::hal::SignalOverride::High);
  EXPECT_EQ(pin.in_override(), rp2040::hal::SignalOverride::Low);
  EXPECT_EQ(pin.irq_override(), rp2040::hal::SignalOverride::Invert);

  pin.deinit();
  EXPECT_EQ(pin.function(), rp2040::hal::GpioFunction::Null);
  EXPECT_FALSE(pin.is_output());
  EXPECT_EQ(pin.out_override(), rp2040::hal::SignalOverride::Normal);
}

TEST(Rp2040GpioTest, PadControlsAndRawStatusRead) {
  MockGpioHardware hw;
  rp2040::hal::GpioPin<14, SimOps> pin(hw.io, hw.pads, hw.sio);

  pin.init_input(rp2040::hal::Pull::BusKeep);
  EXPECT_EQ(pin.pull(), rp2040::hal::Pull::BusKeep);
  pin.set_pulls(rp2040::hal::Pull::Up);
  EXPECT_EQ(pin.pull(), rp2040::hal::Pull::Up);
  pin.set_pulls(rp2040::hal::Pull::Down);
  EXPECT_EQ(pin.pull(), rp2040::hal::Pull::Down);
  pin.set_pulls(rp2040::hal::Pull::None);
  EXPECT_EQ(pin.pull(), rp2040::hal::Pull::None);

  pin.set_drive_strength(rp2040::hal::DriveStrength::Ma12);
  EXPECT_EQ(pin.drive_strength(), rp2040::hal::DriveStrength::Ma12);

  pin.set_slew_rate(rp2040::hal::SlewRate::Fast);
  EXPECT_EQ(pin.slew_rate(), rp2040::hal::SlewRate::Fast);

  pin.set_hysteresis(false);
  EXPECT_FALSE(pin.hysteresis_enabled());
  pin.set_hysteresis(true);
  EXPECT_TRUE(pin.hysteresis_enabled());

  pin.set_output_disabled(true);
  EXPECT_TRUE(pin.output_disabled());
  pin.set_input_enabled(false);
  EXPECT_FALSE(pin.input_enabled());

  // read_pad() re-enables IE and reads IO_BANK0.STATUS.INFROMPAD
  mmio::simulate_hw_state(hw.io.io[14].status, SimIo::PinRegs::Status::Infrompad::shifted_mask |
                                                   SimIo::PinRegs::Status::Outtopad::shifted_mask);
  EXPECT_TRUE(pin.read_pad());
  EXPECT_TRUE(pin.input_enabled());

  const rp2040::hal::PinStatus st = pin.status();
  EXPECT_TRUE(st.in_from_pad);
  EXPECT_TRUE(st.out_to_pad);
  EXPECT_FALSE(st.irq_to_proc);
}

TEST(Rp2040GpioTest, OutputInitAndAtomicSioOperations) {
  MockGpioHardware hw;
  rp2040::hal::GpioPin<25, SimOps> pin(hw.io, hw.pads, hw.sio);

  pin.init_output(/*initial_high=*/false);
  EXPECT_EQ(pin.function(), rp2040::hal::GpioFunction::Sio);
  EXPECT_TRUE(pin.is_output());
  EXPECT_FALSE(pin.read_out());

  pin.set_high();
  EXPECT_TRUE(pin.read_out());
  EXPECT_EQ(hw.sio.gpio_out.read(), 1u << 25);

  pin.toggle();
  EXPECT_FALSE(pin.read_out());

  pin.set_dir_input();
  EXPECT_FALSE(pin.is_output());
  pin.set_dir_output();
  EXPECT_TRUE(pin.is_output());
}

TEST(Rp2040GpioPortTest, MaskedOperationsAndBankVoltage) {
  MockGpioHardware hw;
  rp2040::hal::GpioPort<SimOps> port(hw.io, hw.pads, hw.sio);

  port.set_bank_voltage(rp2040::hal::PadVoltage::V1_8);
  EXPECT_EQ(port.bank_voltage(), rp2040::hal::PadVoltage::V1_8);

  constexpr std::uint32_t kBusMask = (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5);
  port.init_mask(kBusMask);
  EXPECT_EQ(hw.io.io[2].ctrl.read(), static_cast<std::uint32_t>(rp2040::hal::GpioFunction::Sio));
  EXPECT_EQ(hw.io.io[5].ctrl.read(), static_cast<std::uint32_t>(rp2040::hal::GpioFunction::Sio));
  EXPECT_EQ(hw.io.io[6].ctrl.read(), static_cast<std::uint32_t>(rp2040::hal::GpioFunction::Null));

  port.set_dir_out_masked(kBusMask);
  EXPECT_EQ(hw.sio.gpio_oe.read(), kBusMask);

  port.set_mask((1u << 2) | (1u << 4));
  EXPECT_EQ(port.get_out_all(), (1u << 2) | (1u << 4));

  // Atomic masked update touches only bits 2..5 and leaves unrelated bits intact
  port.set_mask(1u << 10);
  port.put_masked(kBusMask, (1u << 3) | (1u << 5));
  EXPECT_EQ(port.get_out_all(), (1u << 3) | (1u << 5) | (1u << 10));

  port.xor_mask((1u << 2) | (1u << 3));
  EXPECT_EQ(port.get_out_all(), (1u << 2) | (1u << 5) | (1u << 10));

  port.set_dir_masked(kBusMask, (1u << 2) | (1u << 5));
  EXPECT_EQ(hw.sio.gpio_oe.read(), (1u << 2) | (1u << 5));
}

TEST(Rp2040GpioIrqTest, PerCoreDormantWakeAndDispatcher) {
  MockGpioHardware hw;
  // Simulate running on Core 1 via SIO.CPUID
  mmio::simulate_hw_state(hw.sio.cpuid, 1u);

  rp2040::hal::GpioPin<3, SimOps> pin3(hw.io, hw.pads, hw.sio);
  rp2040::hal::GpioPin<18, SimOps> pin18(hw.io, hw.pads, hw.sio);

  // Enable EdgeRise | EdgeFall on pin 3 (word 0, shift 12) for CurrentCore (Proc1)
  pin3.set_irq_enabled(rp2040::hal::IrqEvent::EdgeBoth, true);
  EXPECT_EQ(hw.io.proc1_irq_ctrl.inte[0].read(), 0xcu << 12u);
  EXPECT_EQ(hw.io.proc0_irq_ctrl.inte[0].read(), 0u);

  // Enable LevelHigh on pin 18 (word 2, shift 8) for DormantWake
  pin18.set_irq_enabled(rp2040::hal::IrqEvent::LevelHigh, true, rp2040::hal::IrqTarget::DormantWake);
  EXPECT_EQ(hw.io.dormant_wake_irq_ctrl.inte[2].read(), 0x2u << 8u);

  // Force EdgeRise on pin 3 for Proc0
  pin3.force_irq(rp2040::hal::IrqEvent::EdgeRise, true, rp2040::hal::IrqTarget::Proc0);
  EXPECT_EQ(hw.io.proc0_irq_ctrl.intf[0].read(), 0x8u << 12u);

  // Simulate pending interrupts on Proc1 for pin 3 (EdgeFall) and pin 18 (EdgeRise)
  mmio::simulate_hw_state(hw.io.proc1_irq_ctrl.ints[0], 0x4u << 12u);
  mmio::simulate_hw_state(hw.io.proc1_irq_ctrl.ints[2], 0x8u << 8u);

  EXPECT_EQ(pin3.irq_events_pending(), rp2040::hal::IrqEvent::EdgeFall);
  EXPECT_EQ(pin18.irq_events_pending(), rp2040::hal::IrqEvent::EdgeRise);

  rp2040::hal::GpioPort<SimOps> port(hw.io, hw.pads, hw.sio);
  std::vector<std::pair<unsigned, rp2040::hal::IrqEvent>> seen;
  port.dispatch_irqs([&](unsigned pin, rp2040::hal::IrqEvent ev) { seen.emplace_back(pin, ev); });

  ASSERT_EQ(seen.size(), 2u);
  EXPECT_EQ(seen[0].first, 3u);
  EXPECT_EQ(seen[0].second, rp2040::hal::IrqEvent::EdgeFall);
  EXPECT_EQ(seen[1].first, 18u);
  EXPECT_EQ(seen[1].second, rp2040::hal::IrqEvent::EdgeRise);

  // Verify INTR W1C acknowledgements were written for both pins
  EXPECT_EQ(hw.io.intr[0].read(), 0x4u << 12u);
  EXPECT_EQ(hw.io.intr[2].read(), 0x8u << 8u);
}

TEST(Rp2040BoardPicoTest, OnboardLedIntegratesWithGpioRegs) {
  MockGpioHardware hw;
  rp2040::board::pico::OnboardLed<SimOps> led(hw.io, hw.pads, hw.sio);

  led.init(/*initial_on=*/false);
  EXPECT_FALSE(led.is_on());
  EXPECT_TRUE(led.pin().is_output());

  led.on();
  EXPECT_TRUE(led.is_on());
  EXPECT_EQ(hw.sio.gpio_out.read(), 1u << rp2040::board::pico::kLedPin);

  led.toggle();
  EXPECT_FALSE(led.is_on());
}

TEST(Rp2040GpioTest, SettersReturnThePinSoSetupCanBeChained) {
  MockGpioHardware hw;
  rp2040::hal::GpioPin<14, SimOps> pin(hw.io, hw.pads, hw.sio);

  EXPECT_EQ(&pin.init_input(rp2040::hal::Pull::Up), &pin);

  pin.init_input(rp2040::hal::Pull::Down)
      .set_hysteresis(true)
      .set_drive_strength(rp2040::hal::DriveStrength::Ma12)
      .set_slew_rate(rp2040::hal::SlewRate::Fast)
      .set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, true);
  EXPECT_EQ(pin.pull(), rp2040::hal::Pull::Down);
  EXPECT_TRUE(pin.hysteresis_enabled());
  EXPECT_EQ(pin.drive_strength(), rp2040::hal::DriveStrength::Ma12);
  EXPECT_EQ(pin.slew_rate(), rp2040::hal::SlewRate::Fast);
  EXPECT_FALSE(pin.is_output());
}

TEST(Rp2040GpioTest, OutputOperationsChainToo) {
  MockGpioHardware hw;
  rp2040::hal::GpioPin<14, SimOps> pin(hw.io, hw.pads, hw.sio);

  pin.init_output(false).set_high().toggle().write(true);
  EXPECT_TRUE(pin.is_output());
  EXPECT_EQ(&pin.set_low(), &pin);
  EXPECT_EQ(&pin.deinit(), &pin);
  EXPECT_FALSE(pin.is_output());
}
