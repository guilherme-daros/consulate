// The real lwIP with the firmware's configuration. The test is the radio, the router and the clock.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

#include "rp2040/net/Net.hpp"

namespace {

using Bytes = std::vector<std::uint8_t>;
using rp2040::net::Ipv4Address;
using rp2040::net::Net;
using rp2040::wifi::Cyw43;
using rp2040::wifi::Cyw43Error;
using rp2040::wifi::JoinStatus;

constexpr auto kMac = std::array<std::uint8_t, 6>{0x28, 0xcd, 0xc1, 0x01, 0x02, 0x03};
constexpr auto kRouterMac = std::array<std::uint8_t, 6>{0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
constexpr auto kAddress = std::array<std::uint8_t, 4>{192, 168, 7, 42};
constexpr auto kRouter = std::array<std::uint8_t, 4>{192, 168, 7, 1};

std::uint32_t g_now_ms = 1000u;
bool g_radio_on = false;
JoinStatus g_status = JoinStatus::Idle;
Cyw43::FrameReceiver g_receiver = nullptr;
std::vector<Bytes> g_sent;

void put(Bytes& out, std::initializer_list<int> bytes) {
  for (const auto byte : bytes) {
    out.push_back(static_cast<std::uint8_t>(byte));
  }
}
void put(Bytes& out, std::span<const std::uint8_t> bytes) { out.insert(out.end(), bytes.begin(), bytes.end()); }

std::uint16_t checksum(std::span<const std::uint8_t> data) {
  auto sum = std::uint32_t{0u};
  for (auto i = std::size_t{0u}; i < data.size(); ++i) {
    sum += i % 2u == 0u ? std::uint32_t{data[i]} << 8u : data[i];
  }
  while ((sum >> 16u) != 0u) {
    sum = (sum & 0xffffu) + (sum >> 16u);
  }
  return static_cast<std::uint16_t>(~sum);
}

void store(std::span<std::uint8_t> at, std::uint16_t value) {
  at[0] = static_cast<std::uint8_t>(value >> 8u);
  at[1] = static_cast<std::uint8_t>(value);
}

// An Ethernet frame from the router.
Bytes ip_frame(std::uint8_t protocol, std::span<const std::uint8_t> payload) {
  auto frame = Bytes{};
  put(frame, kMac);
  put(frame, kRouterMac);
  put(frame, {0x08, 0x00, 0x45, 0, 0, 0, 0, 0, 0, 0, 64, protocol, 0, 0});
  put(frame, kRouter);
  put(frame, kAddress);
  store(std::span{frame}.subspan(16u), static_cast<std::uint16_t>(20u + payload.size()));
  store(std::span{frame}.subspan(24u), checksum(std::span{frame}.subspan(14u, 20u)));
  put(frame, payload);
  return frame;
}

// The router's answer to a DHCP message: an offer (2) or an acknowledgement (5).
Bytes dhcp_reply(const Bytes& request, std::uint8_t type) {
  const auto bootp = std::span{request}.subspan(42u);
  auto udp = Bytes{};
  put(udp, {0, 67, 0, 68, 0, 0, 0, 0});  // a checksum of 0: none
  put(udp, {2, 1, 6, 0});
  put(udp, bootp.subspan(4u, 4u));  // the transaction
  udp.resize(8u + 16u);
  put(udp, kAddress);
  udp.resize(8u + 28u);
  put(udp, kMac);
  udp.resize(8u + 236u);
  put(udp, {99, 130, 83, 99, 53, 1, type, 54, 4});
  put(udp, kRouter);
  put(udp, {51, 4, 0, 0, 14, 16, 1, 4, 255, 255, 255, 0, 3, 4});
  put(udp, kRouter);
  put(udp, {6, 4, 9, 9, 9, 9, 255});
  store(std::span{udp}.subspan(4u), static_cast<std::uint16_t>(udp.size()));
  return ip_frame(17u, udp);
}

[[nodiscard]] int dhcp_type(const Bytes& frame) {
  if (frame.size() < 285u || frame[12] != 8u || frame[13] != 0u || frame[23] != 17u || frame[37] != 67u) {
    return 0;
  }
  return frame[42u + 236u + 4u + 2u];  // lwIP puts this option first
}

// Runs the main loop for a while, with a DHCP server on the network if asked for.
void run(std::uint32_t ms, bool dhcp_server) {
  auto seen = g_sent.size();
  for (auto elapsed = 0u; elapsed < ms; elapsed += 10u) {
    g_now_ms += 10u;
    Net::poll();
    for (; seen < g_sent.size(); ++seen) {
      const auto type = dhcp_type(g_sent[seen]);
      if (dhcp_server && (type == 1 || type == 3)) {
        g_receiver(dhcp_reply(g_sent[seen], type == 1 ? 2u : 5u));
      }
    }
  }
}

Bytes echo_request(std::size_t size) {
  auto icmp = Bytes{8, 0, 0, 0, 0x12, 0x34, 0, 1};
  while (icmp.size() < 8u + size) {
    icmp.push_back(static_cast<std::uint8_t>(icmp.size()));
  }
  store(std::span{icmp}.subspan(2u), checksum(icmp));
  return ip_frame(1u, icmp);
}

Bytes arp_request() {
  auto frame = Bytes(6u, 0xffu);
  put(frame, kRouterMac);
  put(frame, {0x08, 0x06, 0, 1, 8, 0, 6, 4, 0, 1});
  put(frame, kRouterMac);
  put(frame, kRouter);
  put(frame, {0, 0, 0, 0, 0, 0});
  put(frame, kAddress);
  return frame;
}

class Rp2040NetTest : public testing::Test {
 protected:
  void SetUp() override {
    g_radio_on = true;
    ASSERT_TRUE(Net::start("consulate"));
    g_status = JoinStatus::Idle;
    run(10u, false);
    g_sent.clear();
  }

  static void join() {
    g_status = JoinStatus::Joined;
    run(5000u, true);
    ASSERT_TRUE(Net::config().has_value());
    g_receiver(arp_request());  // so that lwIP knows the router, and need not ask before it can answer
    run(10u, false);
    g_sent.clear();
  }
};

}  // namespace

extern "C" std::uint32_t sys_now(void) { return g_now_ms; }
extern "C" unsigned int consulate_lwip_rand(void) { return 0x12345678u; }

namespace rp2040::wifi {
bool Cyw43::started() noexcept { return g_radio_on; }
void Cyw43::poll() noexcept {}
JoinStatus Cyw43::join_status() noexcept { return g_status; }
std::array<std::uint8_t, 6> Cyw43::mac_address() noexcept { return kMac; }
void Cyw43::set_receiver(FrameReceiver receiver) noexcept { g_receiver = receiver; }
std::expected<void, Cyw43Error> Cyw43::send_frame(std::span<const std::uint8_t> frame) noexcept {
  g_sent.emplace_back(frame.begin(), frame.end());
  return {};
}
}  // namespace rp2040::wifi

TEST_F(Rp2040NetTest, AsksForNothingUntilJoined) {
  run(5000u, true);
  EXPECT_TRUE(g_sent.empty());
  EXPECT_FALSE(Net::config());
}

TEST_F(Rp2040NetTest, GetsAnAddressAndLosesItWithTheNetwork) {
  g_status = JoinStatus::Joined;
  run(5000u, true);
  const auto config = Net::config();
  ASSERT_TRUE(config);
  EXPECT_EQ(config->address, (Ipv4Address{kAddress}));
  EXPECT_EQ(config->netmask, (Ipv4Address{{255, 255, 255, 0}}));
  EXPECT_EQ(config->gateway, (Ipv4Address{kRouter}));
  EXPECT_EQ(config->dns, (Ipv4Address{{9, 9, 9, 9}}));
  g_status = JoinStatus::Idle;
  run(10u, false);
  EXPECT_FALSE(Net::config());
  join();  // and again
}

TEST_F(Rp2040NetTest, KeepsAskingWhileNobodyAnswers) {
  g_status = JoinStatus::Joined;
  run(20000u, false);
  EXPECT_FALSE(Net::config());
  EXPECT_GE(std::ranges::count_if(g_sent, [](const auto& frame) { return dhcp_type(frame) != 0; }), 3);
  run(70000u, true);
  EXPECT_TRUE(Net::config());
}

TEST_F(Rp2040NetTest, AnswersArpAndPings) {
  join();
  g_receiver(arp_request());
  run(10u, false);
  ASSERT_EQ(g_sent.size(), 1u);
  EXPECT_EQ(g_sent[0][21], 2u);  // a reply
  EXPECT_TRUE(std::ranges::equal(std::span{g_sent[0]}.subspan(22u, 6u), kMac));

  for (const auto size : {std::size_t{0u}, std::size_t{56u}, std::size_t{1472u}}) {  // the last fills a frame
    g_sent.clear();
    const auto request = echo_request(size);
    g_receiver(request);
    EXPECT_TRUE(g_sent.empty());  // not from inside the driver
    run(10u, false);
    ASSERT_EQ(g_sent.size(), 1u);
    const auto reply = std::span<const std::uint8_t>{g_sent[0]};
    ASSERT_EQ(reply.size(), request.size());
    EXPECT_TRUE(std::ranges::equal(reply.first(6u), kRouterMac));
    EXPECT_EQ(checksum(reply.subspan(14u, 20u)), 0u);
    EXPECT_EQ(reply[34], 0u);  // echo reply
    EXPECT_EQ(checksum(reply.subspan(34u)), 0u);
    EXPECT_TRUE(std::ranges::equal(reply.subspan(38u), std::span{request}.subspan(38u)));
  }
}

TEST_F(Rp2040NetTest, AFloodIsDroppedAndLeavesNothingBehind) {
  join();
  const auto before = Net::counters();
  for (auto round = 0; round < 20; ++round) {
    for (auto i = 0; i < 40; ++i) {
      g_receiver(echo_request(1000u));
    }
    run(10u, false);
  }
  const auto after = Net::counters();
  EXPECT_GT(after.dropped, before.dropped);
  EXPECT_EQ(after.received - before.received + after.dropped - before.dropped, 800u);
  EXPECT_EQ(after.sent - before.sent, after.received - before.received);  // every one kept was answered
}

TEST_F(Rp2040NetTest, NonsenseIsIgnored) {
  join();
  g_receiver(Bytes{});
  g_receiver(Bytes(5u, 0xffu));
  g_receiver(Bytes(1515u, 0xffu));
  auto cut = echo_request(56u);
  cut.resize(30u);
  g_receiver(cut);
  run(100u, false);
  EXPECT_TRUE(g_sent.empty());
  g_receiver(echo_request(56u));
  run(10u, false);
  ASSERT_EQ(g_sent.size(), 1u);
  EXPECT_EQ(g_sent[0].size(), 14u + 20u + 8u + 56u);  // the answer to the ping
}
