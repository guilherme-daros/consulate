#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "rp2040/boot/OtaReceiver.hpp"
#include "rp2040/hal/Flash.hpp"

namespace {

using namespace rp2040::boot;
using namespace rp2040::hal;

#include "TestSignedFixture.inc"

using TestFlash = SimulatedFlash<256u * 1024u>;
constexpr auto kSlots = std::array{Slot{0x10000u, 0x10000u}, Slot{0x20000u, 0x10000u}};
constexpr auto kSlotAVectors = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
using Updater = OtaUpdater<TestFlash>;
using Receiver = OtaReceiver<Updater, 64u>;

std::vector<std::uint8_t> frame(char tag, std::span<const std::uint8_t> payload = {}) {
  auto out =
      std::vector<std::uint8_t>{static_cast<std::uint8_t>(tag), static_cast<std::uint8_t>(payload.size() & 0xffu),
                                static_cast<std::uint8_t>(payload.size() >> 8u)};
  out.insert(out.end(), payload.begin(), payload.end());
  return out;
}

struct Rig {
  TestFlash flash;
  std::optional<Updater> updater;
  std::optional<Receiver> receiver;

  Rig() {
    auto store = SlotTableStore<TestFlash>{flash};
    EXPECT_TRUE(store.load_or_format(kSlots));
    auto next = store.record();
    EXPECT_EQ(mark_written(next, 0u, 1000u, 0x1234u), TableError::None);
    EXPECT_EQ(activate(next, 0u, false), TableError::None);
    EXPECT_TRUE(store.commit(next));
    updater.emplace(flash, kFixtureKey, kSlotAVectors);
    receiver.emplace(*updater);
  }

  // Sends a frame; the reply to it (every frame is answered once, when its last byte arrives).
  std::uint8_t send(const std::vector<std::uint8_t>& bytes) {
    auto reply = std::optional<std::uint8_t>{};
    for (const auto byte : bytes) {
      EXPECT_FALSE(reply.has_value()) << "a reply before the frame was complete";
      reply = receiver->feed(byte);
    }
    EXPECT_TRUE(reply.has_value());
    return reply.value_or(0xEEu);
  }

  std::uint8_t send_prefix_and_relocs() {
    auto words = std::vector<std::uint8_t>{};
    for (const auto offset : kFixtureRelocs) {
      for (auto i = 0u; i < 4u; ++i) {
        words.push_back(static_cast<std::uint8_t>(offset >> (8u * i)));
      }
    }
    if (const auto reply = send(frame('P', kFixturePrefix)); reply != 0u) {
      return reply;
    }
    return words.empty() ? std::uint8_t{0u} : send(frame('R', words));
  }

  std::uint8_t send_image(std::size_t chunk) {
    for (auto at = std::size_t{0}; at < kFixtureImage.size(); at += chunk) {
      const auto n = std::min(chunk, kFixtureImage.size() - at);
      if (const auto reply = send(frame('W', std::span{kFixtureImage}.subspan(at, n))); reply != 0u) {
        return reply;
      }
    }
    return 0u;
  }

  std::uint8_t send_finish(bool trial) {
    auto payload = std::vector<std::uint8_t>{kFixtureSignature.begin(), kFixtureSignature.end()};
    payload.push_back(trial ? 1u : 0u);
    return send(frame('F', payload));
  }

  TableRecord table() {
    auto store = SlotTableStore<TestFlash>{flash};
    EXPECT_TRUE(store.load());
    return store.record();
  }
};

TEST(OtaReceiver, AFullUpdateStreamedAsFramesInstallsAndEndsInstalled) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  EXPECT_TRUE(rig.receiver->receiving());
  ASSERT_EQ(rig.send_image(512), 0u);
  EXPECT_FALSE(rig.receiver->installed());
  ASSERT_EQ(rig.send_finish(true), 0u);
  EXPECT_TRUE(rig.receiver->installed());
  EXPECT_FALSE(rig.receiver->receiving());
  const auto rec = rig.table();
  EXPECT_EQ(rec.active, 1u);
  EXPECT_EQ(rec.slots[1].state, SlotState::Trial);
  EXPECT_EQ(rec.slots[1].build_id, kFixtureBuildId);
}

TEST(OtaReceiver, SmallFramesAndNoTrialWorkToo) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  ASSERT_EQ(rig.send_image(37), 0u);
  ASSERT_EQ(rig.send_finish(false), 0u);
  EXPECT_EQ(rig.table().slots[1].state, SlotState::Confirmed);
}

TEST(OtaReceiver, StatusesFromTheUpdaterComeBackAsTheReply) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  ASSERT_EQ(rig.send_image(256), 0u);
  auto bad = std::vector<std::uint8_t>{kFixtureSignature.begin(), kFixtureSignature.end()};
  bad[3] ^= 0x01u;
  bad.push_back(1u);
  EXPECT_EQ(rig.send(frame('F', bad)), static_cast<std::uint8_t>(OtaStatus::BadSignature));
  EXPECT_FALSE(rig.receiver->installed());
  EXPECT_EQ(rig.table().slots[1].state, SlotState::Empty);
  // The update is over; a write now is out of order.
  EXPECT_EQ(rig.send(frame('W', std::span{kFixtureImage}.first(4))), static_cast<std::uint8_t>(OtaStatus::BadState));
}

TEST(OtaReceiver, StartBeforeAPrefixAndMalformedFramesAreRefused) {
  auto rig = Rig{};
  EXPECT_EQ(rig.send(frame('S')), static_cast<std::uint8_t>(OtaReply::BadOrder));
  EXPECT_EQ(rig.send(frame('P', std::span{kFixturePrefix}.first(10))), static_cast<std::uint8_t>(OtaReply::BadFrame));
  EXPECT_EQ(rig.send(frame('Z')), static_cast<std::uint8_t>(OtaReply::BadFrame));
  const auto three = std::array<std::uint8_t, 3>{1u, 2u, 3u};
  ASSERT_EQ(rig.send(frame('P', kFixturePrefix)), 0u);
  EXPECT_EQ(rig.send(frame('R', three)), static_cast<std::uint8_t>(OtaReply::BadFrame));
  EXPECT_EQ(rig.send(frame('F', three)), static_cast<std::uint8_t>(OtaReply::BadFrame));
  // A length over the limit is refused as soon as the header is in.
  auto reply = std::optional<std::uint8_t>{};
  for (const auto byte : {std::uint8_t{'W'}, std::uint8_t{0x01}, std::uint8_t{0x02}}) {  // 0x0201 = 513
    reply = rig.receiver->feed(byte);
  }
  EXPECT_EQ(reply, static_cast<std::uint8_t>(OtaReply::BadFrame));
  EXPECT_FALSE(rig.receiver->in_frame());
}

TEST(OtaReceiver, MoreOffsetsThanTheDeviceHoldsAreRefused) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send(frame('P', kFixturePrefix)), 0u);
  const auto chunk = std::vector<std::uint8_t>(4u * 40u, 0u);
  ASSERT_EQ(rig.send(frame('R', chunk)), 0u);
  EXPECT_EQ(rig.send(frame('R', chunk)), static_cast<std::uint8_t>(OtaReply::TooManyRelocs));
}

TEST(OtaReceiver, ANewPrefixRestartsAndAbortGivesUp) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  ASSERT_EQ(rig.send(frame('W', std::span{kFixtureImage}.first(300))), 0u);
  EXPECT_EQ(rig.send(frame('A')), 0u);
  EXPECT_FALSE(rig.receiver->receiving());
  EXPECT_EQ(rig.table().slots[1].state, SlotState::Empty);
  // Start again from the beginning: the whole thing still works.
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  ASSERT_EQ(rig.send_image(256), 0u);
  ASSERT_EQ(rig.send_finish(true), 0u);
  EXPECT_TRUE(rig.receiver->installed());
}

TEST(OtaReceiver, APrefixDropsTheUnfinishedUpdateAtOnce) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  EXPECT_TRUE(rig.updater->busy());
  EXPECT_EQ(rig.send(frame('P', kFixturePrefix)), 0u);
  EXPECT_FALSE(rig.updater->busy());
}

TEST(OtaReceiver, EveryStartNeedsAPrefixOfItsOwn) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  const auto erased = rig.flash.erase_count();
  EXPECT_EQ(rig.send(frame('S')), static_cast<std::uint8_t>(OtaReply::BadOrder));
  EXPECT_EQ(rig.flash.erase_count(), erased);
  EXPECT_TRUE(rig.receiver->receiving());  // the update that was started goes on
}

TEST(OtaReceiver, AbortDropsTheUpdateAndThePrefix) {
  auto rig = Rig{};
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  EXPECT_FALSE(rig.receiver->feed('W').has_value());
  rig.receiver->abort();
  EXPECT_FALSE(rig.receiver->in_frame());
  EXPECT_EQ(rig.send(frame('S')), static_cast<std::uint8_t>(OtaReply::BadOrder));
  ASSERT_EQ(rig.send_prefix_and_relocs(), 0u);
  ASSERT_EQ(rig.send(frame('S')), 0u);
  rig.receiver->abort();
  EXPECT_FALSE(rig.receiver->receiving());
}

TEST(OtaReceiver, ResetDropsAHalfReceivedFrame) {
  auto rig = Rig{};
  EXPECT_FALSE(rig.receiver->in_frame());
  EXPECT_FALSE(rig.receiver->feed('W').has_value());
  EXPECT_TRUE(rig.receiver->in_frame());
  rig.receiver->reset();
  EXPECT_FALSE(rig.receiver->in_frame());
  EXPECT_EQ(rig.send(frame('A')), 0u);  // the stream is usable again
}

}  // namespace
