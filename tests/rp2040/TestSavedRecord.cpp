#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "rp2040/boot/SavedRecord.hpp"

namespace {

using Flash = rp2040::hal::SimulatedFlash<16u * 1024u>;
using Record = rp2040::boot::SavedRecord<Flash>;
using Bytes = std::vector<std::uint8_t>;

constexpr auto kOffset = std::uint32_t{4096u};
constexpr auto kMagic = std::uint32_t{0x12345678u};

Bytes loaded(const Record& record, std::size_t size = 3u) {
  auto bytes = Bytes(size, 0xeeu);
  return record.load(bytes) ? bytes : Bytes{};
}

}  // namespace

TEST(SavedRecordTest, BlankFlashHoldsNothing) {
  auto flash = Flash{};
  EXPECT_EQ(loaded(Record{flash, kOffset, kMagic}), Bytes{});
}

TEST(SavedRecordTest, TheNewestSaveCountsAlsoAfterTheSectorWasFull) {
  auto flash = Flash{};
  for (auto i = std::uint8_t{0u}; i < 40u; ++i) {
    ASSERT_TRUE((Record{flash, kOffset, kMagic}.save(Bytes{i, 1u, 2u})));
    ASSERT_EQ(loaded(Record{flash, kOffset, kMagic}), (Bytes{i, 1u, 2u}));
  }
  EXPECT_EQ(flash.erase_count(), 2u);  // after 16 and after 32
}

TEST(SavedRecordTest, TheSameAgainIsNotWritten) {
  auto flash = Flash{};
  auto record = Record{flash, kOffset, kMagic};
  ASSERT_TRUE(record.save(Bytes{1u, 2u, 3u}));
  const auto written = flash.program_count();
  ASSERT_TRUE(record.save(Bytes{1u, 2u, 3u}));
  EXPECT_EQ(flash.program_count(), written);
}

TEST(SavedRecordTest, ASaveThatWasCutOffLeavesTheOneBefore) {
  auto flash = Flash{};
  auto record = Record{flash, kOffset, kMagic};
  ASSERT_TRUE(record.save(Bytes{1u, 2u, 3u}));
  ASSERT_TRUE(record.save(Bytes{4u, 5u, 6u}));
  auto torn = std::array<std::uint8_t, 256>{};
  torn.fill(0xffu);
  torn[13] = 0u;  // a byte of the second one's data
  ASSERT_TRUE(flash.program(kOffset + 256u, torn));
  EXPECT_EQ(loaded(record), (Bytes{1u, 2u, 3u}));
  // The damaged page is left out, and the next save is found again.
  ASSERT_TRUE(record.save(Bytes{7u, 8u, 9u}));
  EXPECT_EQ(loaded(record), (Bytes{7u, 8u, 9u}));
  EXPECT_EQ(flash.erase_count(), 0u);
}

TEST(SavedRecordTest, AnotherSizeAndAnotherProgramsDataAreNotTaken) {
  auto flash = Flash{};
  auto record = Record{flash, kOffset, kMagic};
  ASSERT_TRUE(record.save(Bytes{1u, 2u, 3u}));
  EXPECT_EQ(loaded(record, 4u), Bytes{});
  EXPECT_EQ(loaded(Record{flash, kOffset, kMagic + 1u}), Bytes{});
}

TEST(SavedRecordTest, HoldsWhatFitsAPageAndNoMore) {
  auto flash = Flash{};
  auto record = Record{flash, kOffset, kMagic};
  EXPECT_FALSE(record.save(Bytes(Record::kMaxSize + 1u, 7u)));
  ASSERT_TRUE(record.save(Bytes(Record::kMaxSize, 7u)));
  EXPECT_EQ(loaded(record, Record::kMaxSize), Bytes(Record::kMaxSize, 7u));
}

TEST(SavedRecordTest, EraseLeavesNothingOfAnySaveAndNoOtherSectorIsTouched) {
  auto flash = Flash{};
  auto record = Record{flash, kOffset, kMagic};
  auto page = std::array<std::uint8_t, 256>{};
  ASSERT_TRUE(flash.program(kOffset - 256u, page));
  ASSERT_TRUE(flash.program(kOffset + 4096u, page));
  ASSERT_TRUE(record.save(Bytes{1u, 2u, 3u}));
  ASSERT_TRUE(record.save(Bytes{4u, 5u, 6u}));
  ASSERT_TRUE(record.erase());
  EXPECT_TRUE(std::ranges::all_of(flash.read_view(kOffset, 4096u), [](auto byte) {
    return byte == 0xffu;
  }));
  EXPECT_TRUE(std::ranges::equal(flash.read_view(kOffset - 256u, 256u), page));
  EXPECT_TRUE(std::ranges::equal(flash.read_view(kOffset + 4096u, 256u), page));
}

TEST(SavedRecordTest, ErasingABlankSectorCostsNoErase) {
  auto flash = Flash{};
  EXPECT_TRUE((Record{flash, kOffset, kMagic}.erase()));
  EXPECT_EQ(flash.erase_count(), 0u);
}

TEST(SavedRecordTest, SaysSoIfTheFlashDidNotDoIt) {
  // Takes every order, and does nothing.
  struct WornOut : Flash {
    std::expected<void, rp2040::hal::FlashError> erase(std::uint32_t, std::uint32_t) noexcept { return {}; }
    std::expected<void, rp2040::hal::FlashError> program(std::uint32_t, std::span<const std::uint8_t>) noexcept {
      return {};
    }
  };
  auto flash = WornOut{};
  auto record = rp2040::boot::SavedRecord<WornOut>{flash, kOffset, kMagic};
  EXPECT_FALSE(record.save(Bytes{1u, 2u, 3u}));
  auto page = std::array<std::uint8_t, 256>{};
  ASSERT_TRUE(flash.Flash::program(kOffset, page));
  EXPECT_FALSE(record.erase());
}
