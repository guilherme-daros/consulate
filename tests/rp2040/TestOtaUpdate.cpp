#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "rp2040/boot/OtaUpdate.hpp"
#include "rp2040/hal/Flash.hpp"

namespace {

using namespace rp2040::boot;
using namespace rp2040::hal;

#include "TestSignedFixture.inc"

using TestFlash = SimulatedFlash<256u * 1024u>;
constexpr auto kSlots = std::array{Slot{0x10000u, 0x10000u}, Slot{0x20000u, 0x10000u}};
constexpr auto kSlotAVectors =
    static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;  // the fixture is linked for slot A
constexpr auto kSlotBVectors = static_cast<std::uint32_t>(kFlashXipBase) + 0x20000u;

// A device that runs slot A, Confirmed, with an image of its own.
struct Device {
  TestFlash flash;
  std::optional<SlotTableStore<TestFlash>> store{std::in_place, flash};

  Device() {
    EXPECT_TRUE(store->load_or_format(kSlots));
    auto next = store->record();
    EXPECT_EQ(mark_written(next, 0u, 1000u, 0x1234u), TableError::None);
    EXPECT_EQ(activate(next, 0u, false), TableError::None);
    EXPECT_TRUE(store->commit(next));
  }

  TableRecord table() {
    store.emplace(flash);
    EXPECT_TRUE(store->load());
    return store->record();
  }
};

struct Update {
  std::vector<std::uint8_t> prefix{kFixturePrefix.begin(), kFixturePrefix.end()};
  std::vector<std::uint8_t> image{kFixtureImage.begin(), kFixtureImage.end()};
  std::vector<std::uint8_t> signature{kFixtureSignature.begin(), kFixtureSignature.end()};
  std::vector<std::uint32_t> relocs{kFixtureRelocs.begin(), kFixtureRelocs.end()};

  OtaStatus begin(OtaUpdater<TestFlash>& updater) {
    return updater.begin(std::span<const std::uint8_t, 64>{prefix}, relocs);
  }
  OtaStatus finish(OtaUpdater<TestFlash>& updater, bool trial = true) {
    return updater.finish(std::span<const std::uint8_t, 64>{signature}, trial);
  }
  // The image in chunks of `chunk` bytes.
  OtaStatus stream(OtaUpdater<TestFlash>& updater, std::size_t chunk) {
    for (auto at = std::size_t{0}; at < image.size(); at += chunk) {
      if (const auto status = updater.write({image.data() + at, std::min(chunk, image.size() - at)});
          status != OtaStatus::Ok) {
        return status;
      }
    }
    return OtaStatus::Ok;
  }
};

OtaUpdater<TestFlash> make_updater(Device& device, std::uint32_t running = kSlotAVectors) {
  return OtaUpdater<TestFlash>{device.flash, kFixtureKey, running};
}

// What slot B must hold: the image with every relocated word moved by the distance between the slots.
std::vector<std::uint8_t> expected_slot_b() {
  auto expected = std::vector<std::uint8_t>{kFixtureImage.begin(), kFixtureImage.end()};
  for (const auto offset : kFixtureRelocs) {
    write_u32_le(&expected[offset], read_u32_le(&expected[offset]) + (kSlotBVectors - kSlotAVectors));
  }
  return expected;
}

TEST(OtaUpdate, AGoodUpdateInstallsRelocatedIntoTheOtherSlotAndStartsAsATrial) {
  for (const auto chunk : {std::size_t{1}, std::size_t{7}, std::size_t{256}, std::size_t{300}, std::size_t{600}}) {
    auto device = Device{};
    auto updater = make_updater(device);
    auto job = Update{};
    ASSERT_EQ(job.begin(updater), OtaStatus::Ok) << chunk;
    EXPECT_TRUE(updater.busy());
    EXPECT_EQ(updater.slot(), 1u);
    ASSERT_EQ(job.stream(updater, chunk), OtaStatus::Ok) << chunk;
    EXPECT_EQ(updater.received(), updater.total());
    ASSERT_EQ(job.finish(updater), OtaStatus::Ok) << chunk;
    EXPECT_FALSE(updater.busy());

    const auto stored = device.flash.read_view(0x20000u, 600u);
    const auto expected = expected_slot_b();
    EXPECT_TRUE(std::equal(stored.begin(), stored.end(), expected.begin())) << chunk;
    const auto rec = device.table();
    EXPECT_EQ(rec.active, 1u);
    EXPECT_EQ(rec.fallback, 0u);
    EXPECT_EQ(rec.slots[1].state, SlotState::Trial);
    EXPECT_EQ(rec.slots[1].image_size, 600u);
    EXPECT_EQ(rec.slots[1].image_crc, crc32(expected));
    EXPECT_EQ(rec.slots[1].link_base, kFixtureLinkBase);
    EXPECT_EQ(rec.slots[1].build_id, kFixtureBuildId);
    EXPECT_EQ(rec.slots[0].state, SlotState::Confirmed);  // the way back is untouched
  }
}

TEST(OtaUpdate, WithoutTrialTheNewImageIsConfirmedAtOnce) {
  auto device = Device{};
  auto updater = make_updater(device);
  auto job = Update{};
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
  ASSERT_EQ(job.stream(updater, 256), OtaStatus::Ok);
  ASSERT_EQ(job.finish(updater, false), OtaStatus::Ok);
  EXPECT_EQ(device.table().slots[1].state, SlotState::Confirmed);
}

TEST(OtaUpdate, AnUpdateRunningFromSlotBGoesToSlotA) {
  auto device = Device{};
  auto& store = *device.store;
  auto next = store.record();
  ASSERT_EQ(mark_written(next, 1u, 100u, 1u), TableError::None);
  ASSERT_EQ(activate(next, 1u, false), TableError::None);  // B active and Confirmed; A is the fallback, Confirmed
  ASSERT_TRUE(store.commit(next));
  auto updater = make_updater(device, kSlotBVectors);
  auto job = Update{};
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
  EXPECT_EQ(updater.slot(), 0u);
  ASSERT_EQ(job.stream(updater, 256), OtaStatus::Ok);
  ASSERT_EQ(job.finish(updater), OtaStatus::Ok);
  // Linked for A and installed in A: nothing moved.
  const auto stored = device.flash.read_view(0x10000u, 600u);
  EXPECT_TRUE(std::equal(stored.begin(), stored.end(), kFixtureImage.begin()));
}

TEST(OtaUpdate, ASignatureThatDoesNotMatchLeavesTheSlotEmptyAndTheRunningImageActive) {
  for (const auto victim : {std::size_t{0}, std::size_t{9}, std::size_t{300}, std::size_t{599}}) {
    auto device = Device{};
    auto updater = make_updater(device);
    auto job = Update{};
    job.image[victim] ^= 1u;
    ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
    ASSERT_EQ(job.stream(updater, 100), OtaStatus::Ok);
    EXPECT_EQ(job.finish(updater), OtaStatus::BadSignature) << victim;
    const auto rec = device.table();
    EXPECT_EQ(rec.slots[1].state, SlotState::Empty);
    EXPECT_EQ(rec.active, 0u);
  }
  auto device = Device{};
  auto updater = make_updater(device);
  auto job = Update{};
  job.signature[40] ^= 0x80u;
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
  ASSERT_EQ(job.stream(updater, 256), OtaStatus::Ok);
  EXPECT_EQ(job.finish(updater), OtaStatus::BadSignature);
}

TEST(OtaUpdate, ChangedRelocationOffsetsAreNotWhatWasSigned) {
  auto device = Device{};
  auto updater = make_updater(device);
  auto job = Update{};
  job.relocs.back() = 584u;  // still a word inside the image, but not the signed list
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
  ASSERT_EQ(job.stream(updater, 256), OtaStatus::Ok);
  EXPECT_EQ(job.finish(updater), OtaStatus::BadSignature);
  EXPECT_EQ(device.table().slots[1].state, SlotState::Empty);
}

TEST(OtaUpdate, HeadersAndRelocationListsAreCheckedBeforeAnythingIsErased) {
  auto device = Device{};
  auto updater = make_updater(device);
  auto programs = device.flash.program_count();
  {
    auto job = Update{};
    job.prefix[8] ^= 1u;  // another key
    EXPECT_EQ(job.begin(updater), OtaStatus::WrongKey);
  }
  {
    auto job = Update{};
    job.prefix[0] ^= 1u;
    EXPECT_EQ(job.begin(updater), OtaStatus::BadHeader);
  }
  {
    auto job = Update{};
    job.relocs.pop_back();  // the header counts six
    EXPECT_EQ(job.begin(updater), OtaStatus::BadHeader);
  }
  {
    auto job = Update{};
    std::swap(job.relocs[0], job.relocs[1]);
    EXPECT_EQ(job.begin(updater), OtaStatus::BadRelocs);
  }
  {
    auto job = Update{};
    job.relocs[2] += 1u;  // not word aligned
    EXPECT_EQ(job.begin(updater), OtaStatus::BadRelocs);
  }
  {
    auto job = Update{};
    job.relocs.back() = 598u;  // runs past the end (and is unaligned)
    EXPECT_EQ(job.begin(updater), OtaStatus::BadRelocs);
  }
  {
    auto job = Update{};
    write_u32_le(&job.prefix[12], 0x20000u);  // larger than the slot
    EXPECT_NE(job.begin(updater), OtaStatus::Ok);
  }
  EXPECT_FALSE(updater.busy());
  EXPECT_EQ(device.flash.program_count(), programs);
  EXPECT_EQ(device.table().slots[1].state, SlotState::Empty);
}

TEST(OtaUpdate, ASlotThatIsTheOnlyWayBackIsNotTouched) {
  auto device = Device{};
  auto& store = *device.store;
  auto next = store.record();
  ASSERT_EQ(mark_written(next, 1u, 100u, 1u), TableError::None);
  ASSERT_EQ(activate(next, 1u, true), TableError::None);  // B is a Trial; A, Confirmed, is its fallback
  ASSERT_TRUE(store.commit(next));
  auto updater = make_updater(device, kSlotBVectors);  // running the trial: the other slot is the fallback
  auto job = Update{};
  EXPECT_EQ(job.begin(updater), OtaStatus::SlotBusy);
  EXPECT_EQ(device.table().slots[0].state, SlotState::Confirmed);
}

TEST(OtaUpdate, OutOfOrderUseIsRefused) {
  auto device = Device{};
  auto updater = make_updater(device);
  auto job = Update{};
  EXPECT_EQ(updater.write(job.image), OtaStatus::BadState);  // before begin
  EXPECT_EQ(job.finish(updater), OtaStatus::BadState);
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
  ASSERT_EQ(updater.write({job.image.data(), 300u}), OtaStatus::Ok);
  EXPECT_EQ(job.finish(updater), OtaStatus::Incomplete);  // early: the update stays open
  EXPECT_TRUE(updater.busy());
  ASSERT_EQ(updater.write({job.image.data() + 300u, 300u}), OtaStatus::Ok);
  EXPECT_EQ(updater.write({job.image.data(), 1u}), OtaStatus::TooMuchData);  // one byte too many ends it
  EXPECT_FALSE(updater.busy());
  EXPECT_EQ(job.finish(updater), OtaStatus::BadState);
}

TEST(OtaUpdate, AnAbandonedUpdateLeavesNothingBootableAndCanBeRestarted) {
  auto device = Device{};
  {
    auto updater = make_updater(device);
    auto job = Update{};
    ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
    ASSERT_EQ(updater.write({job.image.data(), 400u}), OtaStatus::Ok);
  }  // power cut: the updater is gone
  auto rec = device.table();
  EXPECT_EQ(rec.slots[1].state, SlotState::Empty);
  EXPECT_EQ(rec.active, 0u);
  auto updater = make_updater(device);
  auto job = Update{};
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);  // erases again: the old half page is gone
  ASSERT_EQ(job.stream(updater, 256), OtaStatus::Ok);
  EXPECT_EQ(job.finish(updater), OtaStatus::Ok);
}

TEST(OtaUpdate, ADeviceWithoutATableCannotBeUpdated) {
  auto flash = TestFlash{};
  auto updater = OtaUpdater<TestFlash>{flash, kFixtureKey, kSlotAVectors};
  auto job = Update{};
  EXPECT_EQ(job.begin(updater), OtaStatus::NoTable);
}

TEST(OtaUpdate, APageThatDoesNotReadBackAsWrittenFailsTheUpdate) {
  auto device = Device{};
  auto updater = make_updater(device);
  auto job = Update{};
  ASSERT_EQ(job.begin(updater), OtaStatus::Ok);
  // Flash that was not erased cannot be programmed to arbitrary data (bits only clear): simulate a stuck-low cell.
  auto zeros = std::vector<std::uint8_t>(256u, 0u);
  ASSERT_TRUE(device.flash.program(0x20000u, zeros));
  EXPECT_EQ(job.stream(updater, 256), OtaStatus::FlashFailed);
  EXPECT_FALSE(updater.busy());
  EXPECT_EQ(device.table().slots[1].state, SlotState::Empty);
}

}  // namespace
