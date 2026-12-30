#ifndef CONSULATE_RP2040_WIFI_SCAN_RESULTS_HPP
#define CONSULATE_RP2040_WIFI_SCAN_RESULTS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// What a Wi-Fi scan found (Cyw43::start_scan).

namespace rp2040::wifi {

enum class Security : std::uint8_t {
  Open,
  Wep,
  Wpa,
  WpaWpa2,  // either
  Wpa2,     // or WPA3: the driver does not tell them apart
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
      return "WPA2/3";
  }
  return "unknown";
}

// From the driver's flags: 1 needs a key, 2 announces WPA, 4 announces WPA2 or later.
[[nodiscard]] constexpr Security security_from_flags(std::uint32_t flags) noexcept {
  switch (flags & 6u) {
    case 6u:
      return Security::WpaWpa2;
    case 4u:
      return Security::Wpa2;
    case 2u:
      return Security::Wpa;
    default:
      return (flags & 1u) != 0u ? Security::Wep : Security::Open;
  }
}

inline constexpr std::size_t kMaxSsidLength = 32u;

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
    const auto known = std::find_if(items_.begin(), end, [&](const auto& n) { return n.bssid == network.bssid; });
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
  // More access points were heard than fit.
  [[nodiscard]] constexpr bool truncated() const noexcept { return truncated_; }

 private:
  std::array<Network, kCapacity> items_{};
  std::size_t count_{0u};
  bool truncated_{false};
};

}  // namespace rp2040::wifi

#endif
