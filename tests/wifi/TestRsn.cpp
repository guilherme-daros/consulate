#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

#include "wifi/Rsn.hpp"

namespace {

using wifi::Security;
using wifi::security_from_elements;
using Bytes = std::vector<std::uint8_t>;

// A beacon's elements: its name, the RSN element with these ways to prove who one is, and something of a vendor's.
Bytes beacon(std::initializer_list<std::uint8_t> ways, std::uint8_t ciphers = 1u) {
  auto rsn = Bytes{1u, 0u, 0x00u, 0x0fu, 0xacu, 4u, ciphers, 0u};
  for (auto i = 0; i < ciphers; ++i) {
    rsn.insert(rsn.end(), {0x00u, 0x0fu, 0xacu, 4u});
  }
  rsn.insert(rsn.end(), {static_cast<std::uint8_t>(ways.size()), 0u});
  for (const auto way : ways) {
    rsn.insert(rsn.end(), {0x00u, 0x0fu, 0xacu, way});
  }
  rsn.insert(rsn.end(), {0xc0u, 0u});
  auto out = Bytes{0u, 4u, 'H', 'o', 'm', 'e', 48u, static_cast<std::uint8_t>(rsn.size())};
  out.insert(out.end(), rsn.begin(), rsn.end());
  out.insert(out.end(), {221u, 3u, 1u, 2u, 3u});
  return out;
}

}  // namespace

TEST(RsnTest, TellsWpa2FromWpa3) {
  EXPECT_EQ(security_from_elements(beacon({2u})), Security::Wpa2);
  EXPECT_EQ(security_from_elements(beacon({2u, 8u})), Security::Wpa2Wpa3);
  EXPECT_EQ(security_from_elements(beacon({8u, 6u})), Security::Wpa3);
  EXPECT_EQ(security_from_elements(beacon({8u})), Security::Wpa3);
  EXPECT_EQ(security_from_elements(beacon({8u}, 2u)), Security::Wpa3);
}

TEST(RsnTest, WhatWantsMoreThanAPasswordIsSomethingElse) {
  EXPECT_EQ(security_from_elements(beacon({1u})), Security::Other);   // a server that knows the users
  EXPECT_EQ(security_from_elements(beacon({18u})), Security::Other);  // encrypted, and open to all
  EXPECT_EQ(security_from_elements(beacon({6u})), Security::Other);   // a shared key, but not as WPA2 had it
  EXPECT_EQ(security_from_elements(beacon({})), Security::Other);
  auto of_a_vendor = beacon({8u});
  of_a_vendor[8 + 14] = 0x50u;
  EXPECT_EQ(security_from_elements(of_a_vendor), Security::Other);
}

TEST(RsnTest, WithoutTheElementThereIsNothingToSay) {
  EXPECT_EQ(security_from_elements({}), std::nullopt);
  EXPECT_EQ(security_from_elements(Bytes{0u, 4u, 'H', 'o', 'm', 'e'}), std::nullopt);
}

TEST(RsnTest, DamagedElementsAreNotReadPastTheirEnd) {
  const auto good = beacon({2u, 8u});
  const auto rsn_end = good.size() - 5u;
  for (auto size = std::size_t{0u}; size < rsn_end; ++size) {
    EXPECT_EQ(security_from_elements(Bytes{good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)}),
              std::nullopt)
        << size;
  }
  for (auto length = std::uint8_t{0u}; length < 22u; ++length) {  // up to the ways
    auto shorter = good;
    shorter[7] = length;
    const auto may_end_here = length == 2u || length == 6u || length == 12u;  // and then needs a server for the users
    EXPECT_EQ(security_from_elements(shorter), may_end_here ? std::optional{Security::Other} : std::nullopt)
        << int{length};
  }
  for (const auto count : {8u + 6u, 8u + 7u, 8u + 12u, 8u + 13u}) {
    auto many = good;
    many[count] = 0xffu;
    EXPECT_EQ(security_from_elements(many), std::nullopt) << count;
  }
}

TEST(RsnTest, SaysWhatCanBeJoined) {
  static_assert(can_join(Security::Open) && can_join(Security::WpaWpa2) && can_join(Security::Wpa2Wpa3));
  static_assert(!can_join(Security::Wep) && !can_join(Security::Wpa) && !can_join(Security::Other));
  static_assert(can_join(Security::Wpa2) && can_join(Security::Wpa3));
}
