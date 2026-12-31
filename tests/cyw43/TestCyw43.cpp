#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "cyw43/Cyw43.hpp"

using wifi::Security;

TEST(Cyw43Test, SecurityFromTheDriversFlags) {
  using cyw43::security_from_flags;
  static_assert(security_from_flags(0u) == Security::Open);
  static_assert(security_from_flags(1u) == Security::Wep);
  static_assert(security_from_flags(3u) == Security::Wpa);
  static_assert(security_from_flags(5u) == Security::Wpa2);
  static_assert(security_from_flags(7u) == Security::WpaWpa2);
}

TEST(Cyw43Test, SecurityFromTheBeacon) {
  using cyw43::security_of;
  constexpr auto beacon = [](std::uint8_t way) {
    return std::array<std::uint8_t, 20>{48u, 18u, 1u,   0u, 0u, 15u, 172u, 4u,  1u,   0u,
                                        0u,  15u, 172u, 4u, 1u, 0u,  0u,   15u, 172u, way};
  };
  static_assert(security_of(5u, beacon(8u)) == Security::Wpa3);
  static_assert(security_of(5u, beacon(1u)) == Security::Other);
  static_assert(security_of(5u, {}) == Security::Wpa2);
  static_assert(security_of(7u, beacon(1u)) == Security::Other);  // a password is no use with its WPA either
  static_assert(security_of(7u, beacon(2u)) == Security::WpaWpa2);
  static_assert(security_of(7u, beacon(8u)) == Security::Wpa3);  // not allowed next to WPA, but the stronger one
  static_assert(security_of(7u, {}) == Security::WpaWpa2);
  static_assert(security_of(0u, beacon(8u)) == Security::Open);
}
