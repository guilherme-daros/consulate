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
  static constexpr std::size_t kMaxReply = 548u;         // the longest that every device takes
  static constexpr std::uint32_t kLeaseSeconds = 3600u;  // a device asks again after half of it
  static constexpr std::uint64_t kOfferUs = 30'000'000u;
  static constexpr std::uint64_t kDeclinedUs = 300'000'000u;  // so long is an address left alone that is taken

  using Hardware = std::array<std::uint8_t, 6>;
  struct Lease {
    Hardware client{};  // all zeros if there never was one, or if the address is taken by somebody unknown
    std::uint64_t ends_us{0u};
    bool given{false};  // and not only offered
  };
  struct Reply {
    std::size_t size{0u};  // 0 if there is none to give
    Ipv4Address to{};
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
    const auto message = parse(request);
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
        return write(reply, *message, Type::Ack, own, std::nullopt);
      default:
        return {};
    }
  }

  // How many devices have an address.
  [[nodiscard]] std::size_t active(std::uint64_t now_us) const noexcept {
    return static_cast<std::size_t>(
        std::ranges::count_if(leases_, [now_us](const Lease& lease) { return lease.given && lease.ends_us > now_us; }));
  }

 private:
  enum class Type : std::uint8_t { Discover = 1, Offer, Request, Decline, Ack, Nak, Release, Inform };

  struct Message {
    Type type{};
    Hardware client{};
    std::optional<Ipv4Address> current{};    // the address it has
    std::optional<Ipv4Address> requested{};  // the address it wants
    std::optional<Ipv4Address> server{};     // whose offer it takes
    std::span<const std::uint8_t> name{};    // what it calls itself, if it does
    std::span<const std::uint8_t> head{};    // all before the options
  };

  static constexpr std::size_t kCurrentAt = 12u;
  static constexpr std::size_t kYoursAt = 16u;
  static constexpr std::size_t kClientAt = 28u;
  static constexpr std::size_t kMagicAt = 236u;
  static constexpr std::size_t kOptionsAt = 240u;
  static constexpr std::uint8_t kNameOption = 61u;
  static constexpr auto kMagic = std::array<std::uint8_t, 4>{99u, 130u, 83u, 99u};

  [[nodiscard]] static std::optional<Ipv4Address> read_address(std::span<const std::uint8_t> from) noexcept {
    auto address = Ipv4Address{};
    std::copy_n(from.begin(), 4u, address.octets.begin());
    return address == Ipv4Address{} ? std::nullopt : std::optional{address};
  }

  static void take_option(Message& message, std::uint8_t code, std::span<const std::uint8_t> value) noexcept {
    if (code == 53u && value.size() == 1u) {
      message.type = static_cast<Type>(value[0]);
    } else if (code == 50u && value.size() == 4u) {
      message.requested = read_address(value);
    } else if (code == 54u && value.size() == 4u) {
      message.server = read_address(value);
    } else if (code == kNameOption) {
      message.name = value;
    }
  }

  // A request (1) from an Ethernet address (1), which has 6 bytes.
  [[nodiscard]] static bool is_request(std::span<const std::uint8_t> bytes) noexcept {
    return bytes.size() >= kOptionsAt && bytes[0] == 1u && bytes[1] == 1u && bytes[2] == 6u &&
           std::ranges::equal(bytes.subspan(kMagicAt, 4u), kMagic);
  }

  [[nodiscard]] static std::optional<Message> parse(std::span<const std::uint8_t> bytes) noexcept {
    if (!is_request(bytes)) {
      return std::nullopt;
    }
    auto message = Message{.current = read_address(bytes.subspan(kCurrentAt)), .head = bytes.first(kOptionsAt)};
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
      take_option(message, options[0], value);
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

  [[nodiscard]] Reply offer(const Message& message, std::span<std::uint8_t, kMaxReply> reply, Ipv4Address own,
                            std::uint64_t now_us) noexcept {
    const auto at = pick(message.client, index_of(message.requested, own), now_us);
    if (!at) {
      return {};  // all addresses are in use
    }
    auto& lease = leases_[*at];
    const auto has_it = lease.client == message.client && lease.given && lease.ends_us > now_us;
    lease = {
        .client = message.client, .ends_us = std::max(has_it ? lease.ends_us : 0u, now_us + kOfferUs), .given = has_it};
    return write(reply, message, Type::Offer, own, at);
  }

  [[nodiscard]] Reply grant(const Message& message, std::span<std::uint8_t, kMaxReply> reply, Ipv4Address own,
                            std::uint64_t now_us) noexcept {
    if (message.server && *message.server != own) {
      release(message.client, now_us);  // it has taken another server's offer
      return {};
    }
    const auto at = index_of(message.requested ? message.requested : message.current, own);
    if (!at || (leases_[*at].client != message.client && leases_[*at].ends_us > now_us)) {
      return write(reply, message, Type::Nak, own, std::nullopt);
    }
    for (auto& lease : leases_) {
      if (lease.client == message.client) {  // it may have had another one
        lease = {.ends_us = std::min(lease.ends_us, now_us)};
      }
    }
    leases_[*at] = {
        .client = message.client, .ends_us = now_us + std::uint64_t{kLeaseSeconds} * 1'000'000u, .given = true};
    return write(reply, message, Type::Ack, own, at);
  }

  // Somebody has this address already.
  void decline(const Message& message, Ipv4Address own, std::uint64_t now_us) noexcept {
    const auto at = index_of(message.requested, own);
    if (at && leases_[*at].client == message.client && (!message.server || *message.server == own)) {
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

  [[nodiscard]] static Reply write(std::span<std::uint8_t, kMaxReply> reply, const Message& message, Type type,
                                   Ipv4Address own, std::optional<std::size_t> at) noexcept {
    std::ranges::fill(reply, std::uint8_t{0u});
    // The device's address, the transaction, and what else a reply repeats.
    const auto repeat = [&](std::size_t from, std::size_t size) {
      std::ranges::copy(message.head.subspan(from, size), reply.begin() + from);
    };
    reply[0] = 2u;
    repeat(1u, 2u);    // the kind of address
    repeat(4u, 4u);    // the transaction
    repeat(10u, 2u);   // flags
    repeat(24u, 20u);  // a relay, and the device's hardware address
    if (type == Type::Ack) {
      repeat(kCurrentAt, 4u);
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
    if (!message.name.empty()) {
      option(kNameOption, message.name);
    }
    reply[end++] = 255u;
    constexpr auto kShortest = std::size_t{300u};  // some devices ignore anything shorter
    return {.size = std::max(end, kShortest),
            .to = type == Type::Ack && message.current ? *message.current : Ipv4Address{{255u, 255u, 255u, 255u}}};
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
