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

// Two pages of one flash sector, each with a CRC32 of what is before it:
//   magic u32 | name size u8, with the highest bit set for WPA3 | password size u8 | name (32) | password (63) | CRC32
//   magic u32 | size u8 | address of the update server (127) | CRC32
// Versions before WPA3 find no network in a page that has that bit, and stay off it.
template <typename Flash>
class SavedNetwork {
 public:
  static constexpr std::uint32_t kOffset = rp2040::boot::kSpareOffset;
  static constexpr std::size_t kMaxServer = 127u;

  explicit SavedNetwork(Flash& flash) noexcept : flash_{flash} {}

  [[nodiscard]] std::optional<NetworkCredentials> load() const noexcept {
    const auto stored = flash_.read_view(kOffset, kCrcAt + 4u);
    const auto name_size = static_cast<std::size_t>(stored[4] & ~kWpa3);
    if (!is_whole(stored, kMagic) || name_size > NetworkCredentials::kMaxName ||
        stored[5] > NetworkCredentials::kMaxPassword) {
      return std::nullopt;
    }
    const auto* const text = reinterpret_cast<const char*>(stored.data());
    return NetworkCredentials::from({text + kNameAt, name_size}, {text + kPasswordAt, stored[5]},
                                    (stored[4] & kWpa3) != 0u ? wifi::Protection::Wpa3 : wifi::Protection::Wpa2);
  }

  // Writes only what is not there yet. False if the flash did not take it.
  [[nodiscard]] bool save(const NetworkCredentials& network) noexcept {
    auto page = Page{};
    page[4] = static_cast<std::uint8_t>(network.name().size() |
                                        (network.protection() == wifi::Protection::Wpa3 ? kWpa3 : 0u));
    page[5] = static_cast<std::uint8_t>(network.password().size());
    std::ranges::copy(network.name(), page.begin() + kNameAt);
    std::ranges::copy(network.password(), page.begin() + kPasswordAt);
    seal(page, kMagic, kCrcAt);
    return write(0u, page);
  }
  // The server stays.
  [[nodiscard]] bool forget() noexcept { return write(0u, blank()); }

  // In flash, until the next change here. Empty if there is none.
  [[nodiscard]] std::string_view server() const noexcept {
    const auto stored = flash_.read_view(kOffset + kPageSize, kServerCrcAt + 4u);
    if (!is_whole(stored, kServerMagic) || stored[4] > kMaxServer) {
      return {};
    }
    return {reinterpret_cast<const char*>(stored.data()) + kServerAt, stored[4]};
  }
  // As save(). An empty one takes it out.
  [[nodiscard]] bool save_server(std::string_view server) noexcept {
    if (server.size() > kMaxServer) {
      return false;
    }
    auto page = blank();
    if (!server.empty()) {
      page.fill(0u);
      page[4] = static_cast<std::uint8_t>(server.size());
      std::ranges::copy(server, page.begin() + kServerAt);
      seal(page, kServerMagic, kServerCrcAt);
    }
    return write(1u, page);
  }

 private:
  static constexpr std::size_t kPageSize = rp2040::hal::kFlashPageSize;
  using Page = std::array<std::uint8_t, kPageSize>;

  static constexpr std::uint32_t kMagic = 0x4946'4957u;  // "WIFI"
  static constexpr std::uint8_t kWpa3 = 0x80u;
  static constexpr std::size_t kNameAt = 6u;
  static constexpr std::size_t kPasswordAt = kNameAt + NetworkCredentials::kMaxName;
  static constexpr std::size_t kCrcAt = kPasswordAt + NetworkCredentials::kMaxPassword;
  static constexpr std::uint32_t kServerMagic = 0x5652'4553u;  // "SERV"
  static constexpr std::size_t kServerAt = 5u;
  static constexpr std::size_t kServerCrcAt = kServerAt + kMaxServer;

  [[nodiscard]] static Page blank() noexcept {
    auto page = Page{};
    page.fill(0xffu);
    return page;
  }
  static void seal(Page& page, std::uint32_t magic, std::size_t crc_at) noexcept {
    rp2040::boot::write_u32_le(&page[0], magic);
    rp2040::boot::write_u32_le(&page[crc_at], rp2040::boot::crc32(std::span{page}.first(crc_at)));
  }
  [[nodiscard]] static bool is_whole(std::span<const std::uint8_t> stored, std::uint32_t magic) noexcept {
    const auto data = stored.first(stored.size() - 4u);
    return rp2040::boot::read_u32_le(&stored[0]) == magic &&
           rp2040::boot::read_u32_le(&stored[data.size()]) == rp2040::boot::crc32(data);
  }

  // The sector can only be erased as a whole, so the other page is written again. Without power in between both are
  // lost.
  [[nodiscard]] bool write(std::size_t at, const Page& page) noexcept {
    auto pages = std::array<std::uint8_t, 2u * kPageSize>{};
    std::ranges::copy(flash_.read_view(kOffset, pages.size()), pages.begin());
    const auto place = std::span{pages}.subspan(at * kPageSize, kPageSize);
    if (std::ranges::equal(place, page)) {
      return true;
    }
    std::ranges::copy(page, place.begin());
    if (!flash_.erase(kOffset, rp2040::hal::kFlashSectorSize)) {
      return false;
    }
    const auto is_blank = std::ranges::all_of(pages, [](std::uint8_t byte) {
      return byte == 0xffu;
    });
    return (is_blank || flash_.program(kOffset, pages).has_value()) &&
           std::ranges::equal(flash_.read_view(kOffset, pages.size()), pages);
  }

  Flash& flash_;
};

}  // namespace demo

#endif
