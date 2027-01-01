#ifndef CONSULATE_NET_DHCP_SERVER_HPP
#define CONSULATE_NET_DHCP_SERVER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "net/DhcpMessage.hpp"
#include "net/Net.hpp"
#include "net/Sockets.hpp"

// Gives addresses to the devices on a network of the board's own (Net::serve()): the eight that follow the board's.
//
//   auto dhcp = net::DhcpServer{};
//   dhcp.start();  // once Net::config() has an address
//   while (true) {
//     Net::poll();
//     dhcp.update(timer.now_us());
//   }
//
// - It names the board as the router and the name server, as phones leave a network that has neither. The board is not
//   one: names find no answer, and nothing gets through to other networks.
// - Who has which address is in RAM only. After a reset a device gets the one it asks for, if that is free.
// - It must be the only DHCP server on the network.

namespace net {

// The protocol (RFC 2131), without the network underneath.
class DhcpLeases {
 public:
  static constexpr std::size_t kMaxClients = detail::dhcp::kMaxClients;
  static constexpr std::size_t kMaxReply = detail::dhcp::kMaxReply;  // the longest that every device takes
  // A device asks again after half of it.
  static constexpr std::uint32_t kLeaseSeconds = detail::dhcp::kLeaseSeconds;
  static constexpr std::uint64_t kOfferUs = 30'000'000u;
  static constexpr std::uint64_t kDeclinedUs = 300'000'000u;  // so long is an address left alone that is taken

  using Hardware = detail::dhcp::Hardware;
  using Reply = detail::dhcp::Reply;
  struct Lease {
    Hardware client{};  // all zeros if there never was one, or if the address is taken by somebody unknown
    std::uint64_t ends_us{0u};
    bool given{false};  // and not only offered
  };

  // `own` is the board's address, of a network with the netmask 255.255.255.0.
  [[nodiscard]] static constexpr bool has_room_after(Ipv4Address own) noexcept {
    return own.octets[3] != 0u && own.octets[3] + kMaxClients <= 254u;
  }

  void clear() noexcept { leases_ = {}; }

  // Writes the reply to `request`. It goes to all devices, as one without an address hears nothing else. One that has
  // an address may only listen to that.
  [[nodiscard]] Reply answer(std::span<const std::uint8_t> request, std::span<std::uint8_t, kMaxReply> reply,
                             Ipv4Address own, std::uint64_t now_us) noexcept {
    const auto message = detail::dhcp::parse(request);
    if (!message) {
      return {};
    }
    switch (message->type) {
      case Type::Discover:
        return offer(*message, reply, own, now_us);
      case Type::Request:
        return grant(*message, reply, own, now_us);
      case Type::Decline:
        decline(*message, own, now_us);
        return {};
      case Type::Release:
        release(message->client, now_us);
        return {};
      case Type::Inform:  // it has an address, and wants to know the rest
        return detail::dhcp::write(reply, *message, Type::Ack, own, std::nullopt);
      default:
        return {};
    }
  }

  // How many devices have an address.
  [[nodiscard]] std::size_t active(std::uint64_t now_us) const noexcept {
    return static_cast<std::size_t>(std::ranges::count_if(leases_, [now_us](const Lease& lease) {
      return lease.given && lease.ends_us > now_us;
    }));
  }

 private:
  using Type = detail::dhcp::Type;
  using Message = detail::dhcp::Message;

  // The address the device has had, or the one it wants if that is free, or the one that has been free for longest.
  [[nodiscard]] std::optional<std::size_t> pick(const Hardware& client, std::optional<std::size_t> wanted,
                                                std::uint64_t now_us) const noexcept {
    if (const auto known = std::ranges::find(leases_, client, &Lease::client); known != leases_.end()) {
      return static_cast<std::size_t>(known - leases_.begin());
    }
    if (wanted && leases_[*wanted].ends_us <= now_us) {
      return wanted;
    }
    const auto oldest = std::ranges::min_element(leases_, {}, &Lease::ends_us);
    if (oldest->ends_us > now_us) {
      return std::nullopt;
    }
    return static_cast<std::size_t>(oldest - leases_.begin());
  }

  [[nodiscard]] Reply offer(const Message& message, std::span<std::uint8_t, kMaxReply> reply, Ipv4Address own,
                            std::uint64_t now_us) noexcept {
    const auto at = pick(message.client, detail::dhcp::index_of(message.requested, own), now_us);
    if (!at) {
      return {};  // all addresses are in use
    }
    auto& lease = leases_[*at];
    const auto has_it = lease.client == message.client && lease.given && lease.ends_us > now_us;
    lease = {
        .client = message.client, .ends_us = std::max(has_it ? lease.ends_us : 0u, now_us + kOfferUs), .given = has_it};
    return detail::dhcp::write(reply, message, Type::Offer, own, at);
  }

  [[nodiscard]] Reply grant(const Message& message, std::span<std::uint8_t, kMaxReply> reply, Ipv4Address own,
                            std::uint64_t now_us) noexcept {
    if (!detail::dhcp::is_for(message, own)) {
      release(message.client, now_us);  // it has taken another server's offer
      return {};
    }
    const auto at = detail::dhcp::index_of(message.requested ? message.requested : message.current, own);
    if (!at || (leases_[*at].client != message.client && leases_[*at].ends_us > now_us)) {
      return detail::dhcp::write(reply, message, Type::Nak, own, std::nullopt);
    }
    for (auto& lease : leases_) {
      if (lease.client == message.client) {  // it may have had another one
        lease = {.ends_us = std::min(lease.ends_us, now_us)};
      }
    }
    leases_[*at] = {
        .client = message.client, .ends_us = now_us + std::uint64_t{kLeaseSeconds} * 1'000'000u, .given = true};
    return detail::dhcp::write(reply, message, Type::Ack, own, at);
  }

  // Somebody has this address already.
  void decline(const Message& message, Ipv4Address own, std::uint64_t now_us) noexcept {
    const auto at = detail::dhcp::index_of(message.requested, own);
    if (at && leases_[*at].client == message.client && detail::dhcp::is_for(message, own)) {
      leases_[*at] = {.ends_us = now_us + kDeclinedUs};
    }
  }

  // Free for others, but its own if it comes back in time.
  void release(const Hardware& client, std::uint64_t now_us) noexcept {
    for (auto& lease : leases_) {
      if (lease.client == client) {
        lease.ends_us = std::min(lease.ends_us, now_us);
      }
    }
  }

  std::array<Lease, kMaxClients> leases_{};
};

class DhcpServer {
 public:
  // NotReady without an address of the board's own, InvalidArg if there is no room for eight more after it, and Busy if
  // it runs already.
  [[nodiscard]] std::expected<void, NetError> start() noexcept {
    const auto config = Net::config();
    if (!config) {
      return std::unexpected(NetError::NotReady);
    }
    if (!DhcpLeases::has_room_after(config->address)) {
      return std::unexpected(NetError::InvalidArg);
    }
    if (const auto opened = socket_.open(kServerPort); !opened) {
      return opened;
    }
    own_ = config->address;
    return {};
  }

  void update(std::uint64_t now_us) noexcept {
    auto request = std::array<std::byte, 576>{};  // the longest that a device may send without asking
    while (const auto datagram = socket_.receive(request)) {
      auto reply = std::array<std::uint8_t, DhcpLeases::kMaxReply>{};
      const auto bytes = std::span{request}.first(std::min(datagram->size, request.size()));
      const auto [size, to] =
          leases_.answer({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}, reply, own_, now_us);
      if (size != 0u) {
        // Lost if there is no memory for it: the device asks again.
        static_cast<void>(
            socket_.send(to, kClientPort, std::as_bytes(std::span<const std::uint8_t>{reply}.first(size))));
      }
    }
  }

  [[nodiscard]] std::size_t active(std::uint64_t now_us) const noexcept { return leases_.active(now_us); }

 private:
  static constexpr std::uint16_t kServerPort = 67u;
  static constexpr std::uint16_t kClientPort = 68u;

  DhcpLeases leases_{};
  UdpSocket socket_{};
  Ipv4Address own_{};
};

}  // namespace net

#endif
