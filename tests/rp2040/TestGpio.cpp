#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Gpio.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimIo = rp2040::regs::IoBank0<SimOps>;
using SimPads = rp2040::regs::PadsBank0<SimOps>;
using SimSio = rp2040::regs::Sio<SimOps>;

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

TEST(Rp2040GpioTest, SetFunctionConfiguresPadAndFuncSel) {
  MockGpioHardware hw;
  mmio::simulate_hw_state(hw.pads.io[0], 0x00000080u);  // OD=1, IE=0

  rp2040::hal::GpioPin<0, SimOps> tx_pin(hw.io, hw.pads, hw.sio);
  tx_pin.set_function(rp2040::hal::GpioFunction::Uart);

  EXPECT_EQ(tx_pin.function(), rp2040::hal::GpioFunction::Uart);
  EXPECT_EQ(hw.io.io[0].ctrl.read(), static_cast<std::uint32_t>(rp2040::hal::GpioFunction::Uart));
  EXPECT_TRUE(hw.pads.io[0].read<SimPads::PadCtrl::Ie>());
  EXPECT_FALSE(hw.pads.io[0].read<SimPads::PadCtrl::Od>());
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

  pin.set_low();
  EXPECT_FALSE(pin.read_out());
}

TEST(Rp2040GpioTest, InputPullsDriveStrengthAndReadIn) {
  MockGpioHardware hw;
  rp2040::hal::GpioPin<14, SimOps> btn(hw.io, hw.pads, hw.sio);

  btn.init_input(rp2040::hal::Pull::Up);
  EXPECT_FALSE(btn.is_output());
  EXPECT_EQ(btn.function(), rp2040::hal::GpioFunction::Sio);
  EXPECT_TRUE(hw.pads.io[14].read<SimPads::PadCtrl::Pue>());
  EXPECT_FALSE(hw.pads.io[14].read<SimPads::PadCtrl::Pde>());

  btn.set_drive_strength(rp2040::hal::DriveStrength::Ma8);
  EXPECT_EQ(hw.pads.io[14].read<SimPads::PadCtrl::Drive>(), rp2040::hal::DriveStrength::Ma8);

  mmio::simulate_hw_state(hw.sio.gpio_in, 1u << 14);
  EXPECT_TRUE(btn.read_in());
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
