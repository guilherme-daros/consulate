#ifndef CONSULATE_NET_DHCP_SERVER_HPP
#define CONSULATE_NET_DHCP_SERVER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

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
  static constexpr std::size_t kMaxClients = 8u;
  static constexpr std::size_t kMaxReply = 300u;
  static constexpr std::uint32_t kLeaseSeconds = 3600u;  // a device asks again after half of it
  static constexpr std::uint64_t kOfferUs = 30'000'000u;

  using Hardware = std::array<std::uint8_t, 6>;
  struct Lease {
    Hardware client{};  // all zeros if there never was one, or if the address is taken by somebody unknown
    std::uint64_t ends_us{0u};
  };

  // `own` is the board's address, of a network with the netmask 255.255.255.0.
  [[nodiscard]] static constexpr bool has_room_after(Ipv4Address own) noexcept {
    return own.octets[3] != 0u && own.octets[3] + kMaxClients <= 254u;
  }

  void clear() noexcept { leases_ = {}; }

  // Writes the reply to `request` and returns its size: 0 if there is none to give. It has to be broadcast.
  [[nodiscard]] std::size_t answer(std::span<const std::uint8_t> request, std::span<std::uint8_t, kMaxReply> reply,
                                   Ipv4Address own, std::uint64_t now_us) noexcept {
    const auto message = parse(request);
    if (!message) {
      return 0u;
    }
    switch (message->type) {
      case Type::Discover:
        if (const auto at = pick(message->client, index_of(message->requested, own), now_us)) {
          hold(*at, message->client, std::max(ends_for(*at, message->client), now_us + kOfferUs));
          return write(reply, request, Type::Offer, own, *at);
        }
        return 0u;  // all addresses are in use
      case Type::Request: {
        if (message->server && *message->server != own) {
          release(message->client, now_us);  // it has taken another server's offer
          return 0u;
        }
        const auto at = index_of(message->requested ? message->requested : message->current, own);
        if (!at || (leases_[*at].client != message->client && leases_[*at].ends_us > now_us)) {
          return write(reply, request, Type::Nak, own, std::nullopt);
        }
        release(message->client, now_us);  // it may have had another one
        hold(*at, message->client, now_us + std::uint64_t{kLeaseSeconds} * 1'000'000u);
        return write(reply, request, Type::Ack, own, *at);
      }
      case Type::Decline:  // somebody has this address already
        if (const auto at = index_of(message->requested, own); at && leases_[*at].client == message->client) {
          hold(*at, {}, now_us + std::uint64_t{kLeaseSeconds} * 1'000'000u);
        }
        return 0u;
      case Type::Release:
        release(message->client, now_us);
        return 0u;
      case Type::Inform:  // it has an address, and wants to know the rest
        return write(reply, request, Type::Ack, own, std::nullopt);
      default:
        return 0u;
    }
  }

  // How many devices have an address, or have been offered one just now.
  [[nodiscard]] std::size_t active(std::uint64_t now_us) const noexcept {
    return static_cast<std::size_t>(std::ranges::count_if(
        leases_, [now_us](const Lease& lease) { return lease.client != Hardware{} && lease.ends_us > now_us; }));
  }

 private:
  enum class Type : std::uint8_t { Discover = 1, Offer, Request, Decline, Ack, Nak, Release, Inform };

  struct Message {
    Type type{};
    Hardware client{};
    std::optional<Ipv4Address> current{};    // the address it has
    std::optional<Ipv4Address> requested{};  // the address it wants
    std::optional<Ipv4Address> server{};     // whose offer it takes
  };

  static constexpr std::size_t kCurrentAt = 12u;
  static constexpr std::size_t kYoursAt = 16u;
  static constexpr std::size_t kClientAt = 28u;
  static constexpr std::size_t kMagicAt = 236u;
  static constexpr std::size_t kOptionsAt = 240u;
  static constexpr auto kMagic = std::array<std::uint8_t, 4>{99u, 130u, 83u, 99u};

  [[nodiscard]] static std::optional<Ipv4Address> read_address(std::span<const std::uint8_t> from) noexcept {
    auto address = Ipv4Address{};
    std::copy_n(from.begin(), 4u, address.octets.begin());
    return address == Ipv4Address{} ? std::nullopt : std::optional{address};
  }

  [[nodiscard]] static std::optional<Message> parse(std::span<const std::uint8_t> bytes) noexcept {
    // A request (1) from an Ethernet address (1), which has 6 bytes.
    if (bytes.size() < kOptionsAt || bytes[0] != 1u || bytes[1] != 1u || bytes[2] != 6u ||
        !std::ranges::equal(bytes.subspan(kMagicAt, 4u), kMagic)) {
      return std::nullopt;
    }
    auto message = Message{.current = read_address(bytes.subspan(kCurrentAt))};
    std::copy_n(bytes.begin() + kClientAt, message.client.size(), message.client.begin());
    auto options = bytes.subspan(kOptionsAt);
    while (!options.empty() && options[0] != 255u) {
      if (options[0] == 0u) {  // padding
        options = options.subspan(1u);
        continue;
      }
      if (options.size() < 2u || options.size() - 2u < options[1]) {
        return std::nullopt;
      }
      const auto value = options.subspan(2u, options[1]);
      if (options[0] == 53u && value.size() == 1u) {
        message.type = static_cast<Type>(value[0]);
      } else if (options[0] == 50u && value.size() == 4u) {
        message.requested = read_address(value);
      } else if (options[0] == 54u && value.size() == 4u) {
        message.server = read_address(value);
      }
      options = options.subspan(2u + value.size());
    }
    return message.client == Hardware{} ? std::nullopt : std::optional{message};
  }

  [[nodiscard]] static Ipv4Address address_of(std::size_t at, Ipv4Address own) noexcept {
    own.octets[3] = static_cast<std::uint8_t>(own.octets[3] + 1u + at);
    return own;
  }
  [[nodiscard]] static std::optional<std::size_t> index_of(std::optional<Ipv4Address> address,
                                                           Ipv4Address own) noexcept {
    for (auto at = std::size_t{0u}; address && at < kMaxClients; ++at) {
      if (address_of(at, own) == *address) {
        return at;
      }
    }
    return std::nullopt;
  }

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

  [[nodiscard]] std::uint64_t ends_for(std::size_t at, const Hardware& client) const noexcept {
    return leases_[at].client == client ? leases_[at].ends_us : 0u;
  }
  void hold(std::size_t at, const Hardware& client, std::uint64_t ends_us) noexcept {
    leases_[at] = {.client = client, .ends_us = ends_us};
  }
  void release(const Hardware& client, std::uint64_t now_us) noexcept {
    for (auto& lease : leases_) {
      if (lease.client == client) {
        lease.ends_us = std::min(lease.ends_us, now_us);
      }
    }
  }

  [[nodiscard]] static std::size_t write(std::span<std::uint8_t, kMaxReply> reply,
                                         std::span<const std::uint8_t> request, Type type, Ipv4Address own,
                                         std::optional<std::size_t> at) noexcept {
    std::ranges::fill(reply, std::uint8_t{0u});
    // The device's address, the transaction, and what else a reply repeats.
    std::copy_n(request.begin(), kYoursAt, reply.begin());
    std::copy_n(request.begin() + 24u, 20u, reply.begin() + 24u);
    reply[0] = 2u;
    reply[3] = 0u;
    if (type != Type::Ack) {
      std::fill_n(reply.begin() + kCurrentAt, 4u, std::uint8_t{0u});
    }
    if (at) {
      std::ranges::copy(address_of(*at, own).octets, reply.begin() + kYoursAt);
    }
    std::ranges::copy(kMagic, reply.begin() + kMagicAt);
    auto end = kOptionsAt;
    const auto option = [&](std::uint8_t code, std::span<const std::uint8_t> value) {
      reply[end++] = code;
      reply[end++] = static_cast<std::uint8_t>(value.size());
      end = static_cast<std::size_t>(std::ranges::copy(value, reply.begin() + end).out - reply.begin());
    };
    option(53u, std::array{static_cast<std::uint8_t>(type)});
    option(54u, own.octets);
    if (at) {
      option(51u, std::array{static_cast<std::uint8_t>(kLeaseSeconds >> 24u),
                             static_cast<std::uint8_t>(kLeaseSeconds >> 16u),
                             static_cast<std::uint8_t>(kLeaseSeconds >> 8u), static_cast<std::uint8_t>(kLeaseSeconds)});
    }
    if (type != Type::Nak) {
      option(1u, std::array<std::uint8_t, 4>{255u, 255u, 255u, 0u});
      option(3u, own.octets);  // the router
      option(6u, own.octets);  // the name server
    }
    reply[end] = 255u;
    return reply.size();  // with its padding: some devices ignore anything shorter
  }

  std::array<Lease, kMaxClients> leases_{};
};

class DhcpServer {
 public:
  // NotReady without an address of the board's own, and InvalidArg if there is no room for eight more after it.
  [[nodiscard]] std::expected<void, NetError> start() noexcept {
    const auto config = Net::config();
    if (!config) {
      return std::unexpected(NetError::NotReady);
    }
    if (!DhcpLeases::has_room_after(config->address)) {
      return std::unexpected(NetError::InvalidArg);
    }
    leases_.clear();
    own_ = config->address;
    return socket_.open(kServerPort);
  }

  void update(std::uint64_t now_us) noexcept {
    auto request = std::array<std::byte, 576>{};  // the longest that a device may send without asking
    while (const auto datagram = socket_.receive(request)) {
      auto reply = std::array<std::uint8_t, DhcpLeases::kMaxReply>{};
      const auto bytes = std::span{request}.first(std::min(datagram->size, request.size()));
      const auto size =
          leases_.answer({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}, reply, own_, now_us);
      if (size != 0u) {
        // Lost if there is no memory for it: the device asks again.
        static_cast<void>(socket_.send({{255u, 255u, 255u, 255u}}, kClientPort,
                                       std::as_bytes(std::span<const std::uint8_t>{reply}.first(size))));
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
