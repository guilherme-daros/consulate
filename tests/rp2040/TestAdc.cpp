#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Adc.hpp"

namespace {

using SimOps = mmio::MemoryOps;
using SimAdcRegs = rp2040::regs::svd::Adc<SimOps>;
using SimIo = rp2040::regs::svd::IoBank0<SimOps>;
using SimPads = rp2040::regs::svd::PadsBank0<SimOps>;
using SimSio = rp2040::regs::svd::Sio<SimOps>;

}  // namespace

TEST(Rp2040AdcTest, EnableTempSensorInputSelectionAndConversion) {
  SimAdcRegs regs{};
  rp2040::hal::Adc<SimOps> adc(regs);

  unsigned enable_polls = 0;
  adc.enable([&] {
    ++enable_polls;
    mmio::simulate_hw_state(regs.cs, regs.cs.read() | SimAdcRegs::Cs::Ready::shifted_mask);
  });
  EXPECT_EQ(enable_polls, 1u);
  EXPECT_TRUE(regs.cs.read<SimAdcRegs::Cs::En>());

  adc.set_temp_sensor_enabled(true);
  EXPECT_TRUE(regs.cs.read<SimAdcRegs::Cs::TsEn>());

  mmio::simulate_hw_state(regs.result, 876u);
  const std::uint16_t raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
  EXPECT_EQ(adc.selected_input(), rp2040::hal::AdcInput::TempSensor);
  EXPECT_EQ(raw, 876u);
  EXPECT_TRUE(regs.cs.read<SimAdcRegs::Cs::StartOnce>());
}

TEST(Rp2040AdcTest, InitAnalogPinDisablesDigitalInputAndPulls) {
  SimIo io{};
  SimPads pads{};
  SimSio sio{};
  mmio::simulate_hw_state(pads.io[26], 0x00000056u);  // IE=1, PDE=1

  rp2040::hal::GpioPin<26, SimOps> pin26(io, pads, sio);
  rp2040::hal::Adc<SimOps>::init_analog_pin(pin26);

  EXPECT_EQ(pin26.function(), rp2040::hal::GpioFunction::Null);
  EXPECT_EQ(pin26.pull(), rp2040::hal::Pull::None);
  EXPECT_FALSE(pin26.input_enabled());
}

TEST(Rp2040AdcTest, MillivoltAndTemperatureConversionsMatchDatasheet) {
  using HwAdc = rp2040::hal::Adc<rp2040::HwAtomicOps>;
  // Half-scale (2048/4096) at 3300 mV -> 1650 mV
  static_assert(HwAdc::raw_to_millivolts(2048u, 3300u) == 1650u);
  // 0.706 V -> raw ~= 876.3 -> ~27.0 C (270 tenths of °C)
  constexpr std::int32_t t_27c = HwAdc::raw_to_temp_c_x10(876u, 3300u);
  static_assert(t_27c >= 269 && t_27c <= 272);

  EXPECT_EQ(HwAdc::raw_to_millivolts(0u), 0u);
  EXPECT_EQ(HwAdc::raw_to_millivolts(2048u), 1650u);
  EXPECT_NEAR(t_27c, 270, 2);
}

TEST(Rp2040AdcTest, EnableAndTempSensorChain) {
  SimAdcRegs regs{};
  rp2040::hal::Adc<SimOps> adc(regs);

  auto& returned =
      adc.enable([&] { mmio::simulate_hw_state(regs.cs, regs.cs.read() | SimAdcRegs::Cs::Ready::shifted_mask); });
  EXPECT_EQ(&returned, &adc);

  returned.set_temp_sensor_enabled(true).select_input(rp2040::hal::AdcInput::TempSensor);
  EXPECT_TRUE(regs.cs.read<SimAdcRegs::Cs::En>());
  EXPECT_TRUE(regs.cs.read<SimAdcRegs::Cs::TsEn>());
  EXPECT_EQ(adc.selected_input(), rp2040::hal::AdcInput::TempSensor);
}
