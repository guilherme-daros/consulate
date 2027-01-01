#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "rp2040/boot/AppSlot.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Flash.hpp"

namespace {

using namespace rp2040::boot;
using namespace rp2040::hal;

constexpr std::uint32_t kFlashBytes = 256u * 1024u;
// Two small slots above the first-slot offset, in a 256 KB test flash.
constexpr auto kSlots = std::array{Slot{0x10000u, 0x10000u}, Slot{0x20000u, 0x10000u}};

TableRecord fresh() { return make_default_record(kSlots); }

TableRecord with_states(SlotState a, SlotState b, std::uint8_t active = 0u, std::uint8_t fallback = kNoSlot) {
  auto rec = fresh();
  rec.slots[0].state = a;
  rec.slots[1].state = b;
  rec.active = active;
  rec.fallback = fallback;
  return rec;
}

// ---- encoding -----------------------------------------------------------------------------------------------------

TEST(SlotTableRecord, RoundTripsEveryField) {
  auto rec = fresh();
  rec.seq = 0x01020304u;
  rec.active = 1u;
  rec.fallback = 0u;
  rec.slots[0] = SlotEntry{0x10000u, 0x10000u, 1234u, 0xDEADBEEFu, 0x10010000u, 77u, SlotState::Confirmed, 0u, 9u};
  rec.slots[1] = SlotEntry{0x20000u, 0x10000u, 99u, 0x12345678u, 0x10020000u, 5u, SlotState::Trial, 2u, 10u};
  rec.min_version = 9u;
  const auto bytes = encode_record(rec);
  const auto back = decode_record(bytes, kFlashBytes);
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ(*back, rec);
}

TEST(SlotTableRecord, EverySingleBitFlipIsRejected) {
  const auto bytes = encode_record(fresh());
  for (auto i = std::size_t{0u}; i < bytes.size(); ++i) {
    for (auto bit = 0; bit < 8; ++bit) {
      auto copy = bytes;
      copy[i] = static_cast<std::uint8_t>(copy[i] ^ (1u << bit));
      EXPECT_FALSE(decode_record(copy, kFlashBytes).has_value()) << "byte " << i << " bit " << bit;
    }
  }
}

TEST(SlotTableRecord, BlankAndTruncatedCellsAreRejected) {
  auto blank = std::array<std::uint8_t, kRecordSize>{};
  blank.fill(0xFFu);
  EXPECT_FALSE(decode_record(blank, kFlashBytes).has_value());
  const auto bytes = encode_record(fresh());
  EXPECT_FALSE(decode_record({bytes.data(), bytes.size() - 1u}, kFlashBytes).has_value());
  EXPECT_FALSE(decode_record({}, kFlashBytes).has_value());
}

// Records that carry a valid CRC but describe something unsafe must still be rejected.
TableRecord mutate_and_recrc(const TableRecord& rec, auto&& mutate) {
  auto copy = rec;
  mutate(copy);
  return copy;
}

TEST(SlotTableRecord, UnsafeButWellFormedRecordsAreRejected) {
  const auto bad = [](auto&& mutate) {
    const auto rec = mutate_and_recrc(fresh(), mutate);
    return !decode_record(encode_record(rec), kFlashBytes).has_value();
  };
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slot_count = 0u;
  }));
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slot_count = 4u;
  }));
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.active = 2u;
  }));
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.fallback = 2u;
  }));
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.fallback = r.active;
  }));
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[0].offset = 0x0C000u;
  }));  // inside the table
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[0].offset = 0x10001u;
  }));  // unaligned
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[0].size = 0u;
  }));
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[0].size = 0x10001u;
  }));  // unaligned
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[1].offset = 0x38000u;
  }));  // runs past the end of flash
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[1].offset = 0x18000u;
  }));  // overlaps slot 0
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[0].image_size = 0x10001u;
  }));  // image larger than the slot
  EXPECT_TRUE(bad([](TableRecord& r) {
    r.slots[0].state = static_cast<SlotState>(9);
  }));
  EXPECT_FALSE(bad([](TableRecord&) {}));
}

TEST(SlotTableRecord, GarbageNeverDecodesToAnInvalidSelection) {
  auto rng = std::mt19937{1234u};
  auto bytes = std::array<std::uint8_t, kRecordSize>{};
  for (auto round = 0; round < 200000; ++round) {
    for (auto& b : bytes) {
      b = static_cast<std::uint8_t>(rng());
    }
    // Make the magic/version right so the fuzz gets past the cheap checks; the CRC alone must still stop it.
    write_u32_le(&bytes[0], kRecordMagic);
    bytes[8] = kRecordVersion;
    if (const auto rec = decode_record(bytes, kFlashBytes); rec.has_value()) {
      ADD_FAILURE() << "random record accepted in round " << round;
      return;
    }
  }
}

constexpr auto all_bootable_fn = [](std::size_t) {
  return true;
};

// ---- state machine ------------------------------------------------------------------------------------------------

TEST(SlotTableMachine, AnyAddressInsideASlotIdentifiesItButSRAMAndTheTableDoNot) {
  // The app finds its slot from the address of its own code, not from SCB.VTOR: the startup code moves the vector table
  // to SRAM, so VTOR never points into a slot while the app runs.
  const auto rec = fresh();
  const auto base = static_cast<std::uint32_t>(kFlashXipBase);
  const auto& a = rec.slots[0];
  const auto& b = rec.slots[1];

  EXPECT_EQ(slot_containing(rec, base + a.offset), 0u);
  EXPECT_EQ(slot_containing(rec, base + a.offset + a.size / 2u), 0u);
  EXPECT_EQ(slot_containing(rec, base + a.offset + a.size - 1u), 0u);
  EXPECT_EQ(slot_containing(rec, base + b.offset + 0x1234u), 1u);

  EXPECT_FALSE(slot_containing(rec, base + a.offset + a.size).has_value() &&
               *slot_containing(rec, base + a.offset + a.size) == 0u)
      << "one past the end of A is not A";
  EXPECT_FALSE(slot_containing(rec, 0x2000'0000u).has_value()) << "a RAM vector table is inside no slot";
  EXPECT_FALSE(slot_containing(rec, base).has_value()) << "the bootloader area is inside no slot";
}

TEST(SlotTableMachine, ProtectsTheRunningImageAndTheRollbackTarget) {
  EXPECT_FALSE(is_protected(fresh(), 0u));  // nothing runnable yet
  EXPECT_TRUE(is_protected(with_states(SlotState::Confirmed, SlotState::Empty), 0u));
  EXPECT_FALSE(is_protected(with_states(SlotState::Confirmed, SlotState::Empty), 1u));
  EXPECT_TRUE(
      is_protected(with_states(SlotState::Confirmed, SlotState::Trial, 1u, 0u), 0u));  // fallback during a trial
  EXPECT_TRUE(is_protected(with_states(SlotState::Confirmed, SlotState::Trial, 1u, 0u), 1u));
  EXPECT_FALSE(is_protected(with_states(SlotState::Confirmed, SlotState::Confirmed, 1u, 0u), 0u));  // confirmed: free
}

TEST(SlotTableMachine, TheFallbackStaysProtectedWhileTheActiveSlotIsNotConfirmed) {
  // A force-erased running slot: plan_boot would boot the fallback, so it is the only bootable image.
  auto rec = with_states(SlotState::Confirmed, SlotState::Trial, 1u, 0u);
  ASSERT_EQ(begin_rewrite(rec, 1u, true), TableError::None);
  EXPECT_EQ(rec.slots[1].state, SlotState::Empty);
  EXPECT_EQ(rec.fallback, 0u);
  EXPECT_TRUE(is_protected(rec, 0u));
  EXPECT_EQ(begin_rewrite(rec, 0u, false), TableError::Busy);
  EXPECT_EQ(plan_boot(rec, all_bootable_fn).slot, 0u);
}

TEST(SlotTableMachine, RewriteEmptiesTheSlotAndDropsItAsFallback) {
  auto rec = with_states(SlotState::Confirmed, SlotState::Confirmed, 1u, 0u);
  rec.slots[0].image_size = 100u;
  ASSERT_EQ(begin_rewrite(rec, 0u, false), TableError::None);
  EXPECT_EQ(rec.slots[0].state, SlotState::Empty);
  EXPECT_EQ(rec.slots[0].image_size, 0u);
  EXPECT_EQ(rec.fallback, kNoSlot);
  EXPECT_EQ(rec.slots[1].state, SlotState::Confirmed);

  auto busy = with_states(SlotState::Confirmed, SlotState::Empty);
  const auto before = busy;
  EXPECT_EQ(begin_rewrite(busy, 0u, false), TableError::Busy);
  EXPECT_EQ(busy, before);  // an error changes nothing
  EXPECT_EQ(begin_rewrite(busy, 0u, true), TableError::None);
  EXPECT_EQ(busy.slots[0].state, SlotState::Empty);
  EXPECT_EQ(begin_rewrite(busy, 2u, true), TableError::BadSlot);
}

TEST(SlotTableMachine, VerifyMarksOnlySlotsThatAreNotRunning) {
  auto rec = fresh();
  ASSERT_EQ(mark_written(rec, 1u, 4096u, 0xABCDu), TableError::None);
  EXPECT_EQ(rec.slots[1].state, SlotState::Written);
  EXPECT_EQ(rec.slots[1].image_size, 4096u);
  EXPECT_EQ(rec.slots[1].image_crc, 0xABCDu);
  EXPECT_EQ(mark_written(rec, 1u, 0u, 0u), TableError::BadState);
  EXPECT_EQ(mark_written(rec, 1u, 0x10001u, 0u), TableError::BadState);  // larger than the slot

  auto running = with_states(SlotState::Confirmed, SlotState::Empty);
  const auto before = running;
  EXPECT_EQ(mark_written(running, 0u, 10u, 1u), TableError::None);
  EXPECT_EQ(running, before);
}

TEST(SlotTableMachine, ActivateNeedsAnImageAndTracksTheFallback) {
  auto rec = fresh();
  EXPECT_EQ(activate(rec, 0u, false), TableError::BadState);  // Empty
  ASSERT_EQ(mark_written(rec, 0u, 100u, 1u), TableError::None);
  ASSERT_EQ(activate(rec, 0u, false), TableError::None);  // development flash: Confirmed at once
  EXPECT_EQ(rec.slots[0].state, SlotState::Confirmed);
  EXPECT_EQ(rec.fallback, kNoSlot);

  ASSERT_EQ(mark_written(rec, 1u, 200u, 2u), TableError::None);
  ASSERT_EQ(activate(rec, 1u, true), TableError::None);
  EXPECT_EQ(rec.active, 1u);
  EXPECT_EQ(rec.fallback, 0u);
  EXPECT_EQ(rec.slots[1].state, SlotState::Trial);
  EXPECT_EQ(rec.slots[1].boots_left, kDefaultTrialBoots);
  EXPECT_EQ(rec.slots[0].state, SlotState::Confirmed);

  EXPECT_EQ(activate(rec, 2u, false), TableError::BadSlot);
  auto zero = rec;
  EXPECT_EQ(activate(zero, 0u, true, 0u), TableError::BadState);  // a trial of zero boots would roll back at once
}

TEST(SlotTableMachine, ATrialOfTheOnlyGoodImageIsRefused) {
  auto rec = with_states(SlotState::Confirmed, SlotState::Empty);
  const auto before = rec;
  EXPECT_EQ(activate(rec, 0u, true), TableError::BadState);
  EXPECT_EQ(rec, before);
  EXPECT_EQ(activate(rec, 0u, false), TableError::None);  // re-activating it as Confirmed is harmless
}

TEST(SlotTableMachine, ActivatingWhileATrialIsRunningKeepsTheEarlierFallback) {
  auto rec = with_states(SlotState::Confirmed, SlotState::Trial, 1u, 0u);
  rec.slots[1].boots_left = 2u;
  // A third slot is not available; re-activate slot 0 (Confirmed): the unconfirmed trial slot is not a fallback.
  ASSERT_EQ(activate(rec, 0u, false), TableError::None);
  EXPECT_EQ(rec.active, 0u);
  EXPECT_EQ(rec.fallback, kNoSlot);
  EXPECT_EQ(rec.slots[1].state, SlotState::Written);
}

TEST(SlotTableMachine, OnlyAConfirmedVersionRaisesTheMinimum) {
  auto rec = fresh();
  EXPECT_TRUE(is_new_enough(rec, 0u));
  ASSERT_EQ(mark_written(rec, 0u, 100u, 1u, 0u, 0u, 5u), TableError::None);
  EXPECT_EQ(rec.min_version, 0u);
  ASSERT_EQ(activate(rec, 0u, false), TableError::None);
  EXPECT_EQ(rec.min_version, 5u);
  EXPECT_FALSE(is_new_enough(rec, 4u));
  EXPECT_TRUE(is_new_enough(rec, 5u));

  ASSERT_EQ(mark_written(rec, 1u, 100u, 1u, 0u, 0u, 7u), TableError::None);
  ASSERT_EQ(activate(rec, 1u, true), TableError::None);
  EXPECT_EQ(rec.min_version, 5u);  // a trial that fails must leave the way to a repaired version 6 open
  ASSERT_EQ(confirm(rec), TableError::None);
  EXPECT_EQ(rec.min_version, 7u);
  ASSERT_EQ(rollback(rec), TableError::None);  // the way back is not checked
  EXPECT_EQ(rec.active, 0u);
  EXPECT_EQ(rec.min_version, 7u);
  ASSERT_EQ(begin_rewrite(rec, 1u, true), TableError::None);
  EXPECT_EQ(rec.slots[1].app_version, 0u);
  EXPECT_EQ(rec.min_version, 7u);  // erasing the image does not forget it
}

TEST(SlotTableMachine, ConfirmOnlyWorksOnATrial) {
  auto rec = with_states(SlotState::Trial, SlotState::Empty);
  rec.slots[0].boots_left = 2u;
  ASSERT_EQ(confirm(rec), TableError::None);
  EXPECT_EQ(rec.slots[0].state, SlotState::Confirmed);
  EXPECT_EQ(rec.slots[0].boots_left, 0u);
  EXPECT_EQ(confirm(rec), TableError::None);  // already confirmed: nothing to do
  auto empty = fresh();
  EXPECT_EQ(confirm(empty), TableError::BadState);
}

TEST(SlotTableMachine, RollbackSwapsBackAndForth) {
  auto rec = with_states(SlotState::Confirmed, SlotState::Confirmed, 1u, 0u);
  ASSERT_EQ(rollback(rec), TableError::None);
  EXPECT_EQ(rec.active, 0u);
  EXPECT_EQ(rec.fallback, 1u);  // the slot we left is Confirmed, so it is the way forward again
  ASSERT_EQ(rollback(rec), TableError::None);
  EXPECT_EQ(rec.active, 1u);
  EXPECT_EQ(rec.fallback, 0u);

  auto trial = with_states(SlotState::Confirmed, SlotState::Trial, 1u, 0u);
  ASSERT_EQ(rollback(trial), TableError::None);
  EXPECT_EQ(trial.slots[1].state, SlotState::Bad);
  EXPECT_EQ(trial.fallback, kNoSlot);

  auto none = with_states(SlotState::Confirmed, SlotState::Empty);
  EXPECT_EQ(rollback(none), TableError::NoFallback);
  auto unconfirmed = with_states(SlotState::Written, SlotState::Trial, 1u, 0u);
  EXPECT_EQ(rollback(unconfirmed), TableError::NoFallback);  // the fallback must be Confirmed
}

// ---- boot plan ----------------------------------------------------------------------------------------------------

constexpr auto all_bootable = [](std::size_t) {
  return true;
};

TEST(SlotTableBoot, ConfirmedActiveBootsWithoutChange) {
  const auto plan = plan_boot(with_states(SlotState::Confirmed, SlotState::Empty), all_bootable);
  EXPECT_EQ(plan.slot, 0u);
  EXPECT_FALSE(plan.changed);
}

TEST(SlotTableBoot, NothingRunnableStaysInTheBootloader) {
  EXPECT_EQ(plan_boot(fresh(), all_bootable).slot, kNoSlot);
  EXPECT_EQ(plan_boot(with_states(SlotState::Written, SlotState::Empty), all_bootable).slot, kNoSlot);
  EXPECT_FALSE(plan_boot(fresh(), all_bootable).changed);
}

TEST(SlotTableBoot, TrialSpendsABootAndThenRollsBack) {
  auto rec = with_states(SlotState::Confirmed, SlotState::Trial, 1u, 0u);
  rec.slots[1].boots_left = 3u;
  for (auto expected_left : {2, 1, 0}) {
    const auto plan = plan_boot(rec, all_bootable);
    ASSERT_EQ(plan.slot, 1u);
    ASSERT_TRUE(plan.changed);
    EXPECT_EQ(plan.next.slots[1].boots_left, expected_left);
    rec = plan.next;
  }
  const auto plan = plan_boot(rec, all_bootable);  // the fourth boot: never confirmed
  EXPECT_EQ(plan.slot, 0u);
  EXPECT_TRUE(plan.changed);
  EXPECT_EQ(plan.next.active, 0u);
  EXPECT_EQ(plan.next.slots[1].state, SlotState::Bad);
  EXPECT_EQ(plan.next.fallback, kNoSlot);
  // And it is stable: booting the new record changes nothing more.
  const auto again = plan_boot(plan.next, all_bootable);
  EXPECT_EQ(again.slot, 0u);
  EXPECT_FALSE(again.changed);
}

TEST(SlotTableBoot, InvalidImageIsMarkedBadAndFallsBack) {
  const auto rec = with_states(SlotState::Confirmed, SlotState::Confirmed, 1u, 0u);
  const auto plan = plan_boot(rec, [](std::size_t slot) {
    return slot != 1u;
  });
  EXPECT_EQ(plan.slot, 0u);
  EXPECT_EQ(plan.next.slots[1].state, SlotState::Bad);
  EXPECT_TRUE(plan.changed);
}

TEST(SlotTableBoot, NoBootableFallbackMeansTheBootloader) {
  const auto rec = with_states(SlotState::Confirmed, SlotState::Confirmed, 1u, 0u);
  const auto plan = plan_boot(rec, [](std::size_t) {
    return false;
  });
  EXPECT_EQ(plan.slot, kNoSlot);
  EXPECT_EQ(plan.next.slots[1].state, SlotState::Bad);
}

TEST(SlotTableBoot, ErasedActiveSlotUsesTheFallback) {
  auto rec = with_states(SlotState::Empty, SlotState::Confirmed, 0u, 1u);  // force-erased active slot
  const auto plan = plan_boot(rec, all_bootable);
  EXPECT_EQ(plan.slot, 1u);
  EXPECT_EQ(plan.next.active, 1u);
}

// ---- flash journal ------------------------------------------------------------------------------------------------

// A flash that loses power at a chosen operation: that operation only gets as far as `torn` bytes, and every later one
// does nothing and fails.
class PowerCutFlash {
 public:
  static constexpr std::uint32_t kTotalSize = kFlashBytes;

  PowerCutFlash() { storage_.fill(0xFFu); }

  std::expected<void, FlashError> erase(std::uint32_t offset, std::uint32_t size) {
    if (!step()) {
      for (auto i = std::uint32_t{0u}; i < torn_ && i < size; ++i) {
        storage_[offset + i] = 0xFFu;
      }
      return std::unexpected(FlashError::RomLookupFailed);
    }
    for (auto i = std::uint32_t{0u}; i < size; ++i) {
      storage_[offset + i] = 0xFFu;
    }
    return {};
  }

  std::expected<void, FlashError> program(std::uint32_t offset, std::span<const std::uint8_t> data) {
    if (!step()) {
      for (auto i = std::size_t{0u}; i < torn_ && i < data.size(); ++i) {
        storage_[offset + i] &= data[i];
      }
      return std::unexpected(FlashError::RomLookupFailed);
    }
    for (auto i = std::size_t{0u}; i < data.size(); ++i) {
      storage_[offset + i] &= data[i];
    }
    return {};
  }

  std::span<const std::uint8_t> read_view(std::uint32_t offset, std::uint32_t size) const {
    return {&storage_[offset], size};
  }

  void cut_power_at(int op, std::uint32_t torn_bytes) {
    cut_at_ = op;
    torn_ = torn_bytes;
  }
  void restore_power() {
    cut_at_ = -1;
    dead_ = false;
  }
  [[nodiscard]] int operations() const { return ops_; }

 private:
  bool step() {
    if (dead_) {
      return false;
    }
    if (cut_at_ >= 0 && ops_ == cut_at_) {
      dead_ = true;
      ++ops_;
      return false;
    }
    ++ops_;
    return true;
  }

  std::array<std::uint8_t, kFlashBytes> storage_{};
  int ops_ = 0;
  int cut_at_ = -1;
  bool dead_ = false;
  std::uint32_t torn_ = 0u;
};

TEST(SlotTableStoreTest, BlankFlashHasNoTableAndFormatCreatesOne) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  auto store = SlotTableStore{flash};
  EXPECT_FALSE(store.load());
  EXPECT_FALSE(store.commit(fresh()));  // nothing to append to before a format
  ASSERT_TRUE(store.load_or_format(kSlots));
  EXPECT_EQ(store.record().seq, 1u);
  EXPECT_EQ(store.record().active, 0u);
  EXPECT_EQ(store.record().slots[1].offset, 0x20000u);
  auto reread = SlotTableStore{flash};
  ASSERT_TRUE(reread.load());
  EXPECT_EQ(reread.record(), store.record());
}

TEST(SlotTableStoreTest, CommitsSurviveAReloadAndTheJournalRollsOverBetweenSectors) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  const auto erases_after_format = flash.erase_count();
  auto expected_seq = store.record().seq;
  for (auto i = 1u; i <= 200u; ++i) {
    auto next = store.record();
    next.slots[0].build_id = i;
    ASSERT_TRUE(store.commit(next)) << i;
    EXPECT_EQ(store.record().seq, ++expected_seq);
    auto reread = SlotTableStore{flash};
    ASSERT_TRUE(reread.load()) << i;
    ASSERT_EQ(reread.record(), store.record()) << i;
    // A reloaded store continues the journal where the first one stopped.
    if (i % 50u == 0u) {
      auto continued = reread.record();
      continued.slots[1].build_id = i;
      ASSERT_TRUE(reread.commit(continued));
      ++expected_seq;
      ASSERT_TRUE(store.load());
      EXPECT_EQ(store.record(), reread.record());
    }
  }
  // 204 records at 32 per sector: a sector is erased about every 32 commits, not on every one.
  EXPECT_GE(flash.erase_count() - erases_after_format, 6u);
  EXPECT_LE(flash.erase_count() - erases_after_format, 8u);
}

// A write that lands but reports failure (the worst case for a flash driver) must not let two cells share a seq.
class FailAfterWriteFlash : public SimulatedFlash<kFlashBytes> {
 public:
  std::expected<void, FlashError> program(std::uint32_t offset, std::span<const std::uint8_t> data) {
    const auto result = SimulatedFlash<kFlashBytes>::program(offset, data);
    if (fail_next_) {
      fail_next_ = false;
      return std::unexpected(FlashError::RomLookupFailed);
    }
    return result;
  }
  bool fail_next_ = false;
};

TEST(SlotTableStoreTest, ACellThatWroteButReportedFailureDoesNotShadowTheNextCommit) {
  auto flash = FailAfterWriteFlash{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  auto failed = store.record();
  failed.slots[0].build_id = 111u;
  flash.fail_next_ = true;
  EXPECT_FALSE(store.commit(failed));
  auto good = store.record();
  good.slots[0].build_id = 222u;
  ASSERT_TRUE(store.commit(good));
  auto reread = SlotTableStore{flash};
  ASSERT_TRUE(reread.load());
  EXPECT_EQ(reread.record().slots[0].build_id, 222u);  // the later commit wins after a reboot
}

TEST(SlotTableStoreTest, ATornCellIsSkippedAndTheNewestValidRecordWins) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  auto next = store.record();
  next.slots[0].build_id = 7u;
  ASSERT_TRUE(store.commit(next));
  // Damage the next cell as an interrupted program would: some bits cleared, not a valid record.
  auto junk = std::array<std::uint8_t, 256>{};
  junk.fill(0xFFu);
  junk[2u * kRecordSize % 256u] = 0x00u;  // first byte of cell 2 (cells 0 and 1 share the first page)
  ASSERT_TRUE(flash.program(kTableOffset + 0u, junk).has_value());
  auto reread = SlotTableStore{flash};
  ASSERT_TRUE(reread.load());
  EXPECT_EQ(reread.record().slots[0].build_id, 7u);
  auto after = reread.record();
  after.slots[0].build_id = 8u;
  ASSERT_TRUE(reread.commit(after));
  auto third = SlotTableStore{flash};
  ASSERT_TRUE(third.load());
  EXPECT_EQ(third.record().slots[0].build_id, 8u);
}

TEST(SlotTableStoreTest, AnOldProgramThatWroteTheNewestRecordDoesNotMakeItForgetTheHighestVersion) {
  auto flash = PowerCutFlash{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  auto rec = store.record();
  rec.min_version = 9u;
  ASSERT_TRUE(store.commit(rec));
  rec.min_version = 0u;  // what one from before the versions writes
  ASSERT_TRUE(store.commit(rec));

  auto reloaded = SlotTableStore{flash};
  ASSERT_TRUE(reloaded.load());
  EXPECT_EQ(reloaded.record().seq, store.record().seq);
  EXPECT_EQ(reloaded.record().min_version, 9u);
}

TEST(SlotTableStoreTest, DamagedTableIsReformattedNotTrusted) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  auto zeros = std::array<std::uint8_t, 256>{};
  ASSERT_TRUE(flash.program(kTableOffset, zeros).has_value());  // clears every bit of the first page
  auto reread = SlotTableStore{flash};
  EXPECT_FALSE(reread.load());
  ASSERT_TRUE(reread.load_or_format(kSlots));
  EXPECT_EQ(reread.record().slots[0].state, SlotState::Empty);
}

// Cuts the power at every flash operation (and several tear points inside it) of a long run of commits that crosses a
// sector boundary: after the power returns the table must always read back as a record that was fully committed.
TEST(SlotTableStoreTest, PowerLossAtAnyPointLeavesAValidRecord) {
  constexpr auto kCommits = 70;  // crosses the 32-records-per-sector boundary twice
  // Count the operations of an uninterrupted run first.
  auto total_ops = 0;
  {
    auto flash = PowerCutFlash{};
    auto store = SlotTableStore{flash};
    ASSERT_TRUE(store.load_or_format(kSlots));
    for (auto i = 1; i <= kCommits; ++i) {
      auto next = store.record();
      next.slots[0].build_id = static_cast<std::uint32_t>(i);
      ASSERT_TRUE(store.commit(next));
    }
    total_ops = flash.operations();
  }
  ASSERT_GT(total_ops, kCommits);

  for (auto cut = 0; cut < total_ops; ++cut) {
    for (const auto torn : {0u, 1u, 100u, 128u, 255u, 2048u, 4095u}) {
      auto flash = PowerCutFlash{};
      flash.cut_power_at(cut, torn);
      auto store = SlotTableStore{flash};
      auto last_ok = std::uint32_t{0u};  // build_id of the last commit that reported success
      if (store.load_or_format(kSlots)) {
        for (auto i = 1; i <= kCommits; ++i) {
          auto next = store.record();
          next.slots[0].build_id = static_cast<std::uint32_t>(i);
          if (!store.commit(next)) {
            break;
          }
          last_ok = static_cast<std::uint32_t>(i);
        }
      }
      flash.restore_power();
      auto after = SlotTableStore{flash};
      if (!after.load()) {
        // Only possible if the power died while the table was being created.
        ASSERT_EQ(last_ok, 0u) << "cut " << cut << " torn " << torn;
        ASSERT_TRUE(after.load_or_format(kSlots));
        continue;
      }
      // The record that was being written may or may not have made it; anything older or newer may not appear.
      const auto id = after.record().slots[0].build_id;
      ASSERT_TRUE(id == last_ok || id == last_ok + 1u) << "cut " << cut << " torn " << torn << " id " << id;
      ASSERT_EQ(after.record().slot_count, 2u);
      // The journal keeps working after the interruption.
      auto next = after.record();
      next.slots[1].build_id = 99u;
      ASSERT_TRUE(after.commit(next)) << "cut " << cut << " torn " << torn;
      auto final_read = SlotTableStore{flash};
      ASSERT_TRUE(final_read.load());
      ASSERT_EQ(final_read.record().slots[1].build_id, 99u);
      ASSERT_EQ(final_read.record().slots[0].build_id, id);
    }
  }
}

}  // namespace

namespace {

TEST(AppSlotTest, ConfirmsOnlyTheRunningActiveTrialSlot) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  auto rec = store.record();
  rec.slots[0].state = SlotState::Confirmed;
  rec.slots[1].state = SlotState::Trial;
  rec.slots[1].boots_left = 2u;
  rec.active = 1u;
  rec.fallback = 0u;
  ASSERT_TRUE(store.commit(rec));
  const auto seq = store.record().seq;

  const auto slot0 = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
  const auto slot1 = static_cast<std::uint32_t>(kFlashXipBase) + 0x20000u;
  EXPECT_FALSE(confirm(flash, slot0));          // slot 0 is running (GP15 override), not the trial slot
  EXPECT_FALSE(confirm(flash, 0x2000'0000u));   // not in flash at all
  EXPECT_EQ(read_table(flash)->seq, seq);       // refused: nothing written
  EXPECT_TRUE(confirm(flash, slot1 + 0x100u));  // anywhere inside the slot counts
  EXPECT_EQ(read_table(flash)->slots[1].state, SlotState::Confirmed);
  const auto confirmed_seq = read_table(flash)->seq;
  EXPECT_TRUE(confirm(flash, slot1));  // again: fine, and no new record
  EXPECT_EQ(read_table(flash)->seq, confirmed_seq);
}

TEST(AppSlotTest, RollbackSwitchesToTheFallbackAndMarksTheTrialBad) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  auto store = SlotTableStore{flash};
  ASSERT_TRUE(store.load_or_format(kSlots));
  auto rec = store.record();
  rec.slots[0].state = SlotState::Confirmed;
  rec.slots[1].state = SlotState::Trial;
  rec.slots[1].boots_left = 3u;
  rec.active = 1u;
  rec.fallback = 0u;
  ASSERT_TRUE(store.commit(rec));
  const auto slot1 = static_cast<std::uint32_t>(kFlashXipBase) + 0x20000u;
  ASSERT_TRUE(rollback(flash, slot1));
  const auto after = read_table(flash);
  ASSERT_TRUE(after.has_value());
  EXPECT_EQ(after->active, 0u);
  EXPECT_EQ(after->slots[1].state, SlotState::Bad);
  EXPECT_FALSE(rollback(flash, slot1));  // nothing left to go back to, and slot 1 is no longer the active one
}

TEST(AppSlotTest, WithoutATableNothingHappens) {
  auto flash = SimulatedFlash<kFlashBytes>{};
  EXPECT_FALSE(read_table(flash).has_value());
  EXPECT_FALSE(confirm(flash, static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u));
  EXPECT_FALSE(rollback(flash, static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u));
}

}  // namespace
