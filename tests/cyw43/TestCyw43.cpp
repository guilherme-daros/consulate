#include <gtest/gtest.h>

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
