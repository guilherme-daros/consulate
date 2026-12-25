#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "rp2040/boot/FaultReport.hpp"

namespace {

using namespace rp2040::boot;

constexpr auto kSample = FaultReport{.r0 = 0x10u,
                                     .r1 = 0x11u,
                                     .r2 = 0x12u,
                                     .r3 = 0x13u,
                                     .r12 = 0x1cu,
                                     .lr = 0x1000'0abdu,
                                     .pc = 0x1000'1234u,
                                     .xpsr = 0x2100'0000u,
                                     .sp = 0x2004'1d00u};

TEST(FaultReportTest, RecordedFaultIsReturnedOnceThenForgotten) {
  auto slot = FaultSlot{};
  EXPECT_FALSE(peek_fault(slot).has_value());

  record_fault(slot, kSample);
  const auto report = take_fault(slot);
  ASSERT_TRUE(report.has_value());
  EXPECT_EQ(report->pc, kSample.pc);
  EXPECT_EQ(report->lr, kSample.lr);
  EXPECT_EQ(report->sp, kSample.sp);
  EXPECT_EQ(report->xpsr, kSample.xpsr);
  EXPECT_EQ(report->r0, kSample.r0);
  EXPECT_EQ(report->r1, kSample.r1);
  EXPECT_EQ(report->r2, kSample.r2);
  EXPECT_EQ(report->r3, kSample.r3);
  EXPECT_EQ(report->r12, kSample.r12);
  EXPECT_FALSE(take_fault(slot).has_value());
}

TEST(FaultReportTest, PeekLeavesTheRecordInPlaceUntilCleared) {
  auto slot = FaultSlot{};
  record_fault(slot, kSample);
  EXPECT_TRUE(peek_fault(slot).has_value());
  EXPECT_TRUE(peek_fault(slot).has_value());
  clear_fault(slot);
  EXPECT_FALSE(peek_fault(slot).has_value());
}

TEST(FaultReportTest, GarbageIsNotMistakenForAFault) {
  auto slot = FaultSlot{};
  record_fault(slot, kSample);
  slot.words[6] ^= 1u;  // a corrupted word: the check no longer matches
  EXPECT_FALSE(peek_fault(slot).has_value());

  auto stale = FaultSlot{};
  stale.magic = 0xdeadbeefu;  // what power-on SRAM might hold
  EXPECT_FALSE(peek_fault(stale).has_value());
}

TEST(FaultReportTest, SerializesAsLittleEndianWordsInDocumentedOrder) {
  auto bytes = std::array<std::uint8_t, kFaultReportBytes>{};
  write_fault_bytes(kSample, bytes);
  ASSERT_EQ(bytes.size(), 36u);
  EXPECT_EQ(bytes[0], 0x10u);   // r0
  EXPECT_EQ(bytes[20], 0xbdu);  // lr, low byte
  EXPECT_EQ(bytes[21], 0x0au);
  EXPECT_EQ(bytes[24], 0x34u);  // pc, low byte
  EXPECT_EQ(bytes[27], 0x10u);  // pc, high byte
  EXPECT_EQ(bytes[35], 0x20u);  // sp, high byte
}

// What `frac 16` in the shell demo records: PWM slice 7's divider fraction, 4 bits.
TEST(FaultReportTest, DecodesAValueThatDidNotFitItsField) {
  const auto report = FaultReport{.r0 = rp2040::kBadValueTag,
                                  .r1 = 0x40050090u,
                                  .r2 = rp2040::pack_bad_value(mmio::BadValueOp::Write, 0u, 4u),
                                  .r3 = 16u};
  EXPECT_EQ(report.r2, 0x00040001u);  // scripts/internal/bootproto.py decodes the same layout
  const auto bad = bad_value(report);
  ASSERT_TRUE(bad.has_value());
  EXPECT_EQ(bad->address, 0x40050090u);
  EXPECT_STREQ(name(bad->op), "write");
  EXPECT_EQ(bad->low_bit, 0u);
  EXPECT_EQ(bad->high_bit, 3u);
  EXPECT_EQ(bad->value, 16u);
}

TEST(FaultReportTest, OtherFaultsAreNotBadValues) {
  EXPECT_FALSE(bad_value(kSample).has_value());
  EXPECT_FALSE(bad_value(FaultReport{.r0 = rp2040::kBadValueTag, .r2 = 0x00040004u}).has_value());  // no such operation
  EXPECT_FALSE(bad_value(FaultReport{.r0 = rp2040::kBadValueTag, .r2 = 0x00000001u}).has_value());  // no field
}

// What `pins twice` in the shell demo records.
TEST(FaultReportTest, NamesAGpioThatWasClaimedTwice) {
  const auto conflict = pin_claimed_twice(FaultReport{.r0 = rp2040::kPinClaimedTag, .r1 = 25u, .r2 = 0x10003278u});
  ASSERT_TRUE(conflict.has_value());
  EXPECT_EQ(conflict->pin, 25u);
  EXPECT_EQ(conflict->claimed_at, 0x10003278u);
  EXPECT_FALSE(pin_claimed_twice(FaultReport{.r0 = rp2040::kPinClaimedTag, .r1 = 30u}).has_value());
  EXPECT_FALSE(pin_claimed_twice(FaultReport{.r0 = rp2040::kBadValueTag, .r1 = 25u}).has_value());
  EXPECT_FALSE(bad_value(FaultReport{.r0 = rp2040::kPinClaimedTag, .r1 = 25u, .r2 = 0x00040001u}).has_value());
}

}  // namespace
