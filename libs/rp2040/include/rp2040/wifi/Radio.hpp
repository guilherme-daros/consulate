#ifndef CONSULATE_RP2040_WIFI_RADIO_HPP
#define CONSULATE_RP2040_WIFI_RADIO_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

// What programs and wifi/Station.hpp know of a Wi-Fi radio, whichever chip it is. wifi/Cyw43.hpp is one.

namespace rp2040::wifi {

enum class Error : std::uint8_t {
  InvalidArg,
  NotStarted,
  NoResponse,  // the radio does not answer, or it did not take its firmware
  Timeout,     // the firmware did not answer a request, or a scan did not end
  Busy,        // a scan is running
};

[[nodiscard]] constexpr const char* name(Error err) noexcept {
  switch (err) {
    case Error::InvalidArg:
      return "InvalidArg";
    case Error::NotStarted:
      return "NotStarted";
    case Error::NoResponse:
      return "NoResponse";
    case Error::Timeout:
      return "Timeout";
    case Error::Busy:
      return "Busy";
  }
  return "Unknown";
}

// Two capital letters (ISO 3166-1): which channels may be used, and how. XX is what is allowed everywhere.
// The chip does not say if it knows a code.
struct Country {
  char first = 'X';
  char second = 'X';
};

enum class JoinStatus : std::uint8_t {
  Idle,     // not joined: never asked to, left, or the access point went away
  Joining,  // also while the chip tries to get back to a network it has lost
  Joined,
  NetworkNotFound,
  NoAnswer,       // the access point does not hear us: likely too far away, though a scan shows it
  WrongPassword,  // or another refusal while the keys were agreed on
  Failed,
};

[[nodiscard]] constexpr const char* name(JoinStatus status) noexcept {
  switch (status) {
    case JoinStatus::Idle:
      return "not joined";
    case JoinStatus::Joining:
      return "joining";
    case JoinStatus::Joined:
      return "joined";
    case JoinStatus::NetworkNotFound:
      return "network not found";
    case JoinStatus::NoAnswer:
      return "the access point does not answer, it may be too far away";
    case JoinStatus::WrongPassword:
      return "wrong password";
    case JoinStatus::Failed:
      return "failed";
  }
  return "unknown";
}

inline constexpr std::size_t kMinPasswordLength = 8u;
inline constexpr std::size_t kMaxPasswordLength = 64u;  // 63 characters, or a key as 64 hexadecimal digits

inline constexpr std::size_t kMaxSsidLength = 32u;

// What Station asks of a radio. All of it returns without waiting for the network.
template <typename T>
concept StationRadio = requires(std::string_view text) {
  { T::join(text, text) } noexcept -> std::same_as<std::expected<void, Error>>;  // the network's name, its password
  { T::leave() } noexcept;
  { T::join_status() } noexcept -> std::same_as<JoinStatus>;
};

}  // namespace rp2040::wifi

#endif
