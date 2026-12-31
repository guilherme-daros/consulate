#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string_view>

#include "rp2040/wifi/Cyw43.hpp"
#include "rp2040/wifi/ScanResults.hpp"

namespace {

using rp2040::wifi::Network;
using rp2040::wifi::ScanResults;
using rp2040::wifi::Security;

constexpr Network network(std::uint8_t id, std::int16_t rssi, std::string_view ssid = "net") {
  auto n = Network{};
  std::ranges::copy(ssid, n.ssid_chars.begin());
  n.ssid_length = static_cast<std::uint8_t>(ssid.size());
  n.bssid[5] = id;
  n.rssi = rssi;
  return n;
}

}  // namespace

TEST(Rp2040WifiScanTest, StrongestFirst) {
  auto results = ScanResults{};
  results.add(network(1u, -70));
  results.add(network(2u, -40));
  results.add(network(3u, -55));
  ASSERT_EQ(results.networks().size(), 3u);
  EXPECT_EQ(results.networks()[0].rssi, -40);
  EXPECT_EQ(results.networks()[1].rssi, -55);
  EXPECT_EQ(results.networks()[2].rssi, -70);
}

TEST(Rp2040WifiScanTest, AnAccessPointHeardAgainKeepsItsBestSignal) {
  auto results = ScanResults{};
  results.add(network(1u, -70));
  results.add(network(2u, -60));
  results.add(network(1u, -50));
  results.add(network(1u, -80));
  ASSERT_EQ(results.networks().size(), 2u);
  EXPECT_EQ(results.networks()[0].bssid[5], 1u);
  EXPECT_EQ(results.networks()[0].rssi, -50);
}

TEST(Rp2040WifiScanTest, ANameIsNotLostToAFrameThatHidesIt) {
  for (const auto hidden_rssi : {std::int16_t{-80}, std::int16_t{-40}}) {
    auto results = ScanResults{};
    results.add(network(1u, -60, "home"));
    results.add(network(1u, hidden_rssi, ""));
    ASSERT_EQ(results.networks().size(), 1u);
    EXPECT_EQ(results.networks()[0].ssid(), "home");

    results.clear();
    results.add(network(1u, hidden_rssi, ""));
    results.add(network(1u, -60, "home"));
    ASSERT_EQ(results.networks().size(), 1u);
    EXPECT_EQ(results.networks()[0].ssid(), "home");
    EXPECT_EQ(results.networks()[0].rssi, std::max<std::int16_t>(hidden_rssi, -60));
  }
}

TEST(Rp2040WifiScanTest, AFullListDropsTheWeakest) {
  auto results = ScanResults{};
  for (auto i = 0u; i < ScanResults::kCapacity; ++i) {
    results.add(network(static_cast<std::uint8_t>(i), static_cast<std::int16_t>(-40 - static_cast<int>(i))));
  }
  EXPECT_FALSE(results.truncated());
  results.add(network(100u, -90));
  EXPECT_TRUE(results.truncated());
  EXPECT_EQ(results.networks().back().rssi, -71);
  results.add(network(101u, -30));
  EXPECT_EQ(results.networks().size(), ScanResults::kCapacity);
  EXPECT_EQ(results.networks().front().bssid[5], 101u);
  EXPECT_EQ(results.networks().back().rssi, -70);
  results.clear();
  EXPECT_TRUE(results.networks().empty());
  EXPECT_FALSE(results.truncated());
}

TEST(Rp2040WifiScanTest, NamesCannotSendEscapeSequences) {
  EXPECT_EQ(rp2040::wifi::printable_ssid(network(1u, 0, "a\x1b[2J\xc3\xa9~ b").ssid()).view(), "a.[2J..~ b");
  constexpr auto kLongest = std::string_view{"0123456789abcdef0123456789abcdef"};
  EXPECT_EQ(rp2040::wifi::printable_ssid(network(1u, 0, kLongest).ssid()).view(), kLongest);
}

TEST(Rp2040WifiScanTest, SecurityFromTheDriversFlags) {
  using rp2040::wifi::security_from_flags;
  static_assert(security_from_flags(0u) == Security::Open);
  static_assert(security_from_flags(1u) == Security::Wep);
  static_assert(security_from_flags(3u) == Security::Wpa);
  static_assert(security_from_flags(5u) == Security::Wpa2);
  static_assert(security_from_flags(7u) == Security::WpaWpa2);
}
