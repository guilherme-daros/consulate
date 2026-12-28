#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Pwm.hpp"

namespace {

using SimOps = mmio::MemoryOps;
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

namespace {

struct InputBench {
  SimIo io{};
  SimPads pads{};
  SimSio sio{};
  SimPwmRegs pwm{};
  rp2040::hal::PwmInput<21, SimOps> input{io, pads, sio, pwm};

  auto& slice() noexcept { return pwm.slice[2]; }
  void count(std::uint32_t value) noexcept { slice().ctr.write_raw(value); }
};

using Csr = SimPwmRegs::Slice::Csr;
using Div = SimPwmRegs::Slice::Div;

}  // namespace

TEST(Rp2040PwmInputTest, InitMakesTheSliceAnInputButDoesNotStartIt) {
  auto bench = InputBench{};
  static_assert(decltype(bench.input)::kSlice == 2u);

  bench.input.init(rp2040::hal::Pull::Up);

  EXPECT_EQ(bench.input.pin().function(), rp2040::hal::GpioFunction::Pwm);
  EXPECT_EQ(bench.input.pin().pull(), rp2040::hal::Pull::Up);
  EXPECT_NE(bench.slice().csr.read<Csr::Divmode>(), rp2040::hal::PwmDivMode::FreeRunning);  // that would be an output
  EXPECT_FALSE(bench.input.slice().is_enabled());
}

TEST(Rp2040PwmInputTest, StartCountsFromZeroInTheRightMode) {
  auto bench = InputBench{};
  bench.input.init();
  bench.count(1234u);

  bench.input.start_rising_edges();
  EXPECT_EQ(bench.slice().ctr.read(), 0u);
  EXPECT_EQ(bench.slice().csr.read<Csr::Divmode>(), rp2040::hal::PwmDivMode::RisingEdge);
  EXPECT_EQ(bench.slice().div.read<Div::Int_>(), 1u);
  EXPECT_EQ(bench.slice().top.read(), 0xffffu);
  EXPECT_TRUE(bench.input.slice().is_enabled());
  EXPECT_EQ(bench.pwm.intr.read(), 1u << 2);  // an old wrap is cleared

  bench.input.start_falling_edges();
  EXPECT_EQ(bench.slice().csr.read<Csr::Divmode>(), rp2040::hal::PwmDivMode::FallingEdge);
  EXPECT_EQ(bench.slice().div.read<Div::Int_>(), 1u);

  bench.input.start_high_time(100u);
  EXPECT_EQ(bench.slice().csr.read<Csr::Divmode>(), rp2040::hal::PwmDivMode::GatedHigh);
  EXPECT_EQ(bench.slice().div.read<Div::Int_>(), 100u);
}

TEST(Rp2040PwmInputTest, StopGivesTheCountUnlessItOverflowed) {
  auto bench = InputBench{};
  bench.input.init();
  bench.input.start_rising_edges();
  bench.count(1000u);
  mmio::simulate_hw_state(bench.pwm.intr, 1u << 3);  // another slice's

  EXPECT_EQ(bench.input.stop(), 1000u);
  EXPECT_FALSE(bench.input.slice().is_enabled());

  mmio::simulate_hw_state(bench.pwm.intr, 1u << 2);
  EXPECT_EQ(bench.input.stop(), std::nullopt);
}

TEST(Rp2040PwmInputTest, FrequencyAndDutyFromCounts) {
  using namespace rp2040::hal;
  static_assert(pwm_frequency_hz(1000u, 20'000u) == 50'000u);
  static_assert(pwm_frequency_hz(1u, 0u) == 0u);
  static_assert(pwm_duty_permille(12'500u, 100u, 10'000u, 125'000'000u) == 1000u);
  static_assert(pwm_duty_permille(3'125u, 100u, 10'000u, 125'000'000u) == 250u);
  static_assert(pwm_duty_permille(0xffffu, 255u, 133'691u, 125'000'000u) == 1000u);  // needs 64 bits
  static_assert(pwm_duty_permille(1u, 1u, 0u, 125'000'000u) == 0u);
  static_assert(pwm_max_window_us(1u, 125'000'000u) == 524u);
  static_assert(pwm_max_window_us(255u, 125'000'000u) == 133'691u);
  static_assert(pwm_max_window_us(1u, 0u) == 0u);
  static_assert(pwm_max_window_us(0u, 125'000'000u) == 134'215u);  // 0 divides by 256
  static_assert(pwm_duty_permille(1000u, 0u, 2'048u, 125'000'000u) == 1000u);
  SUCCEED();
}

namespace {

// Remembers which registers were written, in order.
struct RecordingOps : mmio::MemoryOps {
  static inline auto writes = std::vector<const volatile void*>{};

  template <typename T>
  static void raw_write(volatile T* addr, T val) noexcept {
    writes.push_back(addr);
    mmio::MemoryOps::raw_write(addr, val);
  }
};

}  // namespace

TEST(Rp2040PwmInputTest, ThePinIsGivenToTheSliceOnlyOnceThatIsAnInput) {
  auto io = rp2040::regs::svd::IoBank0<RecordingOps>{};
  auto pads = rp2040::regs::svd::PadsBank0<RecordingOps>{};
  auto sio = rp2040::regs::svd::Sio<RecordingOps>{};
  auto pwm = rp2040::regs::svd::Pwm<RecordingOps>{};
  auto input = rp2040::hal::PwmInput<21, RecordingOps>{io, pads, sio, pwm};
  RecordingOps::writes.clear();

  input.init();

  const auto& writes = RecordingOps::writes;
  const auto mode = std::ranges::find(writes, static_cast<const volatile void*>(&pwm.slice[2].csr));
  const auto function = std::ranges::find(writes, static_cast<const volatile void*>(&io.io[21].ctrl));
  ASSERT_NE(mode, writes.end());
  ASSERT_NE(function, writes.end());
  EXPECT_LT(mode, function);
}
