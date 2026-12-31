#ifndef CONSULATE_DEMO_OTA_WIFI_SAVED_NETWORK_HPP
#define CONSULATE_DEMO_OTA_WIFI_SAVED_NETWORK_HPP

// The name and password of a Wi-Fi network, in the flash between the slot table and slot A, where an update of either
// slot leaves them alone. NOT ENCRYPTED: whoever has the board can read the password.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Layout.hpp"
#include "rp2040/hal/Flash.hpp"
#include "wifi/Radio.hpp"

namespace demo {

class NetworkCredentials {
 public:
  static constexpr std::size_t kMaxName = 32u;
  static constexpr std::size_t kMaxPassword = 63u;

  // Nothing if one of them is too long, or there is no name.
  [[nodiscard]] static std::optional<NetworkCredentials> from(
      std::string_view name, std::string_view password, wifi::Protection protection = wifi::Protection::Wpa2) noexcept {
    if (name.empty() || name.size() > kMaxName || password.size() > kMaxPassword) {
      return std::nullopt;
    }
    auto out = NetworkCredentials{};
    std::ranges::copy(name, out.name_.begin());
    std::ranges::copy(password, out.password_.begin());
    out.name_size_ = name.size();
    out.password_size_ = password.size();
    out.protection_ = protection;
    return out;
  }

  [[nodiscard]] std::string_view name() const noexcept { return {name_.data(), name_size_}; }
  [[nodiscard]] std::string_view password() const noexcept { return {password_.data(), password_size_}; }
  [[nodiscard]] wifi::Protection protection() const noexcept { return protection_; }

 private:
  std::array<char, kMaxName> name_{};
  std::array<char, kMaxPassword> password_{};
  std::size_t name_size_{0u};
  std::size_t password_size_{0u};
  wifi::Protection protection_{wifi::Protection::Wpa2};
};

// One flash page: magic u32 | name size u8, with the highest bit set for WPA3 | password size u8 | name (32) | password
// (63) | CRC32 of all before it. Versions before WPA3 find no network in one that has that bit, and stay off it.
template <typename Flash>
class SavedNetwork {
 public:
  static constexpr std::uint32_t kOffset = rp2040::boot::kSpareOffset;

  explicit SavedNetwork(Flash& flash) noexcept : flash_{flash} {}

  [[nodiscard]] std::optional<NetworkCredentials> load() const noexcept {
    const auto stored = flash_.read_view(kOffset, kCrcAt + 4u);
    const auto name_size = static_cast<std::size_t>(stored[4] & ~kWpa3);
    if (rp2040::boot::read_u32_le(&stored[0]) != kMagic ||
        rp2040::boot::read_u32_le(&stored[kCrcAt]) != rp2040::boot::crc32(stored.first(kCrcAt)) ||
        name_size > NetworkCredentials::kMaxName || stored[5] > NetworkCredentials::kMaxPassword) {
      return std::nullopt;
    }
    const auto* const text = reinterpret_cast<const char*>(stored.data());
    return NetworkCredentials::from({text + kNameAt, name_size}, {text + kPasswordAt, stored[5]},
                                    (stored[4] & kWpa3) != 0u ? wifi::Protection::Wpa3 : wifi::Protection::Wpa2);
  }

  // Writes only what is not there yet. False if the flash did not take it.
  [[nodiscard]] bool save(const NetworkCredentials& network) noexcept {
    auto page = std::array<std::uint8_t, rp2040::hal::kFlashPageSize>{};
    rp2040::boot::write_u32_le(&page[0], kMagic);
    page[4] = static_cast<std::uint8_t>(network.name().size() |
                                        (network.protection() == wifi::Protection::Wpa3 ? kWpa3 : 0u));
    page[5] = static_cast<std::uint8_t>(network.password().size());
    std::ranges::copy(network.name(), page.begin() + kNameAt);
    std::ranges::copy(network.password(), page.begin() + kPasswordAt);
    rp2040::boot::write_u32_le(&page[kCrcAt], rp2040::boot::crc32(std::span{page}.first(kCrcAt)));
    return holds(page) || (forget() && flash_.program(kOffset, page).has_value() && holds(page));
  }

  [[nodiscard]] bool forget() noexcept { return flash_.erase(kOffset, rp2040::hal::kFlashSectorSize).has_value(); }

 private:
  static constexpr std::uint32_t kMagic = 0x4946'4957u;  // "WIFI"
  static constexpr std::uint8_t kWpa3 = 0x80u;
  static constexpr std::size_t kNameAt = 6u;
  static constexpr std::size_t kPasswordAt = kNameAt + NetworkCredentials::kMaxName;
  static constexpr std::uint32_t kCrcAt = kPasswordAt + NetworkCredentials::kMaxPassword;

  [[nodiscard]] bool holds(std::span<const std::uint8_t> page) const noexcept {
    return std::ranges::equal(flash_.read_view(kOffset, static_cast<std::uint32_t>(page.size())), page);
  }

  Flash& flash_;
};

}  // namespace demo

#endif
