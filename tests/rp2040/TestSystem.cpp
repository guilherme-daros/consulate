#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <span>

#include "mmio/Ops.hpp"
#include "rp2040/hal/System.hpp"

namespace {

using SimOps = mmio::MemoryOps;
using System = rp2040::hal::System<SimOps>;

template <typename RegT>
void set_raw_reg(RegT& reg, std::uint32_t value) noexcept {
  *reinterpret_cast<volatile std::uint32_t*>(&reg) = value;
}

struct Sim {
  System::SysinfoRegs sysinfo{};
  System::ResetRegs reset{};
  System::RoscRegs rosc{};
  System system{sysinfo, reset, rosc};
};

TEST(Rp2040SystemTest, DecodesChipIdentity) {
  auto sim = Sim{};
  set_raw_reg(sim.sysinfo.chip_id, 0x20002927u);  // a B2 RP2040
  set_raw_reg(sim.sysinfo.platform, 0x2u);        // ASIC
  set_raw_reg(sim.sysinfo.gitref_rp2040, 0xe0c912e8u);

  const auto info = sim.system.chip_info();

  EXPECT_EQ(info.manufacturer, 0x927u);
  EXPECT_EQ(info.part, 2u);
  EXPECT_EQ(info.revision, 2u);
  EXPECT_FALSE(info.fpga);
  EXPECT_EQ(info.git_ref, 0xe0c912e8u);
}

TEST(Rp2040SystemTest, DecodesEachChipResetCause) {
  auto sim = Sim{};

  set_raw_reg(sim.reset.chip_reset, 1u << 8u);
  EXPECT_TRUE(sim.system.reset_cause().power_on);
  EXPECT_FALSE(sim.system.reset_cause().run_pin);

  set_raw_reg(sim.reset.chip_reset, 1u << 16u);
  EXPECT_TRUE(sim.system.reset_cause().run_pin);
  EXPECT_FALSE(sim.system.reset_cause().power_on);

  set_raw_reg(sim.reset.chip_reset, 1u << 20u);
  EXPECT_TRUE(sim.system.reset_cause().psm_restart);
  EXPECT_FALSE(sim.system.reset_cause().run_pin);
}

TEST(Rp2040SystemTest, RandomBitsComeFromTheRingOscillator) {
  auto sim = Sim{};

  set_raw_reg(sim.rosc.randombit, 0u);
  EXPECT_EQ(sim.system.random_u32(), 0u);

  // Each bit is the XOR of an odd number of samples, so a constant 1 gives ones.
  set_raw_reg(sim.rosc.randombit, 1u);
  EXPECT_EQ(sim.system.random_u32(), 0xffffffffu);
}

// An oscillator that runs: each reading differs from the last few.
struct RunningOps : mmio::MemoryOps {
  static inline auto state = std::uint32_t{1u};
  template <typename T>
  static T raw_read(const volatile T*) noexcept {
    state = state * 1664525u + 1013904223u;
    return static_cast<T>(state >> 31u);
  }
};

TEST(Rp2040SystemTest, RandomBytesFillAnySize) {
  using Running = rp2040::hal::System<RunningOps>;
  auto sysinfo = Running::SysinfoRegs{};
  auto reset = Running::ResetRegs{};
  auto rosc = Running::RoscRegs{};
  const auto system = Running{sysinfo, reset, rosc};
  auto out = std::array<std::uint8_t, 12>{};
  EXPECT_TRUE(system.random_bytes(std::span{out}.first(0u)));
  EXPECT_TRUE(system.random_bytes(std::span{out}.first(11u)));
  EXPECT_EQ(out[11], 0u);
  EXPECT_NE((std::array{out[0], out[1], out[2], out[3]}), (std::array{out[4], out[5], out[6], out[7]}));
  EXPECT_TRUE(out[8] != 0u || out[9] != 0u || out[10] != 0u);
}

TEST(Rp2040SystemTest, RandomBytesFailIfTheOscillatorIsStuck) {
  auto sim = Sim{};
  auto out = std::array<std::uint8_t, 4>{};
  for (const auto level : {0u, 1u}) {
    set_raw_reg(sim.rosc.randombit, level);
    EXPECT_FALSE(sim.system.random_bytes(out));
  }
}

TEST(Rp2040DoubleTapTest, SingleResetWaitsThenDisarms) {
  auto slot = rp2040::hal::DoubleTapSlot{.magic = 0x12345678u, .check = 0x9abcdef0u};  // power-on garbage
  auto waits = 0;

  const auto tapped = rp2040::hal::detect_double_tap(slot, [&] {
    ++waits;
    EXPECT_EQ(slot.magic, rp2040::hal::kDoubleTapMagic);
    EXPECT_EQ(slot.check, ~rp2040::hal::kDoubleTapMagic);
  });

  EXPECT_FALSE(tapped);
  EXPECT_EQ(waits, 1);
  EXPECT_EQ(slot.magic, 0u);
  EXPECT_EQ(slot.check, 0u);
}

TEST(Rp2040DoubleTapTest, ResetInsideTheWindowIsReportedOnce) {
  // What a RUN reset during the window leaves behind.
  auto slot = rp2040::hal::DoubleTapSlot{.magic = rp2040::hal::kDoubleTapMagic, .check = ~rp2040::hal::kDoubleTapMagic};
  auto waits = 0;

  EXPECT_TRUE(rp2040::hal::detect_double_tap(slot, [&] {
    ++waits;
  }));
  EXPECT_EQ(waits, 0);
  EXPECT_FALSE(rp2040::hal::detect_double_tap(slot, [&] {
    ++waits;
  }));
  EXPECT_EQ(waits, 1);
}

TEST(Rp2040DoubleTapTest, ArmedSlotIsTakenOnceAndDisarmedSlotNotAtAll) {
  auto slot = rp2040::hal::DoubleTapSlot{};

  rp2040::hal::arm_double_tap(slot);
  EXPECT_TRUE(rp2040::hal::take_double_tap(slot));
  EXPECT_FALSE(rp2040::hal::take_double_tap(slot));

  rp2040::hal::arm_double_tap(slot);
  rp2040::hal::disarm_double_tap(slot);
  EXPECT_FALSE(rp2040::hal::take_double_tap(slot));
}

}  // namespace
