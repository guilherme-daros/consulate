#include <gtest/gtest.h>

#include <csignal>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"

namespace {

enum class Mode : std::uint32_t {
  Zero = 0,
  One = 1,
  Two = 2,
  Three = 3,
};

struct RwReg : mmio::Register<RwReg, mmio::access::RW, mmio::SimulatedRp2040AtomicOps> {
  using En = mmio::FlagField<RwReg, 0>;
  using Irq = mmio::FlagField<RwReg, 1>;
  using OpMode = mmio::EnumField<RwReg, 2, 2, Mode>;
  using Count = mmio::Field<RwReg, 4, 4>;
  using Full = mmio::Field<RwReg, 0, 32>;
};

struct RoReg : mmio::Register<RoReg, mmio::access::RO, mmio::SimulatedRp2040AtomicOps> {
  using Ready = mmio::FlagField<RoReg, 0>;
};

struct WoReg : mmio::Register<WoReg, mmio::access::WO, mmio::SimulatedRp2040AtomicOps> {
  using Cmd = mmio::Field<WoReg, 0, 8>;
};

struct FifoReg : mmio::Register<FifoReg, mmio::access::Fifo, mmio::SimulatedRp2040AtomicOps> {
  using Data = mmio::Field<FifoReg, 0, 8>;
};

struct W1cReg : mmio::Register<W1cReg, mmio::access::W1C, mmio::SimulatedRp2040AtomicOps> {
  using Flag0 = mmio::FlagField<W1cReg, 0>;
  using Flag3 = mmio::FlagField<W1cReg, 3>;
};

// Probe concepts verifying requires-constrained capabilities
template <typename RegT>
concept CanRawRead = requires(const RegT& r) { r.read(); };

template <typename RegT>
concept CanRawWrite = requires(RegT& r) { r.write_raw(0u); };

template <typename RegT, typename FieldT>
concept CanAtomicClear = requires(RegT& r) { r.template clear<FieldT>(); };

template <typename RegT, typename FieldT>
concept CanClearFlags = requires(RegT& r) { r.template clear_flags<FieldT>(); };

}  // namespace

TEST(MmioAccessTest, CapabilityConceptsMatchPolicies) {
  static_assert(std::is_standard_layout_v<RwReg>);
  static_assert(sizeof(RwReg) == sizeof(std::uint32_t));
  static_assert(RwReg::Full::raw_mask == 0xffffffffu);

  static_assert(CanRawRead<RoReg>);
  static_assert(!CanRawWrite<RoReg>);
  static_assert(!CanAtomicClear<RoReg, RoReg::Ready>);
  static_assert(!CanClearFlags<RoReg, RoReg::Ready>);

  static_assert(!CanRawRead<WoReg>);
  static_assert(CanRawWrite<WoReg>);
  static_assert(!CanAtomicClear<WoReg, WoReg::Cmd>);

  static_assert(CanRawRead<FifoReg>);
  static_assert(CanRawWrite<FifoReg>);
  static_assert(!CanAtomicClear<FifoReg, FifoReg::Data>);

  static_assert(!CanRawRead<W1cReg>);
  static_assert(!CanRawWrite<W1cReg>);
  static_assert(!CanAtomicClear<W1cReg, W1cReg::Flag0>);
  static_assert(CanClearFlags<W1cReg, W1cReg::Flag0>);

  static_assert(CanRawRead<RwReg>);
  static_assert(CanRawWrite<RwReg>);
  static_assert(CanAtomicClear<RwReg, RwReg::En>);
  static_assert(!CanClearFlags<RwReg, RwReg::En>);

  SUCCEED();
}

TEST(MmioRegisterTest, WriteModifyAndAtomicAliases) {
  RwReg reg{};

  // Full overwrite from 0
  reg.write(RwReg::OpMode::value(Mode::Two), RwReg::Count::value(0xAu));
  EXPECT_EQ(reg.read(), 0x000000A8u);
  EXPECT_EQ(reg.read<RwReg::OpMode>(), Mode::Two);
  EXPECT_EQ(reg.read<RwReg::Count>(), 0xAu);
  EXPECT_FALSE(reg.read<RwReg::En>());

  // Atomic SET / TOGGLE / CLEAR
  reg.set<RwReg::En, RwReg::Irq>();
  EXPECT_TRUE(reg.read<RwReg::En>());
  EXPECT_TRUE(reg.read<RwReg::Irq>());

  reg.toggle<RwReg::Irq>();
  EXPECT_FALSE(reg.read<RwReg::Irq>());

  reg.clear<RwReg::Count>();
  EXPECT_EQ(reg.read<RwReg::Count>(), 0u);
  EXPECT_EQ(reg.read<RwReg::OpMode>(), Mode::Two);  // Untouched

  // Atomic masked modify preserves unrelated fields
  reg.modify(RwReg::OpMode::value(Mode::Three), RwReg::Count::value(5u));
  EXPECT_EQ(reg.read<RwReg::OpMode>(), Mode::Three);
  EXPECT_EQ(reg.read<RwReg::Count>(), 5u);
  EXPECT_TRUE(reg.read<RwReg::En>());
}

TEST(MmioRegisterTest, AcceptsTheWidestValueOfAField) {
  RwReg reg{};
  reg.write(RwReg::Count::value(0xFu));
  EXPECT_EQ(reg.read(), 0x000000F0u);
  reg.write(RwReg::Full::value(0xFFFFFFFFu));
  EXPECT_EQ(reg.read(), 0xFFFFFFFFu);
}

TEST(MmioRegisterDeathTest, TrapsOnAValueThatDoesNotFitItsField) {
  RwReg reg{};
  const auto trapped = testing::KilledBySignal(SIGILL);
  EXPECT_EXIT(reg.write(RwReg::Count::value(0x10u)), trapped, "");
  EXPECT_EXIT(reg.modify(RwReg::Count::value(0x10u)), trapped, "");
  EXPECT_EXIT(reg.modify(RwReg::En::enable(), RwReg::OpMode::value(static_cast<Mode>(4u))), trapped, "");
  EXPECT_EXIT((void)RwReg::Count::value(0x10u).shifted(), trapped, "");
}

TEST(MmioRegisterTest, ReadOnlyAndW1cBehavior) {
  RoReg ro{};
  mmio::simulate_hw_state(ro, 0x01u);
  EXPECT_TRUE(ro.read<RoReg::Ready>());

  W1cReg w1c{};
  w1c.clear_flags<W1cReg::Flag0, W1cReg::Flag3>();
  // Verify exact bitmask written by clear_flags without exposing read() on W1C
  const auto raw_written = *reinterpret_cast<const volatile std::uint32_t*>(&w1c);
  EXPECT_EQ(raw_written, 0x00000009u);
}
