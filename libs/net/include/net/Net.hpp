#ifndef CONSULATE_NET_NET_HPP
#define CONSULATE_NET_NET_HPP

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

#include "net/Link.hpp"

// IPv4 over a net::Link, by the upstream lwIP (cmake/lwip.cmake). Link its library to use it, and the library of the
// interface. It gets an address by DHCP, answers pings and looks names up. net/Sockets.hpp has TCP and UDP.
//
//   Net::start(link, "my-board");  // the link is of the radio's library, once the radio runs
//   while (true) {
//     station.update(timer.now_us());  // wifi/Station.hpp: joins, and joins again
//     Net::poll();
//     if (const auto config = Net::config()) { ... }
//   }
//
// Everything runs inside poll(): lwIP must only be called from the same loop, never from an interrupt handler.

namespace net {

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

enum class NetError : std::uint8_t {
  NoInterface,  // the interface does not run
  NotReady,     // no address yet
  InvalidArg,
  Busy,  // the socket is in use, or so is the port
  NoMemory,
  NotFound,  // no such name, or no answer about it
  Refused,   // nobody listens there
  NoAnswer,
  Lost,  // the other side ended the connection abruptly, or stopped answering
};

[[nodiscard]] constexpr const char* name(NetError error) noexcept {
  switch (error) {
    case NetError::NoInterface:
      return "the network interface does not run";
    case NetError::NotReady:
      return "no address yet";
    case NetError::InvalidArg:
      return "invalid argument";
    case NetError::Busy:
      return "busy";
    case NetError::NoMemory:
      return "out of memory";
    case NetError::NotFound:
      return "name not found";
    case NetError::Refused:
      return "connection refused";
    case NetError::NoAnswer:
      return "no answer";
    case NetError::Lost:
      return "connection lost";
  }
  return "unknown";
}

struct Net {
  // Once the interface runs; does nothing after it has worked, and Busy after serve() has. `hostname` is what the
  // network's router shows. It must end in a zero, and both must outlive the program.
  [[nodiscard]] static std::expected<void, NetError> start(const Link& link, const char* hostname) noexcept;

  // In place of start(), for a network of the board's own, such as a radio's access point: the board has `address`,
  // with the netmask 255.255.255.0, for as long as the link is up. The others get theirs from net/DhcpServer.hpp. Does
  // nothing after it has worked, and Busy after start() has. InvalidArg if no device can have that address.
  [[nodiscard]] static std::expected<void, NetError> serve(const Link& link, const char* hostname,
                                                           Ipv4Address address = {{192u, 168u, 4u, 1u}}) noexcept;

  // Moves frames and runs lwIP's timers. Call it from the main loop as often as possible; once start() or serve()
  // has worked it calls the link's poll() too, and before that it does nothing.
  static void poll() noexcept;

  // Nothing until the network has given an address, and again once it is left. After serve(), whenever the link is up.
  [[nodiscard]] static std::optional<Ipv4Config> config() noexcept;

  // Looks up the address of a name, up to 255 characters; one like "192.168.0.1" is its own answer. There is one lookup
  // at a time: another one takes its place.
  [[nodiscard]] static std::expected<void, NetError> start_lookup(std::string_view name) noexcept;
  // Nothing while it runs, which takes up to some 15 seconds if no server answers.
  [[nodiscard]] static std::optional<std::expected<Ipv4Address, NetError>> lookup_result() noexcept;

  [[nodiscard]] static NetCounters counters() noexcept;
};

}  // namespace net

#endif
