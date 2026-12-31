#ifndef CONSULATE_WIFI_RSN_HPP
#define CONSULATE_WIFI_RSN_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "wifi/Radio.hpp"
#include "wifi/ScanResults.hpp"

// What an access point says about its security in a beacon: the RSN element of IEEE 802.11 (9.4.2.24). For radios
// whose driver only says that there is one.

namespace wifi {

// `elements` are the beacon's, one after the other, as they came from the air. Wpa2, Wpa2Wpa3, Wpa3 or Other, and
// nothing if there is no RSN element or it is damaged.
[[nodiscard]] constexpr std::optional<Security> security_from_elements(
    std::span<const std::uint8_t> elements) noexcept {
  constexpr auto kRsn = std::uint8_t{48u};
  constexpr auto kSuiteSize = std::size_t{4u};
  constexpr auto kOwner = std::array<std::uint8_t, 3>{0x00u, 0x0fu, 0xacu};  // of the suites that the standard names

  while (elements.size() >= 2u && elements.size() - 2u >= elements[1]) {
    auto rest = elements.subspan(2u, elements[1]);
    if (elements[0] != kRsn) {
      elements = elements.subspan(2u + rest.size());
      continue;
    }
    // Version, the cipher for broadcasts, a list of ciphers, a list of ways to prove who one is. It may end after any
    // of them, and without the last list it means a server that knows the users.
    if (rest.size() == 2u || rest.size() == 6u) {
      return Security::Other;
    }
    if (rest.size() < 8u) {
      return std::nullopt;
    }
    rest = rest.subspan(6u);
    const auto ciphers = static_cast<std::size_t>(rest[0] | (rest[1] << 8u)) * kSuiteSize;
    if (rest.size() == 2u + ciphers) {
      return Security::Other;
    }
    if (rest.size() < 2u + ciphers + 2u) {
      return std::nullopt;
    }
    rest = rest.subspan(2u + ciphers);
    const auto ways = static_cast<std::size_t>(rest[0] | (rest[1] << 8u));
    rest = rest.subspan(2u);
    if (rest.size() < ways * kSuiteSize) {
      return std::nullopt;
    }
    auto wpa2 = false;
    auto wpa3 = false;
    for (auto way = std::size_t{0u}; way < ways; ++way) {
      const auto suite = rest.subspan(way * kSuiteSize, kSuiteSize);
      if (std::ranges::equal(suite.first(3u), kOwner)) {
        wpa2 = wpa2 || suite[3] == 2u;  // a shared key. There is one with SHA-256 too (6), which radios may not know
        wpa3 = wpa3 || suite[3] == 8u;  // SAE
      }
    }
    if (wpa2) {
      return wpa3 ? Security::Wpa2Wpa3 : Security::Wpa2;
    }
    return wpa3 ? Security::Wpa3 : Security::Other;
  }
  return std::nullopt;
}

}  // namespace wifi

#endif
