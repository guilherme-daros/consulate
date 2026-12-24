#include <gtest/gtest.h>

#include <cstdint>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/regs/types/Resets.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;
using SimResetsRegs = rp2040::regs::svd::Resets<SimOps>;

}  // namespace

TEST(Rp2040ResetsTest, MultiBlockResetAndUnresetBlocking) {
  SimResetsRegs regs{};
  rp2040::hal::Resets<SimOps> resets(regs);

  constexpr std::uint32_t kMask =
      rp2040::regs::kResetMask<rp2040::hal::ResetBlock::Uart0, rp2040::hal::ResetBlock::Adc>;
  static_assert(kMask == ((1u << 22u) | (1u << 0u)));

  resets.reset_block<rp2040::hal::ResetBlock::Uart0, rp2040::hal::ResetBlock::Adc>();
  EXPECT_EQ(regs.reset.read(), kMask);
  EXPECT_FALSE((resets.is_reset_done<rp2040::hal::ResetBlock::Uart0, rp2040::hal::ResetBlock::Adc>()));

  unsigned polls = 0;
  resets.unreset_block_blocking<rp2040::hal::ResetBlock::Uart0, rp2040::hal::ResetBlock::Adc>([&] {
    ++polls;
    if (polls == 2u) {
      mmio::simulate_hw_state(regs.reset_done, kMask);
    }
  });

  EXPECT_EQ(polls, 2u);
  EXPECT_EQ(regs.reset.read(), 0u);
  EXPECT_TRUE((resets.is_reset_done<rp2040::hal::ResetBlock::Uart0, rp2040::hal::ResetBlock::Adc>()));
}

TEST(Rp2040ResetsTest, ResetUnresetSingleBlockAndWatchdogSelect) {
  SimResetsRegs regs{};
  rp2040::hal::Resets<SimOps> resets(regs);

  bool saw_reset_asserted = false;
  resets.reset_unreset_block_blocking(rp2040::hal::ResetBlock::Pwm, [&] {
    // By the time unreset polls RESET_DONE, RESET bit has been cleared.
    saw_reset_asserted = (regs.reset.read() == 0u);
    mmio::simulate_hw_state(regs.reset_done, rp2040::regs::reset_bit(rp2040::hal::ResetBlock::Pwm));
  });

  EXPECT_TRUE(saw_reset_asserted);
  EXPECT_TRUE(resets.is_reset_done(rp2040::hal::ResetBlock::Pwm));

  resets.set_watchdog_select_mask(0x01ffffffu);
  EXPECT_EQ(resets.watchdog_select_mask(), 0x01ffffffu);
}
