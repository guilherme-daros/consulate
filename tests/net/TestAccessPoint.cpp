// A network of the board's own: the real lwIP with the firmware's configuration, and its DHCP server. The test is the
// radio, a phone and the clock. A program of its own, as lwIP is set up once.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "net/DhcpServer.hpp"
#include "net/Net.hpp"

namespace {

using Bytes = std::vector<std::uint8_t>;
using net::DhcpLeases;
using net::Ipv4Address;
using net::Net;
using net::NetError;

constexpr auto kOwn = Ipv4Address{{192u, 168u, 4u, 1u}};
constexpr auto kNobody = Ipv4Address{};
constexpr auto kAll = Ipv4Address{{255u, 255u, 255u, 255u}};
constexpr auto kHourUs = std::uint64_t{3'600'000'000u};
enum : std::uint8_t { kDiscover = 1, kOffer, kRequest, kDecline, kAck, kNak, kRelease, kInform };

constexpr Ipv4Address address(std::uint8_t last) { return {{192u, 168u, 4u, last}}; }

struct Ask {
  std::uint8_t type;
  std::uint8_t phone;  // the last byte of its hardware address
  Ipv4Address requested = kNobody;
  Ipv4Address server = kNobody;
  Ipv4Address current = kNobody;
  Bytes name = {};
};

void put(Bytes& out, const auto& bytes) { out.insert(out.end(), std::begin(bytes), std::end(bytes)); }

Bytes message(const Ask& ask) {
  auto out = Bytes{1u, 1u, 6u, 3u, 0xdeu, 0xadu, 0xbeu, ask.phone, 0u, 9u, 0x80u, 0u};  // 3 hops, 9 seconds
  put(out, ask.current.octets);
  out.resize(28u);
  put(out, Bytes{2u, 0u, 0u, 0u, 0u, ask.phone});
  out.resize(236u);
  put(out, Bytes{99u, 130u, 83u, 99u, 0u, 53u, 1u, ask.type, 12u, 2u, 'm', 'e'});  // with padding, and a name
  if (ask.requested != kNobody) {
    put(out, Bytes{50u, 4u});
    put(out, ask.requested.octets);
  }
  if (ask.server != kNobody) {
    put(out, Bytes{54u, 4u});
    put(out, ask.server.octets);
  }
  if (!ask.name.empty()) {
    put(out, Bytes{61u, static_cast<std::uint8_t>(ask.name.size())});
    put(out, ask.name);
  }
  out.push_back(255u);
  return out;
}

std::optional<Bytes> option(std::span<const std::uint8_t> reply, std::uint8_t code) {
  for (auto at = std::size_t{240u}; at < reply.size() && reply[at] != 255u; at += 2u + reply[at + 1u]) {
    if (reply[at] == code) {
      return Bytes(reply.begin() + static_cast<std::ptrdiff_t>(at + 2u),
                   reply.begin() + static_cast<std::ptrdiff_t>(at + 2u + reply[at + 1u]));
    }
  }
  return std::nullopt;
}

struct Answer {
  std::uint8_t type{0u};  // 0 for none
  Ipv4Address yours{};
  Bytes bytes{};
  Ipv4Address to{};
  friend bool operator==(const Answer& a, const Answer& b) { return a.type == b.type && a.yours == b.yours; }
};
std::ostream& operator<<(std::ostream& out, const Answer& answer) {
  return out << "type " << int{answer.type} << ", address ." << int{answer.yours.octets[3]};
}

class DhcpLeasesTest : public testing::Test {
 protected:
  Answer ask(const Ask& what) { return give(message(what)); }
  Answer give(const Bytes& request) {
    auto reply = std::array<std::uint8_t, DhcpLeases::kMaxReply>{};
    const auto [size, to] = leases.answer(request, reply, kOwn, now);
    if (size == 0u) {
      return {};
    }
    auto answer =
        Answer{.type = option(reply, 53u).value().at(0), .bytes = {reply.begin(), reply.begin() + size}, .to = to};
    std::copy_n(reply.begin() + 16, 4u, answer.yours.octets.begin());
    return answer;
  }
  // The usual exchange. Returns the address.
  Ipv4Address join(std::uint8_t phone) {
    const auto offer = ask({.type = kDiscover, .phone = phone});
    EXPECT_EQ(offer.type, kOffer);
    const auto ack = ask({.type = kRequest, .phone = phone, .requested = offer.yours, .server = kOwn});
    EXPECT_EQ(ack, (Answer{kAck, offer.yours}));
    return ack.yours;
  }

  DhcpLeases leases{};
  std::uint64_t now = 1'000'000u;
};

}  // namespace

TEST_F(DhcpLeasesTest, GivesEachDeviceAnAddressAndAllItNeedsToKnow) {
  const auto offer = ask({.type = kDiscover, .phone = 1u});
  EXPECT_EQ(offer, (Answer{kOffer, address(2u)}));
  ASSERT_EQ(offer.bytes.size(), 300u);
  EXPECT_EQ(Bytes(offer.bytes.begin() + 4, offer.bytes.begin() + 8), (Bytes{0xdeu, 0xadu, 0xbeu, 1u}));
  EXPECT_EQ(Bytes(offer.bytes.begin() + 8, offer.bytes.begin() + 16), (Bytes{0u, 0u, 0x80u, 0u, 0u, 0u, 0u, 0u}));
  EXPECT_EQ(Bytes(offer.bytes.begin(), offer.bytes.begin() + 4), (Bytes{2u, 1u, 6u, 0u}));
  EXPECT_EQ(offer.to, kAll);
  ask({.type = kDiscover, .phone = 1u});
  EXPECT_EQ(leases.active(now), 0u);  // not before it has taken it
  EXPECT_EQ(Bytes(offer.bytes.begin() + 28, offer.bytes.begin() + 34), (Bytes{2u, 0u, 0u, 0u, 0u, 1u}));

  const auto ack = ask({.type = kRequest, .phone = 1u, .requested = address(2u), .server = kOwn});
  EXPECT_EQ(ack, (Answer{kAck, address(2u)}));
  const auto own = Bytes{192u, 168u, 4u, 1u};
  EXPECT_EQ(option(ack.bytes, 54u), own);
  EXPECT_EQ(option(ack.bytes, 1u), (Bytes{255u, 255u, 255u, 0u}));
  EXPECT_EQ(option(ack.bytes, 3u), own);
  EXPECT_EQ(option(ack.bytes, 6u), own);
  EXPECT_EQ(option(ack.bytes, 51u), (Bytes{0u, 0u, 0x0eu, 0x10u}));

  EXPECT_EQ(join(2u), address(3u));
  EXPECT_EQ(leases.active(now), 2u);
}

TEST_F(DhcpLeasesTest, ADeviceThatComesBackGetsItsAddressAgain) {
  EXPECT_EQ(join(1u), address(2u));
  EXPECT_EQ(join(2u), address(3u));
  now += 2u * kHourUs;
  EXPECT_EQ(leases.active(now), 0u);
  EXPECT_EQ(join(2u), address(3u));
  EXPECT_EQ(join(3u), address(4u));  // one that nobody has had, before the one that has ended
}

TEST_F(DhcpLeasesTest, ADeviceKeepsItsAddressByAskingAgain) {
  join(1u);
  now += kHourUs / 2u;
  const auto ack = ask({.type = kRequest, .phone = 1u, .current = address(2u)});
  EXPECT_EQ(ack, (Answer{kAck, address(2u)}));
  EXPECT_EQ(ack.to, address(2u));  // it may listen to nothing else now
  EXPECT_EQ(Bytes(ack.bytes.begin() + 12, ack.bytes.begin() + 16), (Bytes{192u, 168u, 4u, 2u}));
  now += kHourUs * 3u / 4u;
  EXPECT_EQ(leases.active(now), 1u);
}

// It has its address from before a reset of the board, and asks for it with nobody's offer.
TEST_F(DhcpLeasesTest, AnAddressFromBeforeAResetIsGivenIfItIsFree) {
  EXPECT_EQ(ask({.type = kRequest, .phone = 1u, .requested = address(5u)}), (Answer{kAck, address(5u)}));
  EXPECT_EQ(ask({.type = kRequest, .phone = 2u, .requested = address(5u)}), (Answer{kNak, kNobody}));
  EXPECT_EQ(ask({.type = kDiscover, .phone = 3u, .requested = address(7u)}), (Answer{kOffer, address(7u)}));
}

TEST_F(DhcpLeasesTest, AnAddressOfAnotherNetworkIsRefused) {
  for (const auto other : {Ipv4Address{{10u, 0u, 0u, 2u}}, address(1u), address(10u), kNobody}) {
    const auto nak = ask({.type = kRequest, .phone = 1u, .requested = other});
    EXPECT_EQ(nak, (Answer{kNak, kNobody}));
    for (const auto code : {51u, 1u, 3u, 6u}) {
      EXPECT_FALSE(option(nak.bytes, static_cast<std::uint8_t>(code))) << code;
    }
  }
  // Also if it uses that address: nobody else can hear the refusal there.
  const auto nak = ask({.type = kRequest, .phone = 1u, .current = {{10u, 0u, 0u, 2u}}});
  EXPECT_EQ(nak.type, kNak);
  EXPECT_EQ(nak.to, kAll);
  EXPECT_EQ(Bytes(nak.bytes.begin() + 12, nak.bytes.begin() + 16), Bytes(4u, 0u));
  EXPECT_EQ(leases.active(now), 0u);
}

TEST_F(DhcpLeasesTest, ADeviceHasOneAddressAtATime) {
  join(1u);
  EXPECT_EQ(ask({.type = kRequest, .phone = 1u, .requested = address(6u)}), (Answer{kAck, address(6u)}));
  EXPECT_EQ(leases.active(now), 1u);
  EXPECT_EQ(ask({.type = kDiscover, .phone = 1u}), (Answer{kOffer, address(6u)}));  // the one it has now
  EXPECT_EQ(leases.active(now), 1u);
  EXPECT_EQ(join(2u), address(3u));  // one that nobody has had
}

TEST_F(DhcpLeasesTest, WhenAllAreInUseTheNextGetsNoneUntilOneIsFree) {
  for (auto phone = std::uint8_t{1u}; phone <= DhcpLeases::kMaxClients; ++phone) {
    EXPECT_EQ(join(phone), address(static_cast<std::uint8_t>(phone + 1u)));
    now += 1'000'000u;
  }
  EXPECT_EQ(ask({.type = kDiscover, .phone = 20u}), Answer{});
  EXPECT_EQ(ask({.type = kRelease, .phone = 4u, .current = address(5u)}), Answer{});
  EXPECT_EQ(join(20u), address(5u));
  now += 2u * kHourUs;
  EXPECT_EQ(join(21u), address(2u));  // the one that has been free for longest
}

TEST_F(DhcpLeasesTest, ReleasingTwiceDoesNotMakeAnAddressNewer) {
  for (auto phone = std::uint8_t{1u}; phone <= DhcpLeases::kMaxClients; ++phone) {
    join(phone);
    now += 1'000'000u;
  }
  now += 2u * kHourUs;
  ask({.type = kRelease, .phone = 1u, .current = address(2u)});
  EXPECT_EQ(join(21u), address(2u));
}

TEST_F(DhcpLeasesTest, AnOfferIsKeptForItsDeviceAndFreeAgainIfItIsNotTaken) {
  const auto wants = [&](std::uint8_t phone) {
    return ask({.type = kDiscover, .phone = phone, .requested = address(5u)}).yours;
  };
  EXPECT_EQ(wants(1u), address(5u));
  EXPECT_NE(wants(2u), address(5u));
  EXPECT_EQ(ask({.type = kRequest, .phone = 1u, .requested = address(9u), .server = {{10u, 0u, 0u, 1u}}}), Answer{});
  EXPECT_EQ(wants(3u), address(5u));  // the first has taken another server's

  static_assert(DhcpLeases::kOfferUs >= 10'000'000u);  // time to answer, on a bad connection too
  now += DhcpLeases::kOfferUs - 1u;
  EXPECT_NE(wants(4u), address(5u));
  now += 1u;
  EXPECT_EQ(wants(6u), address(5u));
}

TEST_F(DhcpLeasesTest, AnOfferAfterALeaseIsNotOneYet) {
  join(1u);
  now += kHourUs;
  EXPECT_EQ(ask({.type = kDiscover, .phone = 1u}), (Answer{kOffer, address(2u)}));
  EXPECT_EQ(leases.active(now), 0u);
}

TEST_F(DhcpLeasesTest, AnAddressLeftForAnotherIsNoNewerForThat) {
  for (auto phone = std::uint8_t{1u}; phone <= DhcpLeases::kMaxClients; ++phone) {
    join(phone);
    now += 1'000'000u;
  }
  now += 2u * kHourUs;
  EXPECT_EQ(ask({.type = kRequest, .phone = 1u, .requested = address(6u)}), (Answer{kAck, address(6u)}));
  EXPECT_EQ(join(21u), address(2u));  // free for longest
}

TEST_F(DhcpLeasesTest, WhatADeviceAsksForCountsMoreThanWhatItHas) {
  EXPECT_EQ(ask({.type = kRequest, .phone = 1u, .requested = address(5u), .current = address(3u)}),
            (Answer{kAck, address(5u)}));
}

TEST_F(DhcpLeasesTest, RepeatsTheAddressOfARelay) {
  auto request = message({.type = kDiscover, .phone = 1u});
  request[24] = 10u;
  request[27] = 9u;
  const auto offer = give(request);
  EXPECT_EQ(Bytes(offer.bytes.begin() + 24, offer.bytes.begin() + 28), (Bytes{10u, 0u, 0u, 9u}));
}

TEST_F(DhcpLeasesTest, AnAddressInUseIsNotOfferedToOneThatAsksForIt) {
  join(1u);
  EXPECT_EQ(ask({.type = kDiscover, .phone = 2u, .requested = address(2u)}), (Answer{kOffer, address(3u)}));
}

TEST_F(DhcpLeasesTest, SaysTheDevicesNameForItselfAgain) {
  for (const auto size : {7u, 255u}) {
    const auto name = Bytes(size, 0x42u);
    const auto offer = ask({.type = kDiscover, .phone = 1u, .name = name});
    EXPECT_EQ(option(offer.bytes, 61u), name);
    EXPECT_EQ(offer.bytes.size(), size == 7u ? 300u : 240u + 33u + 2u + 255u + 1u);
    EXPECT_EQ(offer.bytes.back(), size == 7u ? 0u : 255u);
  }
}

TEST_F(DhcpLeasesTest, AnotherOfferDoesNotShortenALease) {
  join(1u);
  EXPECT_EQ(ask({.type = kDiscover, .phone = 1u}).yours, address(2u));
  now += kHourUs / 2u;
  EXPECT_EQ(leases.active(now), 1u);
}

TEST_F(DhcpLeasesTest, AnAddressThatSomebodyElseHasIsLeftAlone) {
  join(1u);
  EXPECT_EQ(ask({.type = kDecline, .phone = 2u, .requested = address(2u)}), Answer{});  // not its to say
  EXPECT_EQ(leases.active(now), 1u);
  EXPECT_EQ(ask({.type = kDecline, .phone = 1u, .requested = address(2u), .server = {{10u, 0u, 0u, 1u}}}), Answer{});
  EXPECT_EQ(leases.active(now), 1u);  // it was talking to another server
  EXPECT_EQ(ask({.type = kDecline, .phone = 1u, .requested = address(2u), .server = kOwn}), Answer{});
  EXPECT_EQ(leases.active(now), 0u);
  EXPECT_EQ(join(1u), address(3u));
  EXPECT_NE(ask({.type = kDiscover, .phone = 5u, .requested = address(2u)}).yours, address(2u));
  EXPECT_EQ(ask({.type = kDecline, .phone = 1u, .requested = address(3u)}), Answer{});  // it need not say to whom
  EXPECT_EQ(leases.active(now), 0u);
  now += DhcpLeases::kDeclinedUs;
  EXPECT_EQ(ask({.type = kDiscover, .phone = 6u, .requested = address(2u)}).yours, address(2u));
}

TEST_F(DhcpLeasesTest, TellsTheRestToADeviceWithAnAddressOfItsOwn) {
  const auto ack = ask({.type = kInform, .phone = 1u, .current = address(77u)});
  EXPECT_EQ(ack, (Answer{kAck, kNobody}));
  EXPECT_EQ(Bytes(ack.bytes.begin() + 12, ack.bytes.begin() + 16), (Bytes{192u, 168u, 4u, 77u}));
  EXPECT_EQ(ack.to, address(77u));
  EXPECT_FALSE(option(ack.bytes, 51u));
  EXPECT_TRUE(option(ack.bytes, 6u));
}

TEST_F(DhcpLeasesTest, NonsenseGetsNoAnswer) {
  const auto good = message({.type = kDiscover, .phone = 1u});
  for (auto size = std::size_t{0u}; size < good.size() - 1u; ++size) {
    if (size != 244u) {  // where the type ends, which would do
      EXPECT_EQ(give(Bytes{good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)}), Answer{}) << size;
    }
  }
  for (const auto at : {0u, 1u, 2u, 236u}) {
    auto bad = good;
    bad[at] ^= 0x10u;
    EXPECT_EQ(give(bad), Answer{}) << at;
  }
  auto too_long = good;
  too_long[245] = 200u;  // the name's length
  EXPECT_EQ(give(too_long), Answer{});
  EXPECT_EQ(ask({.type = 77u, .phone = 1u}), Answer{});
  auto long_address = Bytes{good.begin(), good.end() - 1};
  put(long_address, Bytes{50u, 5u, 192u, 168u, 4u, 5u, 0u});  // so it is no address
  EXPECT_EQ(give(long_address).yours, address(2u));
  auto long_server = message({.type = kRequest, .phone = 1u, .requested = address(2u)});
  long_server.pop_back();
  put(long_server, Bytes{54u, 5u, 10u, 0u, 0u, 1u, 0u});
  EXPECT_EQ(give(long_server).type, kAck);
  leases.clear();
  auto nobody = good;
  std::fill_n(nobody.begin() + 28, 6u, std::uint8_t{0u});
  EXPECT_EQ(give(nobody), Answer{});
  EXPECT_EQ(leases.active(now), 0u);
}

TEST(DhcpLeasesRoomTest, NeedsEightAddressesAfterItsOwn) {
  static_assert(DhcpLeases::has_room_after(kOwn));
  static_assert(DhcpLeases::has_room_after({{10u, 0u, 0u, 246u}}));
  static_assert(!DhcpLeases::has_room_after({{10u, 0u, 0u, 247u}}));
  static_assert(!DhcpLeases::has_room_after({{10u, 0u, 0u, 0u}}));
}

namespace {

constexpr auto kMac = std::array<std::uint8_t, 6>{0x28, 0xcd, 0xc1, 0x01, 0x02, 0x03};
constexpr auto kPhoneMac = std::array<std::uint8_t, 6>{2u, 0u, 0u, 0u, 0u, 1u};

std::uint32_t g_now_ms = 1000u;
bool g_up = false;
net::Link::Receiver g_receiver = nullptr;
std::vector<Bytes> g_sent;

constexpr auto kLink = net::Link{
    .address =
        []() noexcept {
          return kMac;
        },
    .up =
        []() noexcept {
          return g_up;
        },
    .send =
        [](std::span<const std::uint8_t> frame) noexcept {
          g_sent.emplace_back(frame.begin(), frame.end());
          return true;
        },
    .set_receiver =
        [](net::Link::Receiver receiver) noexcept {
          g_receiver = receiver;
        },
    .poll = []() noexcept {},
};

// From a phone, to everybody unless it says to whom.
Bytes udp_frame(const Bytes& dhcp, Ipv4Address from = {}, Ipv4Address to = kAll) {
  auto frame = Bytes{};
  if (to == kAll) {
    put(frame, Bytes(6u, 0xffu));
  } else {
    put(frame, kMac);
  }
  put(frame, kPhoneMac);
  const auto size = static_cast<std::uint16_t>(28u + dhcp.size());
  auto header =
      Bytes{0x45u, 0u, static_cast<std::uint8_t>(size >> 8u), static_cast<std::uint8_t>(size), 0u, 0u, 0u, 0u, 64u, 17u,
            0u,    0u};
  put(header, from.octets);
  put(header, to.octets);
  auto sum = std::uint32_t{0u};
  for (auto i = std::size_t{0u}; i < header.size(); i += 2u) {
    sum += static_cast<std::uint32_t>(header[i] << 8u) | header[i + 1u];
  }
  sum = (sum & 0xffffu) + (sum >> 16u);
  sum = (sum & 0xffffu) + (sum >> 16u);
  header[10] = static_cast<std::uint8_t>(~sum >> 8u);
  header[11] = static_cast<std::uint8_t>(~sum);
  put(frame, Bytes{0x08u, 0x00u});
  put(frame, header);
  const auto udp = static_cast<std::uint16_t>(8u + dhcp.size());
  put(frame, Bytes{0u, 68u, 0u, 67u, static_cast<std::uint8_t>(udp >> 8u), static_cast<std::uint8_t>(udp), 0u, 0u});
  put(frame, dhcp);
  return frame;
}

}  // namespace

extern "C" std::uint32_t sys_now(void) { return g_now_ms; }
extern "C" unsigned int consulate_lwip_rand(void) {
  static auto value = 1u;
  value = value * 1'103'515'245u + 12'345u;
  return value >> 8u;
}

TEST(AccessPointTest, ServesAPhoneThatHasNoAddressYet) {
  auto dhcp = net::DhcpServer{};
  EXPECT_EQ(dhcp.start().error(), NetError::NotReady);
  for (const auto bad : {Ipv4Address{}, address(0u), address(255u), Ipv4Address{{0u, 1u, 2u, 3u}},
                         Ipv4Address{{127u, 0u, 0u, 1u}}, Ipv4Address{{224u, 0u, 0u, 1u}}}) {
    EXPECT_EQ(Net::serve(kLink, "pico", bad).error(), NetError::InvalidArg);
  }
  ASSERT_TRUE(Net::serve(kLink, "pico", kOwn));
  Net::poll();
  EXPECT_FALSE(Net::config());  // the radio is not up
  g_up = true;
  Net::poll();
  const auto config = Net::config();
  ASSERT_TRUE(config);
  EXPECT_EQ(config->address, kOwn);
  EXPECT_EQ(config->gateway, kOwn);
  EXPECT_EQ(config->netmask, (Ipv4Address{{255u, 255u, 255u, 0u}}));
  ASSERT_TRUE(dhcp.start());

  g_sent.clear();
  // Longer than the usual, but not longer than allowed.
  auto discover = message({.type = kDiscover, .phone = 1u, .name = Bytes(200u, 0x42u)});
  discover.resize(548u);
  g_receiver(udp_frame(discover));
  Net::poll();
  dhcp.update(g_now_ms * 1000u);
  ASSERT_EQ(g_sent.size(), 1u);
  const auto& frame = g_sent[0];
  ASSERT_EQ(frame.size(), 14u + 28u + 240u + 33u + 2u + 200u + 1u);
  EXPECT_EQ(Bytes(frame.begin(), frame.begin() + 6), Bytes(6u, 0xffu));
  EXPECT_EQ(Bytes(frame.begin() + 26, frame.begin() + 34), (Bytes{192u, 168u, 4u, 1u, 255u, 255u, 255u, 255u}));
  EXPECT_EQ(Bytes(frame.begin() + 34, frame.begin() + 38), (Bytes{0u, 67u, 0u, 68u}));
  EXPECT_EQ(option(std::span{frame}.subspan(42u), 53u), Bytes{kOffer});

  // It takes the address, and later asks again from there: the answer comes to that address only.
  const auto tell = [&](const Bytes& packet) {
    g_sent.clear();
    g_receiver(packet);
    Net::poll();
    dhcp.update(g_now_ms * 1000u);
  };
  tell(udp_frame(message({.type = kRequest, .phone = 1u, .requested = address(2u), .server = kOwn})));
  EXPECT_EQ(dhcp.active(g_now_ms * 1000u), 1u);
  tell(udp_frame(message({.type = kRequest, .phone = 1u, .current = address(2u)}), address(2u), kOwn));
  ASSERT_EQ(g_sent.size(), 1u);
  ASSERT_EQ(g_sent[0].size(), 42u);  // it asks for the hardware address first
  auto arp = Bytes{};
  put(arp, kMac);
  put(arp, kPhoneMac);
  put(arp, Bytes{0x08u, 0x06u, 0u, 1u, 0x08u, 0u, 6u, 4u, 0u, 2u});
  put(arp, kPhoneMac);
  put(arp, address(2u).octets);
  put(arp, kMac);
  put(arp, kOwn.octets);
  tell(arp);
  ASSERT_EQ(g_sent.size(), 1u);
  EXPECT_TRUE(std::equal(kPhoneMac.begin(), kPhoneMac.end(), g_sent[0].begin()));
  EXPECT_EQ(Bytes(g_sent[0].begin() + 30, g_sent[0].begin() + 34), (Bytes{192u, 168u, 4u, 2u}));
  EXPECT_EQ(option(std::span{g_sent[0]}.subspan(42u), 53u), Bytes{kAck});

  // Starting it again changes nothing.
  const auto again = dhcp.start();
  ASSERT_FALSE(again);
  EXPECT_EQ(again.error(), NetError::Busy);
  EXPECT_EQ(dhcp.active(g_now_ms * 1000u), 1u);
  EXPECT_TRUE(Net::serve(kLink, "pico", kOwn));
  EXPECT_EQ(Net::start(kLink, "pico").error(), NetError::Busy);

  // It asks for no address itself, and has none while the radio is off.
  g_sent.clear();
  for (auto i = 0; i < 1000; ++i) {
    g_now_ms += 10u;
    Net::poll();
  }
  EXPECT_TRUE(g_sent.empty());
  g_up = false;
  Net::poll();
  EXPECT_FALSE(Net::config());
}

TEST(AccessPointTest, AnAddressWithoutRoomAfterItHasNoServer) {
  g_up = true;
  Net::poll();
  if (Net::config()) {
    GTEST_SKIP() << "lwIP is set up already";
  }
  ASSERT_TRUE(Net::serve(kLink, "pico", {{10u, 0u, 0u, 250u}}));
  Net::poll();
  auto dhcp = net::DhcpServer{};
  const auto started = dhcp.start();
  ASSERT_FALSE(started);
  EXPECT_EQ(started.error(), NetError::InvalidArg);
}
