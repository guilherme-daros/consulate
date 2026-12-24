#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Pwm.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimPwmRegs = rp2040::regs::svd::Pwm<SimOps>;
using SimIo = rp2040::regs::svd::IoBank0<SimOps>;
using SimPads = rp2040::regs::svd::PadsBank0<SimOps>;
using SimSio = rp2040::regs::svd::Sio<SimOps>;

}  // namespace

TEST(Rp2040PwmTest, SliceConfigureWrapDividerLevelsAndIrq) {
  SimPwmRegs regs{};
  rp2040::hal::PwmSlice<4, SimOps> slice(regs);

  slice.configure({
      .wrap = 1000u,
      .div_int = 12u,
      .div_frac = 8u,
      .phase_correct = true,
      .invert_a = false,
      .invert_b = true,
      .enable = true,
  });

  EXPECT_TRUE(slice.is_enabled());
  EXPECT_EQ(slice.wrap(), 1000u);
  EXPECT_EQ(regs.slice[4].div.read<SimPwmRegs::Slice::Div::Int_>(), 12u);
  EXPECT_EQ(regs.slice[4].div.read<SimPwmRegs::Slice::Div::Frac>(), 8u);
  EXPECT_TRUE(regs.slice[4].csr.read<SimPwmRegs::Slice::Csr::PhCorrect>());
  EXPECT_FALSE(regs.slice[4].csr.read<SimPwmRegs::Slice::Csr::AInv>());
  EXPECT_TRUE(regs.slice[4].csr.read<SimPwmRegs::Slice::Csr::BInv>());

  slice.set_level(rp2040::hal::PwmChannel::A, 250u);
  slice.set_level(rp2040::hal::PwmChannel::B, 750u);
  EXPECT_EQ(slice.level(rp2040::hal::PwmChannel::A), 250u);
  EXPECT_EQ(slice.level(rp2040::hal::PwmChannel::B), 750u);

  slice.set_irq_enabled(true);
  EXPECT_EQ(regs.inte.read(), 1u << 4);
  mmio::simulate_hw_state(regs.ints, 1u << 4);
  EXPECT_TRUE(slice.is_irq_pending());
  slice.clear_irq();
  EXPECT_EQ(regs.intr.read(), 1u << 4);

  slice.set_enabled(false);
  EXPECT_FALSE(slice.is_enabled());
}

TEST(Rp2040PwmTest, PwmOutputDeducesSliceAndChannelForGp25) {
  SimIo io{};
  SimPads pads{};
  SimSio sio{};
  SimPwmRegs pwm_regs{};

  rp2040::hal::PwmOutput<25, SimOps> led_pwm(io, pads, sio, pwm_regs);
  static_assert(decltype(led_pwm)::kSlice == 4u);
  static_assert(decltype(led_pwm)::kChannel == rp2040::hal::PwmChannel::B);

  led_pwm.init({.wrap = 65535u, .div_int = 4u});
  EXPECT_EQ(led_pwm.pin().function(), rp2040::hal::GpioFunction::Pwm);

  led_pwm.set_level(32768u);
  EXPECT_EQ(led_pwm.level(), 32768u);
  EXPECT_EQ(pwm_regs.slice[4].cc.read<SimPwmRegs::Slice::Cc::B>(), 32768u);
  EXPECT_EQ(pwm_regs.slice[4].cc.read<SimPwmRegs::Slice::Cc::A>(), 0u);
}

TEST(Rp2040PwmTest, SliceSettersChain) {
  SimPwmRegs regs{};
  rp2040::hal::PwmSlice<4, SimOps> slice(regs);

  EXPECT_EQ(&slice.set_wrap(500u), &slice);

  slice.set_wrap(1000u)
      .set_clkdiv(12u, 8u)
      .set_level(rp2040::hal::PwmChannel::A, 250u)
      .set_level(rp2040::hal::PwmChannel::B, 750u)
      .set_enabled(true);
  EXPECT_EQ(slice.wrap(), 1000u);
  EXPECT_EQ(regs.slice[4].div.read<SimPwmRegs::Slice::Div::Int_>(), 12u);
  EXPECT_EQ(slice.level(rp2040::hal::PwmChannel::A), 250u);
  EXPECT_EQ(slice.level(rp2040::hal::PwmChannel::B), 750u);
  EXPECT_TRUE(slice.is_enabled());
}
