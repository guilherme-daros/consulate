// The real lwIP with the firmware's configuration. The test is the radio, the router and the clock.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../demo/ota_wifi/OtaServer.hpp"
#include "../../demo/wifi_station/LedPage.hpp"
#include "net/HttpGet.hpp"
#include "net/Net.hpp"
#include "net/Sockets.hpp"
#include "rp2040/boot/OtaReceiver.hpp"

namespace {

using Bytes = std::vector<std::uint8_t>;
using net::Ipv4Address;
using net::Net;
using net::NetError;
using net::TcpListener;
using net::TcpSocket;
using net::UdpSocket;

constexpr auto kMac = std::array<std::uint8_t, 6>{0x28, 0xcd, 0xc1, 0x01, 0x02, 0x03};
constexpr auto kRouterMac = std::array<std::uint8_t, 6>{0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
constexpr auto kAddress = std::array<std::uint8_t, 4>{192, 168, 7, 42};
constexpr auto kRouter = std::array<std::uint8_t, 4>{192, 168, 7, 1};
constexpr auto kDns = std::array<std::uint8_t, 4>{9, 9, 9, 9};

std::uint32_t g_now_ms = 1000u;
bool g_radio_on = false;
bool g_up = false;
int g_link_polls = 0;
net::Link::Receiver g_receiver = nullptr;
std::vector<Bytes> g_sent;

constexpr auto kLink = net::Link{
    .address =
        []() noexcept {
          return g_radio_on ? kMac : std::array<std::uint8_t, 6>{};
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
    .poll =
        []() noexcept {
          ++g_link_polls;
        },
};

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

// An Ethernet frame from the router, or one that it passes on.
Bytes ip_frame(std::uint8_t protocol, std::span<const std::uint8_t> payload,
               std::span<const std::uint8_t> source = kRouter) {
  auto frame = Bytes{};
  put(frame, kMac);
  put(frame, kRouterMac);
  put(frame, {0x08, 0x00, 0x45, 0, 0, 0, 0, 0, 0, 0, 64, protocol, 0, 0});
  put(frame, source);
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

[[nodiscard]] std::uint32_t load(const Bytes& frame, std::size_t at, std::size_t size) {
  auto value = std::uint32_t{0u};
  for (auto i = std::size_t{0u}; i < size; ++i) {
    value = value << 8u | frame.at(at + i);
  }
  return value;
}

Bytes udp_frame(std::uint16_t from, std::uint16_t to, std::span<const std::uint8_t> payload,
                std::span<const std::uint8_t> source = kRouter) {
  auto udp = Bytes(8u);  // no checksum
  store(udp, from);
  store(std::span{udp}.subspan(2u), to);
  store(std::span{udp}.subspan(4u), static_cast<std::uint16_t>(8u + payload.size()));
  put(udp, payload);
  return ip_frame(17u, udp, source);
}

std::span<const std::byte> as_bytes(std::string_view text) { return std::as_bytes(std::span{text}); }
std::span<const std::uint8_t> as_octets(std::string_view text) {
  return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

std::string read_all(TcpSocket& socket, std::size_t step) {
  auto out = std::string{};
  auto buffer = std::vector<std::byte>(step);
  while (const auto size = socket.read(buffer)) {
    out.append(reinterpret_cast<const char*>(buffer.data()), size);
  }
  return out;
}

// The other end of a TCP connection, on the router.
class Server {
 public:
  static constexpr auto kFin = std::uint8_t{0x01};
  static constexpr auto kSyn = std::uint8_t{0x02};
  static constexpr auto kRst = std::uint8_t{0x04};
  static constexpr auto kAck = std::uint8_t{0x10};
  static constexpr auto kPort = std::uint16_t{80u};

  Server() = default;
  // As a client instead, with a port of its own.
  Server(std::uint16_t own_port, std::uint16_t board_port) : own_port_{own_port}, port_{board_port} {}

  // Takes what the board has sent here since the last time.
  void take() {
    for (const auto& frame : g_sent) {
      if (!is_mine(frame)) {
        continue;
      }
      port_ = static_cast<std::uint16_t>(load(frame, 34u, 2u));
      flags = frame[47];
      const auto start = 34u + std::size_t{frame[46]} / 16u * 4u;
      const auto end = 14u + load(frame, 16u, 2u);
      const auto sequence = load(frame, 38u, 4u);
      window = load(frame, 48u, 2u);
      if ((flags & kSyn) != 0u) {
        next_ = sequence + 1u;
      } else if (sequence == next_) {
        text.append(frame.begin() + static_cast<std::ptrdiff_t>(start),
                    frame.begin() + static_cast<std::ptrdiff_t>(end));
        next_ += static_cast<std::uint32_t>(end - start) + ((flags & kFin) != 0u ? 1u : 0u);
      }
    }
    std::erase_if(g_sent, [this](const Bytes& frame) {
      return is_mine(frame);
    });
  }

  void send(std::uint8_t with, std::string_view data = {}) {
    auto tcp = Bytes(20u);
    store(tcp, own_port_);
    store(std::span{tcp}.subspan(2u), port_);
    store32(std::span{tcp}.subspan(4u), sequence_);
    store32(std::span{tcp}.subspan(8u), next_);
    tcp[12] = 0x50u;
    tcp[13] = with;
    store(std::span{tcp}.subspan(14u), 8000u);
    put(tcp, as_octets(data));
    auto whole = Bytes{};  // with the addresses, for the checksum
    put(whole, kRouter);
    put(whole, kAddress);
    put(whole, {0, 6, static_cast<int>(tcp.size() >> 8u), static_cast<int>(tcp.size() & 0xffu)});
    put(whole, tcp);
    store(std::span{tcp}.subspan(16u), checksum(whole));
    g_receiver(ip_frame(6u, tcp));
    sequence_ += static_cast<std::uint32_t>(data.size()) + ((with & (kSyn | kFin)) != 0u ? 1u : 0u);
  }

  std::string text;  // from the board
  std::uint8_t flags{0u};
  std::uint32_t window{0u};

 private:
  [[nodiscard]] bool is_mine(const Bytes& frame) const {
    return frame[12] == 8u && frame[13] == 0u && frame[23] == 6u && load(frame, 36u, 2u) == own_port_;
  }

  static void store32(std::span<std::uint8_t> at, std::uint32_t value) {
    store(at, static_cast<std::uint16_t>(value >> 16u));
    store(at.subspan(2u), static_cast<std::uint16_t>(value));
  }

  std::uint32_t sequence_{5000u};
  std::uint32_t next_{0u};
  std::uint16_t own_port_{kPort};
  std::uint16_t port_{0u};
};

void connect(TcpSocket& socket, Server& server) {
  ASSERT_TRUE(socket.connect({kRouter}, Server::kPort));
  EXPECT_EQ(socket.state(), TcpSocket::State::Connecting);
  run(10u, false);
  server.take();
  ASSERT_EQ(server.flags, Server::kSyn);
  server.send(Server::kSyn | Server::kAck);
  run(10u, false);
  ASSERT_TRUE(socket.connected());
}

// Connects to the board as a client.
void call(Server& client) {
  client.send(Server::kSyn);
  run(10u, false);
  client.take();
  ASSERT_EQ(client.flags, Server::kSyn | Server::kAck);
  client.send(Server::kAck);
  run(10u, false);
}

// The answer to a DNS query: an address, or that there is no such name.
Bytes dns_reply(const Bytes& query, std::optional<std::array<std::uint8_t, 4>> address) {
  const auto question = std::span{query}.subspan(42u);
  auto reply = Bytes{};
  put(reply, question.first(2u));
  put(reply, {0x81, address ? 0x80 : 0x83, 0, 1, 0, address ? 1 : 0, 0, 0, 0, 0});
  put(reply, question.subspan(12u));
  if (address) {
    put(reply, {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4});
    put(reply, *address);
  }
  return udp_frame(53u, static_cast<std::uint16_t>(load(query, 34u, 2u)), reply, kDns);
}

[[nodiscard]] std::optional<Bytes> dns_query() {
  for (const auto& frame : g_sent) {
    if (frame[23] == 17u && load(frame, 36u, 2u) == 53u) {
      return frame;
    }
  }
  return std::nullopt;
}

class NetTest : public testing::Test {
 protected:
  void SetUp() override {
    if (!g_radio_on) {  // once, as lwIP cannot be stopped
      EXPECT_EQ(Net::start(kLink, "consulate").error(), NetError::NoInterface);
      Net::poll();  // does nothing yet
      EXPECT_EQ(g_link_polls, 0);
      g_radio_on = true;
    }
    ASSERT_TRUE(Net::start(kLink, "consulate"));
    g_up = false;
    run(600'000u, false);  // lwIP lives on between tests: let it give up on what the last one left
    g_sent.clear();
  }

  static void join() {
    g_up = true;
    run(5000u, true);
    ASSERT_TRUE(Net::config().has_value());
    g_receiver(arp_request());  // so that lwIP knows the router, and need not ask before it can answer
    run(10u, false);
    g_sent.clear();
  }
};

}  // namespace

extern "C" std::uint32_t sys_now(void) { return g_now_ms; }
extern "C" unsigned int consulate_lwip_rand(void) {
  static auto value = 1u;  // the same every time, but never constant: lwIP tries until it hits a free port
  value = value * 1'103'515'245u + 12'345u;
  return value >> 8u;
}

TEST_F(NetTest, AsksForNothingUntilJoined) {
  const auto served = Net::serve(kLink, "pico");
  ASSERT_FALSE(served);
  EXPECT_EQ(served.error(), NetError::Busy);  // it has been started the other way
  run(5000u, true);
  EXPECT_TRUE(g_sent.empty());
  EXPECT_FALSE(Net::config());
}

TEST_F(NetTest, GetsAnAddressAndLosesItWithTheNetwork) {
  g_up = true;
  run(5000u, true);
  const auto config = Net::config();
  ASSERT_TRUE(config);
  EXPECT_EQ(config->address, (Ipv4Address{kAddress}));
  EXPECT_EQ(config->netmask, (Ipv4Address{{255, 255, 255, 0}}));
  EXPECT_EQ(config->gateway, (Ipv4Address{kRouter}));
  EXPECT_EQ(config->dns, (Ipv4Address{{9, 9, 9, 9}}));
  g_up = false;
  run(10u, false);
  EXPECT_FALSE(Net::config());
  join();  // and again
}

TEST_F(NetTest, KeepsAskingWhileNobodyAnswers) {
  g_up = true;
  run(20000u, false);
  EXPECT_FALSE(Net::config());
  EXPECT_GE(std::ranges::count_if(g_sent,
                                  [](const auto& frame) {
                                    return dhcp_type(frame) != 0;
                                  }),
            3);
  run(70000u, true);
  EXPECT_TRUE(Net::config());
}

TEST_F(NetTest, AnswersArpAndPings) {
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

TEST_F(NetTest, AFloodIsDroppedAndLeavesNothingBehind) {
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

TEST_F(NetTest, NonsenseIsIgnored) {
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

TEST_F(NetTest, TcpSendsAndReceivesUntilTheServerIsDone) {
  join();
  auto server = Server{};
  auto socket = TcpSocket{};
  connect(socket, server);
  EXPECT_EQ(socket.write(as_bytes("GET /")), 5u);
  socket.flush();
  run(10u, false);
  server.take();
  EXPECT_EQ(server.text, "GET /");

  server.send(Server::kAck, "Hello, ");
  server.send(Server::kAck, "world");
  server.send(Server::kAck | Server::kFin);
  run(10u, false);
  EXPECT_FALSE(socket.finished());  // not before it has been read
  EXPECT_EQ(socket.read_byte(), std::uint8_t{'H'});
  EXPECT_EQ(read_all(socket, 3u), "ello, world");
  EXPECT_TRUE(socket.finished());
  EXPECT_FALSE(socket.error());
  socket.close();
  run(10u, false);
  server.take();
  EXPECT_NE(server.flags & Server::kFin, 0);
  server.send(Server::kAck);
  EXPECT_EQ(socket.state(), TcpSocket::State::Closed);
}

TEST_F(NetTest, TcpHoldsTheServerBackUntilTheDataIsRead) {
  join();
  auto server = Server{};
  auto socket = TcpSocket{};
  connect(socket, server);
  const auto full = server.window;
  const auto block = std::string(1000u, 'x');
  for (auto i = 0; i < 4; ++i) {
    server.send(Server::kAck, block);
    run(300u, false);
  }
  server.take();
  EXPECT_EQ(server.window, full - 4000u);
  EXPECT_EQ(read_all(socket, 256u).size(), 4000u);
  run(300u, false);
  server.take();
  EXPECT_GT(server.window, full - 1460u);  // lwIP does not announce less than a quarter
}

TEST_F(NetTest, TcpTakesOnlyWhatFits) {
  join();
  auto server = Server{};
  auto socket = TcpSocket{};
  EXPECT_EQ(socket.write(as_bytes("early")), 0u);
  connect(socket, server);
  const auto much = std::string(20000u, 'y');
  const auto taken = socket.write(as_bytes(much));
  EXPECT_GT(taken, 1000u);
  EXPECT_LT(taken, much.size());
  socket.flush();
  for (auto i = 0; i < 40 && server.text.size() < taken; ++i) {
    run(10u, false);
    server.take();
    server.send(Server::kAck);
  }
  EXPECT_EQ(server.text.size(), taken);
  run(10u, false);
  EXPECT_GT(socket.write(as_bytes(much)), 1000u);
}

TEST_F(NetTest, TcpSaysWhyItFailed) {
  join();
  auto server = Server{};
  auto socket = TcpSocket{};
  ASSERT_TRUE(socket.connect({kRouter}, Server::kPort));
  EXPECT_EQ(socket.connect({kRouter}, Server::kPort).error(), NetError::Busy);
  run(10u, false);
  server.take();
  server.send(Server::kRst | Server::kAck);
  run(10u, false);
  EXPECT_EQ(socket.state(), TcpSocket::State::Closed);
  EXPECT_EQ(socket.error(), NetError::Refused);

  auto second = Server{};
  connect(socket, second);  // the same socket again
  EXPECT_FALSE(socket.error());
  second.send(Server::kAck, "last words");
  second.send(Server::kRst | Server::kAck);
  run(10u, false);
  EXPECT_EQ(socket.error(), NetError::Lost);
  EXPECT_FALSE(socket.finished());
  EXPECT_EQ(read_all(socket, 64u), "last words");
  EXPECT_TRUE(socket.finished());

  ASSERT_TRUE(socket.connect({kRouter}, Server::kPort));
  run(120'000u, false);  // nobody answers
  EXPECT_EQ(socket.error(), NetError::NoAnswer);
}

TEST_F(NetTest, AbortFreesTheConnectionOfAServerThatIsGone) {
  join();
  for (auto i = 0; i < 20; ++i) {  // lwIP has eight
    auto server = Server{};
    auto socket = TcpSocket{};
    connect(socket, server);
    EXPECT_GT(socket.write(as_bytes(std::string(2000u, 'z'))), 0u);
    socket.flush();
    run(10u, false);
    g_sent.clear();
    socket.abort();
    server.take();
    EXPECT_NE(server.flags & Server::kRst, 0);
    EXPECT_EQ(socket.state(), TcpSocket::State::Closed);
  }
}

TEST_F(NetTest, ALostConnectionIsNoticed) {
  join();
  auto server = Server{};
  auto socket = TcpSocket{};
  connect(socket, server);
  socket.write(as_bytes("anyone?"));
  socket.flush();
  run(300'000u, false);
  EXPECT_EQ(socket.error(), NetError::Lost);
}

TEST_F(NetTest, SocketsAreGivenBack) {
  join();
  for (auto i = 0; i < 50; ++i) {
    auto server = Server{};
    auto socket = TcpSocket{};
    connect(socket, server);
    server.send(Server::kAck, "never read");
    run(10u, false);
    auto udp = UdpSocket{};
    ASSERT_TRUE(udp.open(7000u));
    g_receiver(udp_frame(1u, 7000u, as_octets("never read")));
    run(10u, false);
    g_sent.clear();
  }
}

TEST_F(NetTest, UdpSendsAndReceives) {
  join();
  auto socket = UdpSocket{};
  EXPECT_EQ(socket.send({kRouter}, 123u, as_bytes("x")).error(), NetError::NotReady);
  ASSERT_TRUE(socket.open(7000u));
  auto other = UdpSocket{};
  EXPECT_EQ(other.open(7000u).error(), NetError::Busy);
  ASSERT_TRUE(socket.send({kRouter}, 123u, as_bytes("ping")));
  ASSERT_EQ(g_sent.size(), 1u);
  EXPECT_EQ(load(g_sent[0], 34u, 2u), 7000u);
  EXPECT_EQ(load(g_sent[0], 36u, 2u), 123u);
  EXPECT_TRUE(std::ranges::equal(std::span{g_sent[0]}.subspan(42u), as_octets("ping")));

  auto buffer = std::array<std::byte, 4>{};
  EXPECT_FALSE(socket.receive(buffer));
  for (const auto* text : {"one", "two and more", "3", "4", "one too many"}) {
    g_receiver(udp_frame(123u, 7000u, as_octets(text)));
  }
  run(10u, false);
  const auto first = socket.receive(buffer);
  ASSERT_TRUE(first);
  EXPECT_EQ(first->address, (Ipv4Address{kRouter}));
  EXPECT_EQ(first->port, 123u);
  EXPECT_EQ(first->size, 3u);
  EXPECT_EQ(socket.receive(buffer)->size, 12u);  // cut off
  EXPECT_EQ(buffer[3], std::byte{' '});
  EXPECT_TRUE(socket.receive(buffer));
  EXPECT_TRUE(socket.receive(buffer));
  EXPECT_FALSE(socket.receive(buffer));
}

TEST_F(NetTest, PollsTheLink) {
  g_link_polls = 0;
  Net::poll();
  EXPECT_EQ(g_link_polls, 1);
}

TEST_F(NetTest, LooksNamesUp) {
  EXPECT_EQ(Net::start_lookup("example.com").error(), NetError::NotReady);
  join();
  EXPECT_EQ(Net::start_lookup("").error(), NetError::InvalidArg);
  ASSERT_TRUE(Net::start_lookup("10.1.2.3"));
  EXPECT_EQ(Net::lookup_result().value().value(), (Ipv4Address{{10, 1, 2, 3}}));

  ASSERT_TRUE(Net::start_lookup("example.com"));
  EXPECT_FALSE(Net::lookup_result());
  run(10u, false);
  auto query = dns_query();
  ASSERT_TRUE(query);
  g_receiver(dns_reply(*query, std::array<std::uint8_t, 4>{93, 184, 1, 2}));
  run(10u, false);
  EXPECT_EQ(Net::lookup_result().value().value(), (Ipv4Address{{93, 184, 1, 2}}));

  g_sent.clear();
  ASSERT_TRUE(Net::start_lookup("nowhere.example"));
  run(10u, false);
  query = dns_query();
  ASSERT_TRUE(query);
  g_receiver(dns_reply(*query, std::nullopt));
  run(10u, false);
  EXPECT_EQ(Net::lookup_result().value().error(), NetError::NotFound);
}

TEST_F(NetTest, ALateAnswerIsNotTakenForTheNextLookup) {
  join();
  ASSERT_TRUE(Net::start_lookup("first.example"));
  run(10u, false);
  const auto query = dns_query();
  ASSERT_TRUE(query);
  ASSERT_TRUE(Net::start_lookup("second.example"));
  g_receiver(dns_reply(*query, kRouter));
  run(10u, false);
  EXPECT_FALSE(Net::lookup_result());
  run(60'000u, false);
  EXPECT_EQ(Net::lookup_result().value().error(), NetError::NotFound);
}

TEST_F(NetTest, AListenerHandsOverAConnectionWithWhatItSent) {
  auto listener = TcpListener{};
  EXPECT_EQ(listener.listen(80u).error(), NetError::NotReady);
  join();
  EXPECT_EQ(listener.listen(0u).error(), NetError::InvalidArg);
  ASSERT_TRUE(listener.listen(80u));
  EXPECT_EQ(listener.listen(80u).error(), NetError::Busy);
  auto other = TcpListener{};
  EXPECT_EQ(other.listen(80u).error(), NetError::Busy);

  auto socket = TcpSocket{};
  EXPECT_FALSE(listener.accept(socket));
  auto client = Server{50000u, 80u};
  call(client);
  client.send(Server::kAck, "early");  // before it is accepted
  client.send(Server::kAck | Server::kFin);
  run(10u, false);
  ASSERT_TRUE(listener.accept(socket));
  EXPECT_TRUE(socket.connected());
  EXPECT_FALSE(socket.finished());
  EXPECT_EQ(read_all(socket, 64u), "early");
  EXPECT_TRUE(socket.finished());
  EXPECT_EQ(socket.write(as_bytes("bye")), 3u);
  socket.close();
  run(10u, false);
  client.take();
  EXPECT_EQ(client.text, "bye");
  EXPECT_NE(client.flags & Server::kFin, 0);
}

TEST_F(NetTest, AListenerTurnsAwayWhomItCannotKeep) {
  join();
  auto listener = TcpListener{};
  ASSERT_TRUE(listener.listen(80u));
  auto first = Server{50001u, 80u};
  auto second = Server{50002u, 80u};
  auto third = Server{50003u, 80u};
  call(first);
  call(second);
  call(third);
  third.take();
  EXPECT_NE(third.flags & Server::kRst, 0);

  auto socket = TcpSocket{};
  ASSERT_TRUE(listener.accept(socket));
  EXPECT_FALSE(listener.accept(socket));  // in use
  auto fourth = Server{50004u, 80u};
  call(fourth);  // there is room again
  fourth.take();
  EXPECT_EQ(fourth.flags & Server::kRst, 0);

  first.take();
  second.take();
  listener.close();
  run(10u, false);
  first.take();
  second.take();
  fourth.take();
  EXPECT_NE(fourth.flags & Server::kRst, 0);
  EXPECT_TRUE(socket.connected());  // accepted, so it stays
  EXPECT_TRUE(((first.flags | second.flags) & Server::kRst) != 0);
  EXPECT_FALSE(listener.listening());
  EXPECT_TRUE(listener.listen(80u));
}

TEST_F(NetTest, AClientLostWhileWaitingIsNotHandedOver) {
  join();
  auto listener = TcpListener{};
  ASSERT_TRUE(listener.listen(80u));
  auto client = Server{50005u, 80u};
  call(client);
  client.send(Server::kAck, "hello");
  client.send(Server::kRst | Server::kAck);
  run(10u, false);
  auto socket = TcpSocket{};
  EXPECT_FALSE(listener.accept(socket));
}

// Sends a request to the page and returns its answer.
std::string ask(demo::LedPage& page, bool& lit, std::uint16_t port, std::string_view request) {
  auto client = Server{port, 80u};
  call(client);
  for (const auto half : {request.substr(0u, request.size() / 2u), request.substr(request.size() / 2u)}) {
    client.send(Server::kAck, half);
    run(10u, false);
    page.update(g_now_ms * 1000ull, lit);
  }
  run(10u, false);
  client.take();
  EXPECT_NE(client.flags & Server::kFin, 0) << request;
  client.send(Server::kFin | Server::kAck);
  run(10u, false);
  return client.text;
}

// What OtaReceiver calls of an OtaUpdater. Erasing takes as long as it is told to.
struct FakeUpdater {
  bool open{false};
  int erased{0};
  std::uint32_t erase_ms{0u};

  void abort() noexcept { open = false; }
  [[nodiscard]] bool busy() const noexcept { return open; }
  [[nodiscard]] std::uint32_t session() const noexcept { return static_cast<std::uint32_t>(erased); }
  rp2040::boot::OtaStatus begin(std::span<const std::uint8_t, 64>, std::span<const std::uint32_t>) noexcept {
    ++erased;
    g_now_ms += erase_ms;
    open = true;
    return rp2040::boot::OtaStatus::Ok;
  }
  rp2040::boot::OtaStatus write(std::span<const std::uint8_t>) noexcept {
    return open ? rp2040::boot::OtaStatus::Ok : rp2040::boot::OtaStatus::BadState;
  }
  rp2040::boot::OtaStatus finish(std::span<const std::uint8_t, 64>, bool) noexcept {
    open = false;
    return rp2040::boot::OtaStatus::Ok;
  }
};

std::string ota_frame(char tag, std::size_t size = 0u) {
  return std::string{tag, static_cast<char>(size & 0xffu), static_cast<char>(size >> 8u)} + std::string(size, 'x');
}

class OtaServerTest : public NetTest {
 protected:
  using Receiver = rp2040::boot::OtaReceiver<FakeUpdater, 16u>;
  using OtaServer = demo::OtaServer<Receiver>;

  void SetUp() override {
    NetTest::SetUp();
    join();
    ASSERT_TRUE(server.start());
  }

  void serve(std::uint32_t ms = 20u) {
    for (auto elapsed = 0u; elapsed < ms; elapsed += 10u) {
      run(10u, false);
      server.update(g_now_ms * 1000ull);
    }
  }
  // Sends these bytes and returns what the board has said since the last time.
  std::string tell(Server& client, std::string_view bytes) {
    client.send(Server::kAck, bytes);
    serve();
    run(10u, false);
    client.take();
    client.send(Server::kAck);
    return std::exchange(client.text, {});
  }
  // Another client is served as if nothing had happened.
  void expect_ready(std::uint16_t port) {
    auto next = Server{port, OtaServer::kPort};
    call(next);
    EXPECT_EQ(tell(next, ota_frame('S')), "\xf2");  // BadOrder: no prefix is left
    EXPECT_EQ(tell(next, ota_frame('P', 64u)), std::string(1u, '\0'));
    EXPECT_EQ(tell(next, ota_frame('S')), std::string(1u, '\0'));
    EXPECT_TRUE(updater.open);
  }

  FakeUpdater updater{};
  Receiver receiver{updater};
  OtaServer server{receiver};
};

TEST_F(OtaServerTest, InstallsAndEndsWhenTheOtherSideCloses) {
  auto client = Server{53000u, OtaServer::kPort};
  call(client);
  const auto ok = std::string(1u, '\0');
  EXPECT_EQ(tell(client, ota_frame('P', 64u)), ok);
  EXPECT_EQ(tell(client, ota_frame('S')), ok);
  const auto piece = ota_frame('W', 512u);
  EXPECT_EQ(tell(client, std::string_view{piece}.substr(0u, 300u)), "");  // in two packets
  EXPECT_EQ(tell(client, std::string_view{piece}.substr(300u)), ok);
  EXPECT_EQ(tell(client, ota_frame('F', 65u)), ok);
  EXPECT_TRUE(receiver.installed());
  EXPECT_TRUE(server.serving());
  client.send(Server::kFin | Server::kAck);
  serve();
  EXPECT_FALSE(server.serving());
}

// The main loop may sleep between two updates, so one has to do for a frame that is longer than what is read at once.
TEST_F(OtaServerTest, AWholeFrameIsAnsweredInOneUpdate) {
  auto client = Server{53003u, OtaServer::kPort};
  call(client);
  tell(client, ota_frame('P', 64u));
  tell(client, ota_frame('S'));
  client.send(Server::kAck, ota_frame('W', 512u));
  run(10u, false);
  server.update(g_now_ms * 1000ull);
  run(10u, false);
  client.take();
  EXPECT_EQ(client.text, std::string(1u, '\0'));
}

TEST_F(OtaServerTest, WhoDoesNotWaitForTheReplyIsThrownOut) {
  auto client = Server{53001u, OtaServer::kPort};
  call(client);
  EXPECT_EQ(tell(client, ota_frame('P', 64u)), std::string(1u, '\0'));
  auto many = std::string{};
  for (auto i = 0; i < 100; ++i) {
    many += ota_frame('S');
  }
  tell(client, many);
  EXPECT_NE(client.flags & Server::kRst, 0);
  EXPECT_LE(updater.erased, 1);
  EXPECT_FALSE(updater.open);
  expect_ready(53002u);
}

TEST_F(OtaServerTest, ALostConnectionEndsTheUpdate) {
  for (const auto how : {Server::kRst, Server::kFin}) {
    const auto port = static_cast<std::uint16_t>(53010u + how);
    auto client = Server{port, OtaServer::kPort};
    call(client);
    tell(client, ota_frame('P', 64u));
    tell(client, ota_frame('S'));
    ASSERT_TRUE(updater.open);
    tell(client, "W");  // and half a frame
    client.send(static_cast<std::uint8_t>(how | Server::kAck));
    serve();
    EXPECT_FALSE(updater.open);
    EXPECT_FALSE(receiver.in_frame());
    EXPECT_FALSE(server.serving());
  }
  expect_ready(53020u);
}

TEST_F(OtaServerTest, OnlyWholeFramesCountAgainstTheSilence) {
  auto client = Server{53030u, OtaServer::kPort};
  call(client);
  tell(client, ota_frame('P', 64u));
  updater.erase_ms = 15'000u;  // longer than the limit, but that is not the client's silence
  EXPECT_EQ(tell(client, ota_frame('S')), std::string(1u, '\0'));
  serve(8'000u);
  EXPECT_EQ(tell(client, ota_frame('W', 4u)), std::string(1u, '\0'));
  serve(8'000u);
  EXPECT_TRUE(server.serving());
  tell(client, "W");  // a byte does not keep it
  serve(4'000u);
  EXPECT_FALSE(server.serving());
  EXPECT_FALSE(updater.open);
  updater.erase_ms = 0u;
  expect_ready(53031u);
}

TEST_F(NetTest, TheLedPageShowsAndSwitches) {
  join();
  auto page = demo::LedPage{};
  ASSERT_TRUE(page.start());
  auto lit = false;
  EXPECT_NE(ask(page, lit, 51000u, "GET / HTTP/1.1\r\nHost: pico\r\n\r\n").find("The LED is off"), std::string::npos);
  EXPECT_NE(ask(page, lit, 51001u, "POST /on HTTP/1.1\r\nContent-Length: 0\r\n\r\n").find("303"), std::string::npos);
  EXPECT_TRUE(lit);
  EXPECT_NE(ask(page, lit, 51002u, "GET / HTTP/1.1\r\n\r\n").find("The LED is on"), std::string::npos);
  EXPECT_NE(ask(page, lit, 51003u, "GET /off HTTP/1.1\r\n\r\n").find("404"), std::string::npos);
  EXPECT_TRUE(lit);  // only a POST switches
  EXPECT_NE(ask(page, lit, 51004u, "POST /off HTTP/1.1\r\n\r\n").find("303"), std::string::npos);
  EXPECT_FALSE(lit);
}

TEST_F(NetTest, SilentVisitorsDoNotBlockTheLedPageForLong) {
  join();
  auto page = demo::LedPage{};
  ASSERT_TRUE(page.start());
  auto lit = true;
  for (auto port = std::uint16_t{52000u}; port < 52003u; ++port) {  // all it serves at a time
    auto silent = Server{port, 80u};
    call(silent);
    page.update(g_now_ms * 1000ull, lit);
  }
  run(6000u, false);
  page.update(g_now_ms * 1000ull, lit);
  EXPECT_NE(ask(page, lit, 52010u, "GET / HTTP/1.1\r\n\r\n").find("The LED is on"), std::string::npos);
}

TEST_F(NetTest, FetchesAPartOfAFile) {
  join();
  auto http = net::HttpGet<net::LwipStack>{};
  ASSERT_TRUE(http.set_url("http://192.168.7.1/app.rpimg"));
  const auto now_us = [] {
    return std::uint64_t{g_now_ms} * 1000u;
  };
  const auto step = [&] {
    http.update(now_us());
    run(10u, false);
  };
  http.start(100u, 3000u, now_us());
  step();
  auto server = Server{};
  server.take();
  ASSERT_EQ(server.flags, Server::kSyn);
  server.send(Server::kSyn | Server::kAck);
  for (auto i = 0; i < 3; ++i) {
    step();
  }
  server.take();
  EXPECT_TRUE(server.text.starts_with("GET /app.rpimg HTTP/1.1\r\nHost: 192.168.7.1\r\nRange: bytes=100-3099\r\n"))
      << server.text;

  server.send(Server::kAck, "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes 100-3099/9000\r\n\r\n");
  auto got = std::string{};
  for (auto i = 0; i < 4; ++i) {
    if (i < 3) {
      server.send(Server::kAck, std::string(1000u, static_cast<char>('a' + i)));
    }
    step();
    auto buffer = std::array<std::byte, 700>{};
    while (const auto size = http.read(buffer, now_us())) {
      got.append(reinterpret_cast<const char*>(buffer.data()), size);
    }
  }
  EXPECT_EQ(got, std::string(1000u, 'a') + std::string(1000u, 'b') + std::string(1000u, 'c'));
  EXPECT_TRUE(http.finished());
  EXPECT_EQ(http.total(), 9000u);
  run(10u, false);
  server.take();
  EXPECT_NE(server.flags & Server::kRst, 0);  // so that nothing more comes, and the connection is free
}
