#ifndef CONSULATE_WIFI_SCAN_RESULTS_HPP
#define CONSULATE_WIFI_SCAN_RESULTS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "wifi/Radio.hpp"

// What a Wi-Fi scan found.

namespace wifi {

enum class Security : std::uint8_t {
  Open,
  Wep,
  Wpa,
  WpaWpa2,  // either
  Wpa2,
  Wpa2Wpa3,  // either
  Wpa3,
  Other,  // nothing that StationRadio::join() can do, such as a user name and a password
};

[[nodiscard]] constexpr const char* name(Security security) noexcept {
  switch (security) {
    case Security::Open:
      return "open";
    case Security::Wep:
      return "WEP";
    case Security::Wpa:
      return "WPA";
    case Security::WpaWpa2:
      return "WPA/WPA2";
    case Security::Wpa2:
      return "WPA2";
    case Security::Wpa2Wpa3:
      return "WPA2/3";
    case Security::Wpa3:
      return "WPA3";
    case Security::Other:
      return "other";
  }
  return "unknown";
}

// Whether a network can be joined with what StationRadio::join() takes.
[[nodiscard]] constexpr bool can_join(Security security) noexcept {
  return security != Security::Wep && security != Security::Wpa && security != Security::Other;
}

struct Network {
  std::array<char, kMaxSsidLength> ssid_chars{};
  std::uint8_t ssid_length = 0u;  // 0: the network hides its name
  std::array<std::uint8_t, 6> bssid{};
  std::uint8_t channel = 0u;
  std::int16_t rssi = 0;  // dBm
  Security security = Security::Open;

  // Any bytes the access point likes: use printable_ssid() for a terminal.
  [[nodiscard]] constexpr std::string_view ssid() const noexcept { return {ssid_chars.data(), ssid_length}; }
};

struct PrintableSsid {
  std::array<char, kMaxSsidLength> chars{};
  std::uint8_t length = 0u;
  [[nodiscard]] constexpr std::string_view view() const noexcept { return {chars.data(), length}; }
};

// The name with everything but printable ASCII as dots, so that it cannot send escape sequences to a terminal.
[[nodiscard]] constexpr PrintableSsid printable_ssid(std::string_view ssid) noexcept {
  auto out = PrintableSsid{};
  for (const auto ch : ssid.substr(0u, kMaxSsidLength)) {
    out.chars[out.length++] = ch >= ' ' && ch <= '~' ? ch : '.';
  }
  return out;
}

// Up to kCapacity access points, strongest first. One that is heard again keeps its best signal; when the list is full
// the weakest makes room.
class ScanResults {
 public:
  static constexpr std::size_t kCapacity = 32u;

  constexpr void add(Network network) noexcept {
    const auto end = items_.begin() + static_cast<std::ptrdiff_t>(count_);
    const auto known = std::find_if(items_.begin(), end, [&](const auto& n) {
      return n.bssid == network.bssid;
    });
    if (known != end) {
      if (network.ssid_length == 0u || known->rssi >= network.rssi) {
        // Beacons may hide a name that a probe response tells.
        if (known->ssid_length == 0u) {
          known->ssid_chars = network.ssid_chars;
          known->ssid_length = network.ssid_length;
        }
        if (known->rssi >= network.rssi) {
          return;
        }
        network.ssid_chars = known->ssid_chars;
        network.ssid_length = known->ssid_length;
      }
      std::move(known + 1, end, known);
      --count_;
    } else if (count_ == kCapacity) {
      truncated_ = true;
      if (items_.back().rssi >= network.rssi) {
        return;
      }
      --count_;
    }
    auto at = count_++;
    for (; at > 0u && items_[at - 1u].rssi < network.rssi; --at) {
      items_[at] = items_[at - 1u];
    }
    items_[at] = network;
  }

  constexpr void clear() noexcept {
    count_ = 0u;
    truncated_ = false;
  }

  [[nodiscard]] constexpr std::span<const Network> networks() const noexcept { return {items_.data(), count_}; }
  // What to join the network of this name with: WPA2 where there is a choice, as that is known to work, and WPA3 if any
  // of its access points takes nothing else, as the others may be a stranger's. A stranger's WPA3 one then keeps the
  // network from being joined, which is the lesser harm. Nobody vouches for a scan, so whoever needs WPA3 for certain
  // has to ask for it.
  [[nodiscard]] constexpr Protection protection_for(std::string_view ssid) const noexcept {
    return std::ranges::any_of(networks(),
                               [&](const Network& network) {
                                 return network.ssid() == ssid && network.security == Security::Wpa3;
                               })
               ? Protection::Wpa3
               : Protection::Wpa2;
  }
  // More access points were heard than fit.
  [[nodiscard]] constexpr bool truncated() const noexcept { return truncated_; }

 private:
  std::array<Network, kCapacity> items_{};
  std::size_t count_{0u};
  bool truncated_{false};
};

}  // namespace wifi

#endif
