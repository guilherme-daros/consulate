#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <deque>
#include <expected>
#include <span>
#include <utility>
#include <vector>

#include "ble/Advertiser.hpp"

namespace {

using ble::AdvertiserError;
using ble::AdvertisingData;
using ble::HciError;
using ble::HciPacket;
using ble::HciReceived;
using Bytes = std::vector<std::uint8_t>;

struct FakeHci {
  static inline std::vector<Bytes> sent;
  static inline std::deque<Bytes> events;
  static inline bool broken = false;
  static inline int polls = 0;
  static inline int busy = 0;  // sends to refuse

  static std::expected<void, HciError> send(HciPacket type, std::span<const std::uint8_t> packet) noexcept {
    EXPECT_EQ(type, HciPacket::Command);
    if (broken) {
      return std::unexpected(HciError::Failed);
    }
    if (busy > 0) {
      --busy;
      return std::unexpected(HciError::Busy);
    }
    sent.emplace_back(packet.begin(), packet.end());
    return {};
  }
  static std::expected<HciReceived, HciError> receive(std::span<std::uint8_t> buffer) noexcept {
    if (events.empty()) {
      return HciReceived{};
    }
    const auto event = events.front();
    events.pop_front();
    std::ranges::copy(event, buffer.begin());
    return HciReceived{HciPacket::Event, event.size()};
  }
};

using Advertiser = ble::Advertiser;
using State = Advertiser::State;

constexpr auto kAddress = ble::Address{0x28u, 0xcdu, 0xc1u, 0x01u, 0x02u, 0x03u};
constexpr auto kSetAddress = std::uint16_t{0xfc01u};

constexpr auto kController = ble::Controller{
    .address =
        []() noexcept {
          return kAddress;
        },
    .send = FakeHci::send,
    .receive = FakeHci::receive,
    .poll =
        []() noexcept {
          ++FakeHci::polls;
        },
    .max_send_length = 259u,
    .set_address_command = kSetAddress,
};

std::uint16_t opcode(const Bytes& command) { return static_cast<std::uint16_t>(command[0] | (command[1] << 8u)); }
Bytes complete(std::uint16_t code, std::uint8_t status = 0u) {
  return {0x0eu, 4u, 1u, static_cast<std::uint8_t>(code), static_cast<std::uint8_t>(code >> 8u), status};
}

class BleAdvertiserTest : public testing::Test {
 protected:
  void SetUp() override {
    FakeHci::sent.clear();
    FakeHci::events.clear();
    FakeHci::broken = false;
    FakeHci::busy = 0;
  }

  // Runs until nothing more is sent, answering every command.
  void answer_all() {
    for (auto answered = std::size_t{0u};;) {
      const auto refusing = FakeHci::busy > 0;
      advertiser.update(now);
      if (answered == FakeHci::sent.size()) {
        if (!refusing) {
          return;
        }
        continue;  // refused: it comes again
      }
      FakeHci::events.push_back(complete(opcode(FakeHci::sent[answered++])));
    }
  }

  void advertise() {
    advertiser.start(Bytes{1u, 2u, 3u});
    answer_all();
    ASSERT_EQ(advertiser.state(), State::Advertising);
    FakeHci::sent.clear();
  }

  Advertiser advertiser{kController};
  std::uint64_t now = 0u;
};

}  // namespace

TEST_F(BleAdvertiserTest, SetsTheControllerUpOneCommandAtATime) {
  advertiser.start(Bytes{2u, 1u, 6u});
  advertiser.update(now);
  advertiser.update(now);
  ASSERT_EQ(FakeHci::sent.size(), 1u);
  EXPECT_EQ(FakeHci::sent[0], (Bytes{0x03u, 0x0cu, 0u}));
  FakeHci::sent.clear();
  FakeHci::events.push_back(complete(Advertiser::kReset));
  answer_all();

  ASSERT_EQ(FakeHci::sent.size(), 4u);
  EXPECT_EQ(FakeHci::sent[0], (Bytes{0x01u, 0xfcu, 6u, 0x03u, 0x02u, 0x01u, 0xc1u, 0xcdu, 0x28u}));
  EXPECT_EQ(FakeHci::sent[1],
            (Bytes{0x06u, 0x20u, 15u, 0x20u, 0x03u, 0x20u, 0x03u, 3u, 0, 0, 0, 0, 0, 0, 0, 0, 7u, 0}));
  auto data = Bytes{0x08u, 0x20u, 32u, 3u, 2u, 1u, 6u};
  data.resize(3u + 32u);
  EXPECT_EQ(FakeHci::sent[2], data);
  EXPECT_EQ(FakeHci::sent[3], (Bytes{0x0au, 0x20u, 1u, 1u}));
  EXPECT_EQ(advertiser.state(), State::Advertising);
}

TEST_F(BleAdvertiserTest, PollsTheControllerWhileItRuns) {
  FakeHci::polls = 0;
  advertiser.update(now);
  EXPECT_EQ(FakeHci::polls, 0);
  advertiser.start(Bytes{2u, 1u, 6u});
  advertiser.update(now);
  EXPECT_EQ(FakeHci::polls, 1);
}

TEST_F(BleAdvertiserTest, SetsNoAddressOnAChipThatHasItsOwn) {
  static constexpr auto kWithAddress = [] {
    auto controller = kController;
    controller.set_address_command = 0u;
    return controller;
  }();
  advertiser = Advertiser{kWithAddress};
  advertiser.start(Bytes{2u, 1u, 6u});
  answer_all();
  ASSERT_EQ(FakeHci::sent.size(), 4u);
  EXPECT_EQ(opcode(FakeHci::sent[0]), Advertiser::kReset);
  EXPECT_EQ(opcode(FakeHci::sent[1]), Advertiser::kSetParameters);
  EXPECT_EQ(advertiser.state(), State::Advertising);
}

TEST_F(BleAdvertiserTest, ACopyGoesOnByItself) {
  advertiser.start(Bytes{2u, 1u, 6u});
  advertiser.update(now);
  {
    auto copy = advertiser;
    advertiser = Advertiser{kController};
    std::swap(copy, advertiser);
  }
  FakeHci::sent.clear();
  FakeHci::events.push_back(complete(Advertiser::kReset));
  answer_all();
  EXPECT_EQ(FakeHci::sent.size(), 4u);
  EXPECT_EQ(advertiser.state(), State::Advertising);
}

TEST_F(BleAdvertiserTest, ReplacesTheDataWhileItAdvertises) {
  advertise();
  advertiser.set_data(Bytes{9u});
  advertiser.set_data(Bytes{7u, 8u});
  answer_all();
  ASSERT_EQ(FakeHci::sent.size(), 1u);
  EXPECT_EQ(opcode(FakeHci::sent[0]), Advertiser::kSetData);
  EXPECT_EQ(FakeHci::sent[0][3], 2u);
  EXPECT_EQ(FakeHci::sent[0][4], 7u);
  // Nothing is left of the longer data before it.
  EXPECT_TRUE(std::all_of(FakeHci::sent[0].begin() + 6, FakeHci::sent[0].end(), [](auto byte) {
    return byte == 0u;
  }));
}

TEST_F(BleAdvertiserTest, IgnoresOtherEventsAndAcceptsCommandStatus) {
  advertiser.start(Bytes{});
  advertiser.update(now);
  FakeHci::events.push_back({0x3eu, 4u, 0u, 0u, 0u, 0u});
  FakeHci::events.push_back(complete(Advertiser::kSetEnable));
  advertiser.update(now);
  EXPECT_EQ(FakeHci::sent.size(), 1u);
  FakeHci::events.push_back({0x0fu, 4u, 0u, 1u, 0x03u, 0x0cu});
  advertiser.update(now);
  EXPECT_EQ(FakeHci::sent.size(), 2u);
}

TEST_F(BleAdvertiserTest, FailsOnAnErrorSilenceOrABrokenTransport) {
  advertiser.start(Bytes{});
  advertiser.update(now);
  FakeHci::events.push_back(complete(Advertiser::kReset, 0x0cu));
  advertiser.update(now);
  EXPECT_EQ(advertiser.state(), State::Failed);
  EXPECT_EQ(advertiser.error(), AdvertiserError::Refused);

  advertiser.start(Bytes{});
  advertiser.update(now);
  advertiser.update(now + Advertiser::kAnswerTimeoutUs);
  EXPECT_EQ(advertiser.error(), AdvertiserError::NoAnswer);

  FakeHci::broken = true;
  advertiser.start(Bytes{});
  advertiser.update(now);
  EXPECT_EQ(advertiser.state(), State::Failed);
  EXPECT_EQ(advertiser.error(), AdvertiserError::Transport);
}

TEST_F(BleAdvertiserTest, TriesAgainWhileTheControllerIsBusy) {
  FakeHci::busy = 2;
  advertise();

  FakeHci::busy = 1;
  advertiser.set_data(Bytes{9u});
  advertiser.update(now);
  EXPECT_TRUE(FakeHci::sent.empty());
  answer_all();
  ASSERT_EQ(FakeHci::sent.size(), 1u);
  EXPECT_EQ(opcode(FakeHci::sent[0]), Advertiser::kSetData);
  EXPECT_EQ(advertiser.state(), State::Advertising);

  FakeHci::busy = 100;
  advertiser.set_data(Bytes{8u});
  advertiser.update(now);
  advertiser.update(now + Advertiser::kAnswerTimeoutUs);
  EXPECT_EQ(advertiser.state(), State::Failed);
  EXPECT_EQ(advertiser.error(), AdvertiserError::Transport);
}

TEST(BleAdvertisingDataTest, BuildsFieldsAndKeepsWithinThirtyOneBytes) {
  auto data = AdvertisingData{};
  ASSERT_TRUE(data.add_flags());
  ASSERT_TRUE(data.add_name("ab"));
  ASSERT_TRUE(data.add_manufacturer_data(0x1234u, Bytes{9u}));
  const auto bytes = data.bytes();
  EXPECT_EQ((Bytes{bytes.begin(), bytes.end()}), (Bytes{2u, 1u, 6u, 3u, 9u, 'a', 'b', 4u, 0xffu, 0x34u, 0x12u, 9u}));
  EXPECT_FALSE(data.add_name("twenty characters..."));
  EXPECT_FALSE(data.add_manufacturer_data(1u, Bytes(40u)));
  EXPECT_EQ(data.bytes().size(), 12u);
  EXPECT_TRUE(data.add(0x16u, Bytes(17u)));
  EXPECT_EQ(data.bytes().size(), AdvertisingData::kCapacity);
  EXPECT_FALSE(data.add(0x16u, Bytes{}));
}
