#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>

#include "../../demo/ota_wifi/SavedNetwork.hpp"

namespace {

using demo::NetworkCredentials;
using TestFlash = rp2040::hal::SimulatedFlash<128u * 1024u>;
using Saved = demo::SavedNetwork<TestFlash>;

NetworkCredentials network(std::string_view name, std::string_view password) {
  return NetworkCredentials::from(name, password).value();
}

TEST(SavedNetworkTest, BlankFlashHoldsNone) {
  auto flash = TestFlash{};
  EXPECT_FALSE(Saved{flash}.load());
}

TEST(SavedNetworkTest, KeepsTheLongestAndAnOpenOne) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  const auto name = std::string(32u, 'n');
  const auto password = std::string(63u, 'p');
  ASSERT_TRUE(saved.save(network(name, password)));
  EXPECT_EQ(saved.load().value().name(), name);
  EXPECT_EQ(saved.load().value().password(), password);

  ASSERT_TRUE(saved.save(network("Cafe", "")));
  EXPECT_EQ(saved.load().value().name(), "Cafe");
  EXPECT_EQ(saved.load().value().password(), "");
}

TEST(SavedNetworkTest, RefusesWhatDoesNotFit) {
  EXPECT_FALSE(NetworkCredentials::from("", "password"));
  EXPECT_FALSE(NetworkCredentials::from(std::string(33u, 'n'), "password"));
  EXPECT_FALSE(NetworkCredentials::from("Home", std::string(64u, 'p')));
}

TEST(SavedNetworkTest, SavingTheSameAgainDoesNotWearTheFlash) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  ASSERT_TRUE(saved.save(network("Home", "password")));
  const auto erased = flash.erase_count();
  ASSERT_TRUE(saved.save(network("Home", "password")));
  EXPECT_EQ(flash.erase_count(), erased);
}

TEST(SavedNetworkTest, ForgetLeavesNothingBehind) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  ASSERT_TRUE(saved.save(network("Home", "password")));
  ASSERT_TRUE(saved.forget());
  EXPECT_FALSE(saved.load());
  for (const auto byte : flash.read_view(Saved::kOffset, rp2040::hal::kFlashSectorSize)) {
    ASSERT_EQ(byte, 0xFFu);
  }
}

TEST(SavedNetworkTest, DamagedDataIsNotUsed) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  ASSERT_TRUE(saved.save(network("Home", "password")));
  auto page = std::array<std::uint8_t, rp2040::hal::kFlashPageSize>{};
  page.fill(0xFFu);
  page[7] = 0u;  // clears a letter of the name
  ASSERT_TRUE(flash.program(Saved::kOffset, page));
  EXPECT_FALSE(saved.load());
}

TEST(SavedNetworkTest, StaysOutOfTheTableAndTheSlots) {
  EXPECT_GE(Saved::kOffset, rp2040::boot::kTableOffset + rp2040::boot::kTableSectors * rp2040::boot::kTableSectorSize);
  EXPECT_LE(Saved::kOffset + rp2040::hal::kFlashSectorSize, rp2040::boot::kFirstSlotOffset);
}

}  // namespace
