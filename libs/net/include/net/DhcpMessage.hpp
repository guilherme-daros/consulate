#ifndef CONSULATE_NET_DHCP_MESSAGE_HPP
#define CONSULATE_NET_DHCP_MESSAGE_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "net/Net.hpp"

namespace net {

// The messages of DHCP (RFC 2131), as DhcpLeases reads and writes them.
namespace detail::dhcp {

inline constexpr std::size_t kMaxClients = 8u;
inline constexpr std::size_t kMaxReply = 548u;
inline constexpr std::uint32_t kLeaseSeconds = 3600u;

using Hardware = std::array<std::uint8_t, 6>;
struct Reply {
  std::size_t size{0u};  // 0 if there is none to give
  Ipv4Address to{};
};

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

inline constexpr std::size_t kCurrentAt = 12u;
inline constexpr std::size_t kYoursAt = 16u;
inline constexpr std::size_t kClientAt = 28u;
inline constexpr std::size_t kMagicAt = 236u;
inline constexpr std::size_t kOptionsAt = 240u;
inline constexpr std::uint8_t kNameOption = 61u;
inline constexpr auto kMagic = std::array<std::uint8_t, 4>{99u, 130u, 83u, 99u};

[[nodiscard]] inline std::optional<Ipv4Address> read_address(std::span<const std::uint8_t> from) noexcept {
  auto address = Ipv4Address{};
  std::copy_n(from.begin(), 4u, address.octets.begin());
  return address == Ipv4Address{} ? std::nullopt : std::optional{address};
}

inline void take_option(Message& message, std::uint8_t code, std::span<const std::uint8_t> value) noexcept {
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
[[nodiscard]] inline bool is_request(std::span<const std::uint8_t> bytes) noexcept {
  return bytes.size() >= kOptionsAt && bytes[0] == 1u && bytes[1] == 1u && bytes[2] == 6u &&
         std::ranges::equal(bytes.subspan(kMagicAt, 4u), kMagic);
}

[[nodiscard]] inline std::optional<Message> parse(std::span<const std::uint8_t> bytes) noexcept {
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

[[nodiscard]] inline Ipv4Address address_of(std::size_t at, Ipv4Address own) noexcept {
  own.octets[3] = static_cast<std::uint8_t>(own.octets[3] + 1u + at);
  return own;
}
[[nodiscard]] inline std::optional<std::size_t> index_of(std::optional<Ipv4Address> address, Ipv4Address own) noexcept {
  for (auto at = std::size_t{0u}; address && at < kMaxClients; ++at) {
    if (address_of(at, own) == *address) {
      return at;
    }
  }
  return std::nullopt;
}

// False if the device has taken another server's offer.
[[nodiscard]] inline bool is_for(const Message& message, Ipv4Address own) noexcept {
  return !message.server || *message.server == own;
}

// All before the options.
inline void write_head(std::span<std::uint8_t, kMaxReply> reply, const Message& message, Type type, Ipv4Address own,
                       std::optional<std::size_t> at) noexcept {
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
}

// Returns where they end.
[[nodiscard]] inline std::size_t write_options(std::span<std::uint8_t, kMaxReply> reply, const Message& message,
                                               Type type, Ipv4Address own, std::optional<std::size_t> at) noexcept {
  auto end = kOptionsAt;
  const auto option = [&](std::uint8_t code, std::span<const std::uint8_t> value) {
    reply[end++] = code;
    reply[end++] = static_cast<std::uint8_t>(value.size());
    end = static_cast<std::size_t>(std::ranges::copy(value, reply.begin() + end).out - reply.begin());
  };
  option(53u, std::array{static_cast<std::uint8_t>(type)});
  option(54u, own.octets);
  if (at) {
    option(51u,
           std::array{static_cast<std::uint8_t>(kLeaseSeconds >> 24u), static_cast<std::uint8_t>(kLeaseSeconds >> 16u),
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
  return end;
}

[[nodiscard]] inline Reply write(std::span<std::uint8_t, kMaxReply> reply, const Message& message, Type type,
                                 Ipv4Address own, std::optional<std::size_t> at) noexcept {
  write_head(reply, message, type, own, at);
  const auto end = write_options(reply, message, type, own, at);
  constexpr auto kShortest = std::size_t{300u};  // some devices ignore anything shorter
  return {.size = std::max(end, kShortest),
          .to = type == Type::Ack && message.current ? *message.current : Ipv4Address{{255u, 255u, 255u, 255u}}};
}

}  // namespace detail::dhcp

}  // namespace net

#endif
