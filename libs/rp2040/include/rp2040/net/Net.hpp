#ifndef CONSULATE_RP2040_NET_NET_HPP
#define CONSULATE_RP2040_NET_NET_HPP

#include <array>
#include <cstdint>
#include <expected>
#include <optional>

#include "rp2040/wifi/Cyw43.hpp"

// IPv4 over the Pico W's wireless chip, by the upstream lwIP (libs/rp2040/net/). Link rp2040_net to use it. It gets an
// address by DHCP and answers pings; there are no sockets yet, but a program can use lwIP's own raw API.
//
//   Cyw43::start(); Cyw43::enable_station(); Net::start("my-pico");
//   while (true) {
//     station.update(timer.now_us());  // wifi/Station.hpp: joins, and joins again
//     Net::poll();
//     if (const auto config = Net::config()) { ... }
//   }
//
// Everything runs inside poll(): lwIP must only be called from the same loop, never from an interrupt handler.

namespace rp2040::net {

struct Ipv4Address {
  std::array<std::uint8_t, 4> octets{};
  friend constexpr bool operator==(const Ipv4Address&, const Ipv4Address&) = default;
};

struct Ipv4Config {
  Ipv4Address address{};
  Ipv4Address netmask{};
  Ipv4Address gateway{};
  Ipv4Address dns{};  // 0.0.0.0 if the network names none
  friend constexpr bool operator==(const Ipv4Config&, const Ipv4Config&) = default;
};

struct NetCounters {
  std::uint32_t received{0u};
  std::uint32_t sent{0u};
  std::uint32_t dropped{0u};  // received with no room for them, or not taken by the chip
};

struct Net {
  // Once, after Cyw43::enable_station(); does nothing after that. `hostname` is what the network's router shows. It
  // must end in a zero and outlive the program.
  [[nodiscard]] static std::expected<void, wifi::Cyw43Error> start(const char* hostname) noexcept;

  // Moves frames and runs lwIP's timers. Call it from the main loop as often as possible; it calls Cyw43::poll().
  static void poll() noexcept;

  // Nothing until the network has given an address, and again once it is left.
  [[nodiscard]] static std::optional<Ipv4Config> config() noexcept;

  [[nodiscard]] static NetCounters counters() noexcept;
};

}  // namespace rp2040::net

#endif
