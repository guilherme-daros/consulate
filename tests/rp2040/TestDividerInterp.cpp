#include <gtest/gtest.h>

#include <cstdint>

#include "rp2040/hal/Divider.hpp"
#include "rp2040/hal/Interp.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using Sio = rp2040::regs::svd::Sio<SimOps>;
constexpr std::uint32_t kReady = 1u;

// Plays the divider: the results appear, and CSR.READY with them, on the first wait.
auto hardware(Sio& sio, std::uint32_t quotient, std::uint32_t remainder, unsigned& waits) {
  return [&sio, quotient, remainder, &waits] {
    ++waits;
    mmio::simulate_hw_state(sio.div_quotient, quotient);
    mmio::simulate_hw_state(sio.div_remainder, remainder);
    mmio::simulate_hw_state(sio.div_csr, kReady);
  };
}

}  // namespace

TEST(Rp2040DividerTest, UnsignedDivideLoadsTheOperandsAndWaitsForTheResult) {
  Sio sio{};
  auto divider = rp2040::hal::Divider<SimOps>{sio};
  unsigned waits = 0u;

  const auto result = divider.divide(1000u, 7u, hardware(sio, 142u, 6u, waits));

  EXPECT_EQ(waits, 1u);
  EXPECT_EQ(sio.div_udividend.read(), 1000u);
  EXPECT_EQ(sio.div_udivisor.read(), 7u);
  EXPECT_EQ(result.quotient, 142u);
  EXPECT_EQ(result.remainder, 6u);
}

TEST(Rp2040DividerTest, SignedDivideUsesTheSignedRegisters) {
  Sio sio{};
  auto divider = rp2040::hal::Divider<SimOps>{sio};
  unsigned waits = 0u;

  const auto result = divider.divide_signed(
      -1000, 7, hardware(sio, static_cast<std::uint32_t>(-142), static_cast<std::uint32_t>(-6), waits));

  EXPECT_EQ(sio.div_sdividend.read(), static_cast<std::uint32_t>(-1000));
  EXPECT_EQ(sio.div_sdivisor.read(), 7u);
  EXPECT_EQ(sio.div_udividend.read(), 0u);
  EXPECT_EQ(result.quotient, -142);
  EXPECT_EQ(result.remainder, -6);
}

TEST(Rp2040InterpTest, LaneConfigPacksTheControlWord) {
  constexpr auto lane = rp2040::hal::InterpLane{.shift = 4u,
                                                .mask_lsb = 2u,
                                                .mask_msb = 9u,
                                                .is_signed = true,
                                                .cross_input = true,
                                                .cross_result = true,
                                                .add_raw = true,
                                                .force_msb = 3u};
  using Ctrl = Sio::Interp0CtrlLane0;
  Sio sio{};
  sio.interp0_ctrl_lane0.write_raw(lane.ctrl());

  EXPECT_EQ(sio.interp0_ctrl_lane0.read<Ctrl::Shift>(), 4u);
  EXPECT_EQ(sio.interp0_ctrl_lane0.read<Ctrl::MaskLsb>(), 2u);
  EXPECT_EQ(sio.interp0_ctrl_lane0.read<Ctrl::MaskMsb>(), 9u);
  EXPECT_TRUE(sio.interp0_ctrl_lane0.read<Ctrl::Signed_>());
  EXPECT_TRUE(sio.interp0_ctrl_lane0.read<Ctrl::CrossInput>());
  EXPECT_TRUE(sio.interp0_ctrl_lane0.read<Ctrl::CrossResult>());
  EXPECT_TRUE(sio.interp0_ctrl_lane0.read<Ctrl::AddRaw>());
  EXPECT_EQ(sio.interp0_ctrl_lane0.read<Ctrl::ForceMsb>(), 3u);
  EXPECT_FALSE(sio.interp0_ctrl_lane0.read<Ctrl::Blend>());
}

TEST(Rp2040InterpTest, BlendAndClampSetTheirOwnBitOnLaneZero) {
  Sio sio{};
  auto interp0 = rp2040::hal::Interp<0u, SimOps>{sio};
  auto interp1 = rp2040::hal::Interp<1u, SimOps>{sio};
  interp0.reset();
  interp1.reset();

  interp0.enable_blend();
  interp1.enable_clamp();

  EXPECT_TRUE(sio.interp0_ctrl_lane0.read<Sio::Interp0CtrlLane0::Blend>());
  EXPECT_TRUE(sio.interp1_ctrl_lane0.read<Sio::Interp1CtrlLane0::Clamp>());
  EXPECT_EQ(sio.interp0_ctrl_lane0.read<Sio::Interp0CtrlLane0::MaskMsb>(), 31u);
  EXPECT_EQ(sio.interp1_ctrl_lane0.read<Sio::Interp1CtrlLane0::MaskMsb>(), 31u);
}

TEST(Rp2040InterpTest, EachInterpolatorUsesItsOwnRegisters) {
  Sio sio{};
  auto interp = rp2040::hal::Interp<1u, SimOps>{sio};

  interp.set_accum<0>(1u);
  interp.set_accum<1>(2u);
  interp.set_base<0>(3u);
  interp.set_base<1>(4u);
  interp.set_base<2>(5u);
  interp.add_accum<0>(6u);
  interp.add_accum<1>(7u);

  EXPECT_EQ(sio.interp1_accum0.read(), 1u);
  EXPECT_EQ(sio.interp1_accum1.read(), 2u);
  EXPECT_EQ(sio.interp1_base0.read(), 3u);
  EXPECT_EQ(sio.interp1_base1.read(), 4u);
  EXPECT_EQ(sio.interp1_base2.read(), 5u);
  EXPECT_EQ(sio.interp1_accum0_add.read(), 6u);
  EXPECT_EQ(sio.interp1_accum1_add.read(), 7u);
  EXPECT_EQ(sio.interp0_accum0.read(), 0u);
  EXPECT_EQ(sio.interp0_base2.read(), 0u);

  mmio::simulate_hw_state(sio.interp1_peek_lane1, 11u);
  mmio::simulate_hw_state(sio.interp1_pop_full, 12u);
  EXPECT_EQ(interp.peek<1>(), 11u);
  EXPECT_EQ(interp.pop_full(), 12u);
}

namespace {

// Every result register gets its own value, so reading the wrong one shows.
template <unsigned Index>
void expect_reads_its_own_results(Sio& sio, std::uint32_t first) {
  const auto interp = rp2040::hal::Interp<Index, SimOps>{sio};
  EXPECT_EQ(interp.template peek<0>(), first);
  EXPECT_EQ(interp.template peek<1>(), first + 1u);
  EXPECT_EQ(interp.peek_full(), first + 2u);
  EXPECT_EQ(interp.template pop<0>(), first + 3u);
  EXPECT_EQ(interp.template pop<1>(), first + 4u);
  EXPECT_EQ(interp.pop_full(), first + 5u);
}

}  // namespace

TEST(Rp2040InterpTest, PeekAndPopReadTheMatchingResultRegister) {
  Sio sio{};
  mmio::simulate_hw_state(sio.interp0_peek_lane0, 10u);
  mmio::simulate_hw_state(sio.interp0_peek_lane1, 11u);
  mmio::simulate_hw_state(sio.interp0_peek_full, 12u);
  mmio::simulate_hw_state(sio.interp0_pop_lane0, 13u);
  mmio::simulate_hw_state(sio.interp0_pop_lane1, 14u);
  mmio::simulate_hw_state(sio.interp0_pop_full, 15u);
  mmio::simulate_hw_state(sio.interp1_peek_lane0, 20u);
  mmio::simulate_hw_state(sio.interp1_peek_lane1, 21u);
  mmio::simulate_hw_state(sio.interp1_peek_full, 22u);
  mmio::simulate_hw_state(sio.interp1_pop_lane0, 23u);
  mmio::simulate_hw_state(sio.interp1_pop_lane1, 24u);
  mmio::simulate_hw_state(sio.interp1_pop_full, 25u);

  expect_reads_its_own_results<0u>(sio, 10u);
  expect_reads_its_own_results<1u>(sio, 20u);
}

TEST(Rp2040InterpTest, SaveAndRestoreRoundTripEveryField) {
  Sio sio{};
  auto interp = rp2040::hal::Interp<0u, SimOps>{sio};
  interp.configure<0>({.shift = 3u});
  interp.configure<1>({.shift = 8u});
  interp.set_accum<0>(100u);
  interp.set_accum<1>(101u);
  interp.set_base<0>(200u);
  interp.set_base<1>(201u);
  interp.set_base<2>(202u);
  const auto state = interp.save();

  interp.reset();
  EXPECT_EQ(sio.interp0_accum0.read(), 0u);
  interp.restore(state);

  EXPECT_EQ(sio.interp0_accum0.read(), 100u);
  EXPECT_EQ(sio.interp0_accum1.read(), 101u);
  EXPECT_EQ(sio.interp0_base0.read(), 200u);
  EXPECT_EQ(sio.interp0_base1.read(), 201u);
  EXPECT_EQ(sio.interp0_base2.read(), 202u);
  EXPECT_EQ(sio.interp0_ctrl_lane0.read<Sio::Interp0CtrlLane0::Shift>(), 3u);
  EXPECT_EQ(sio.interp0_ctrl_lane1.read<Sio::Interp0CtrlLane1::Shift>(), 8u);
}
