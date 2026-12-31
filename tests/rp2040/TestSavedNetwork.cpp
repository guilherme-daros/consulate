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

TEST(SavedNetworkTest, KeepsHowToJoin) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  const auto name = std::string(32u, 'n');
  ASSERT_TRUE(saved.save(NetworkCredentials::from(name, "password", wifi::Protection::Wpa3).value()));
  EXPECT_EQ(saved.load().value().protection(), wifi::Protection::Wpa3);
  EXPECT_EQ(saved.load().value().name(), name);
  EXPECT_EQ(flash.read_view(Saved::kOffset, 5u)[4], 0x80u | 32u);  // too long for the versions before
  ASSERT_TRUE(saved.save(network(name, "password")));              // not the same as before
  EXPECT_EQ(saved.load().value().protection(), wifi::Protection::Wpa2);
}

// So that an update does not lose the network of a board: this is what the versions before WPA3 wrote.
TEST(SavedNetworkTest, ReadsWhatEarlierVersionsSaved) {
  auto page = std::array<std::uint8_t, rp2040::hal::kFlashPageSize>{'W', 'I', 'F', 'I', 4u, 8u, 'H', 'o', 'm', 'e'};
  std::ranges::copy(std::string_view{"password"}, page.begin() + 38);
  rp2040::boot::write_u32_le(&page[101], rp2040::boot::crc32(std::span{page}.first(101u)));
  auto flash = TestFlash{};
  ASSERT_TRUE(flash.program(Saved::kOffset, page));
  const auto loaded = Saved{flash}.load().value();
  EXPECT_EQ(loaded.name(), "Home");
  EXPECT_EQ(loaded.password(), "password");
  EXPECT_EQ(loaded.protection(), wifi::Protection::Wpa2);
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

TEST(SavedNetworkTest, KeepsTheServerNextToTheNetwork) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  EXPECT_EQ(saved.server(), "");
  const auto longest = std::string(Saved::kMaxServer, 'u');
  ASSERT_TRUE(saved.save_server(longest));
  EXPECT_EQ(saved.server(), longest);
  EXPECT_FALSE(saved.load());

  ASSERT_TRUE(saved.save(network("Home", "password")));
  ASSERT_TRUE(saved.save_server("http://10.0.0.1/a"));
  EXPECT_EQ(saved.server(), "http://10.0.0.1/a");
  EXPECT_EQ(saved.load().value().name(), "Home");
  const auto erased = flash.erase_count();
  ASSERT_TRUE(saved.save_server("http://10.0.0.1/a"));
  EXPECT_EQ(flash.erase_count(), erased);

  EXPECT_FALSE(saved.save_server(longest + "u"));
  ASSERT_TRUE(saved.forget());
  EXPECT_FALSE(saved.load());
  EXPECT_EQ(saved.server(), "http://10.0.0.1/a");

  ASSERT_TRUE(saved.save(network("Home", "password")));
  ASSERT_TRUE(saved.save_server(""));
  EXPECT_EQ(saved.server(), "");
  EXPECT_EQ(saved.load().value().name(), "Home");
}

TEST(SavedNetworkTest, ADamagedServerIsNotUsed) {
  auto flash = TestFlash{};
  auto saved = Saved{flash};
  ASSERT_TRUE(saved.save_server("http://10.0.0.1/a"));
  auto page = std::array<std::uint8_t, rp2040::hal::kFlashPageSize>{};
  page.fill(0xffu);
  page[20] = 0u;
  ASSERT_TRUE(flash.program(Saved::kOffset + rp2040::hal::kFlashPageSize, page));
  EXPECT_EQ(saved.server(), "");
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
