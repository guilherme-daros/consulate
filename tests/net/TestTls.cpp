// TlsSocket with the firmware's configuration of lwIP and mbedTLS. The network is a mirror: what the board sends to the
// router comes back as if the router had sent it, so the server is on the same lwIP.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "TestCertificates.hpp"
#include "mbedtls/chachapoly.h"
#include "mbedtls/entropy.h"
#include "mbedtls/hmac_drbg.h"
#include "mbedtls/pk.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "net/Net.hpp"
#include "net/Sockets.hpp"
#include "net/Tls.hpp"

// lwIP's own memory, whose header is not for the outside.
extern "C" void* mem_malloc(std::uint16_t size);
extern "C" void mem_free(void* memory);

namespace {

using Bytes = std::vector<std::uint8_t>;
using net::Net;
using net::NetError;
using net::TlsError;
using net::TlsSocket;

constexpr auto kMac = std::array<std::uint8_t, 6>{0x28, 0xcd, 0xc1, 0x01, 0x02, 0x03};
constexpr auto kAddress = std::array<std::uint8_t, 4>{192, 168, 7, 42};
constexpr auto kRouter = std::array<std::uint8_t, 4>{192, 168, 7, 1};
constexpr auto kRouterAddress = net::Ipv4Address{kRouter};
constexpr auto kPort = std::uint16_t{443u};

std::uint32_t g_now_ms = 1000u;
net::Link::Receiver g_receiver = nullptr;
std::vector<Bytes> g_sent;
bool g_random_works = true;
int g_allocations_left = -1;  // of the socket; no limit if negative
// From the first to the last byte that the socket's mbedTLS has ever used.
unsigned char* g_block_begin = nullptr;
unsigned char* g_block_end = nullptr;

constexpr auto kLink = net::Link{
    .address =
        []() noexcept {
          return kMac;
        },
    .up =
        []() noexcept {
          return true;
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

// The router's answer to a DHCP message.
Bytes dhcp_reply(const Bytes& request) {
  const auto type = request[42u + 236u + 4u + 2u];  // lwIP puts this option first
  auto reply = Bytes(42u + 236u);
  std::ranges::copy(kMac, reply.begin());
  constexpr auto kHead = std::array<std::uint8_t, 12>{0x08, 0x00, 0x45, 0, 0, 0, 0, 0, 0, 0, 64, 17};
  std::ranges::copy(kHead, reply.begin() + 12);
  std::ranges::copy(kRouter, reply.begin() + 26);
  std::ranges::copy(kAddress, reply.begin() + 30);
  reply[35] = 67u;
  reply[37] = 68u;
  reply[42] = 2u;
  reply[43] = 1u;
  reply[44] = 6u;
  std::copy_n(request.begin() + 46, 4, reply.begin() + 46);
  std::ranges::copy(kAddress, reply.begin() + 42 + 16);
  std::ranges::copy(kMac, reply.begin() + 42 + 28);
  for (const auto byte : {99,  130, 83,  99,  53, 1, type == 1u ? 2 : 5,
                          54,  4,   192, 168, 7,  1, 51,
                          4,   0,   0,   14,  16, 1, 4,
                          255, 255, 255, 0,   3,  4, 192,
                          168, 7,   1,   255}) {
    reply.push_back(static_cast<std::uint8_t>(byte));
  }
  const auto store = [&](std::size_t at, std::size_t value) {
    reply[at] = static_cast<std::uint8_t>(value >> 8u);
    reply[at + 1u] = static_cast<std::uint8_t>(value);
  };
  store(16u, reply.size() - 14u);
  store(38u, reply.size() - 34u);
  auto sum = std::uint32_t{0u};
  for (auto i = 14u; i < 34u; i += 2u) {
    sum += (std::uint32_t{reply[i]} << 8u) + reply[i + 1u];
  }
  store(24u, ~((sum >> 16u) + sum) & 0xffffu);
  return reply;
}

// What a TCP connection to the router's address looks like to a server here: the two addresses change places, which
// leaves the checksums as they are.
void reflect(Bytes frame) {
  const auto is_arp = frame.size() >= 42u && frame[12] == 8u && frame[13] == 6u;
  if (is_arp && std::equal(kRouter.begin(), kRouter.end(), frame.begin() + 38)) {
    frame[21] = 2u;  // an answer: the router has the board's own MAC address
    std::ranges::copy(kRouter, frame.begin() + 28);
    std::ranges::copy(kAddress, frame.begin() + 38);
    std::ranges::copy(kMac, frame.begin() + 32);
    std::ranges::copy(kMac, frame.begin());
    g_receiver(frame);
  } else if (frame.size() > 34u && frame[12] == 8u && frame[13] == 0u && frame[23] == 6u) {
    std::swap_ranges(frame.begin() + 26, frame.begin() + 30, frame.begin() + 30);
    g_receiver(frame);
  } else if (frame.size() > 285u && frame[23] == 17u && frame[37] == 67u) {
    g_receiver(dhcp_reply(frame));
  }
}

void turn() {
  g_now_ms += 10u;
  Net::poll();
  for (auto& frame : std::exchange(g_sent, {})) {
    reflect(std::move(frame));
  }
}

std::span<const std::byte> bytes(std::string_view text) { return std::as_bytes(std::span{text}); }

constexpr auto kRoots = std::array{net::Certificate{test_certificates::kRoot}};
constexpr auto kOtherRoots = std::array{net::Certificate{test_certificates::kOther}};
constexpr auto kBothRoots = std::array{kOtherRoots[0], kRoots[0]};

// 2026-07-01, 2025-12-31 23:59:59, and the ends of 2030-12-31.
constexpr auto kInTime = std::uint64_t{1'782'864'000u};
constexpr auto kTooEarly = std::uint64_t{1'767'225'599u};
constexpr auto kLastSecond = std::uint64_t{1'924'991'999u};

struct ServerKind {
  std::span<const unsigned char> certificate{test_certificates::kEcServer};
  std::span<const unsigned char> key{test_certificates::kEcServerKey};
  int cipher{0};                           // 0 = the server's choice
  std::span<const unsigned char> shown{};  // instead of `certificate`, if that is one that mbedTLS cannot use
};

constexpr auto kRsa = ServerKind{.certificate = test_certificates::kRsaServer, .key = test_certificates::kRsaServerKey};

constexpr auto kChaCha = ServerKind{.cipher = MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256};

// While one exists, mbedTLS takes its memory from the PC and not from the TlsSocket's block. See
// __wrap_mbedtls_calloc().
class PcMemory {
 public:
  PcMemory() { ++users; }
  ~PcMemory() { --users; }
  PcMemory(const PcMemory&) = delete;
  PcMemory& operator=(const PcMemory&) = delete;

  static inline int users = 0;
};

// An mbedTLS server.
class Server {
 public:
  explicit Server(const ServerKind& kind) {
    const auto memory = PcMemory{};
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config_);
    mbedtls_hmac_drbg_init(&random_);
    mbedtls_entropy_init(&entropy_);
    mbedtls_x509_crt_init(&certificate_);
    mbedtls_pk_init(&key_);
    EXPECT_EQ(mbedtls_hmac_drbg_seed(&random_, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), mbedtls_entropy_func,
                                     &entropy_, nullptr, 0u),
              0);
    EXPECT_EQ(mbedtls_x509_crt_parse_der(&certificate_, kind.certificate.data(), kind.certificate.size()), 0);
    EXPECT_EQ(
        mbedtls_pk_parse_key(&key_, kind.key.data(), kind.key.size(), nullptr, 0u, mbedtls_hmac_drbg_random, &random_),
        0);
    EXPECT_EQ(mbedtls_ssl_config_defaults(&config_, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                          MBEDTLS_SSL_PRESET_DEFAULT),
              0);
    mbedtls_ssl_conf_rng(&config_, mbedtls_hmac_drbg_random, &random_);
    ciphers_[0] = kind.cipher;
    if (kind.cipher != 0) {
      mbedtls_ssl_conf_ciphersuites(&config_, ciphers_.data());
    }
    EXPECT_EQ(mbedtls_ssl_conf_own_cert(&config_, &certificate_, &key_), 0);
    own_raw_ = certificate_.raw;
    if (!kind.shown.empty()) {
      certificate_.raw.p = const_cast<unsigned char*>(kind.shown.data());
      certificate_.raw.len = kind.shown.size();
    }
    mbedtls_ssl_conf_sni(
        &config_,
        [](void* self, mbedtls_ssl_context*, const unsigned char* name, std::size_t size) {
          static_cast<Server*>(self)->asked_for.assign(reinterpret_cast<const char*>(name), size);
          return 0;
        },
        this);
    EXPECT_EQ(mbedtls_ssl_setup(&ssl, &config_), 0);
    mbedtls_ssl_set_export_keys_cb(
        &ssl,
        [](void* self, mbedtls_ssl_key_export_type, const unsigned char* secret, std::size_t size,
           const unsigned char* client_random, const unsigned char* server_random, mbedtls_tls_prf_types prf) {
          auto random = std::array<unsigned char, 64>{};
          std::copy_n(server_random, 32, random.begin());
          std::copy_n(client_random, 32, random.begin() + 32);
          auto& keys = static_cast<Server*>(self)->keys_;
          EXPECT_EQ(mbedtls_ssl_tls_prf(prf, secret, size, "key expansion", random.data(), random.size(), keys.data(),
                                        keys.size()),
                    0);
        },
        this);
    mbedtls_ssl_set_bio(
        &ssl, this,
        [](void* self, const unsigned char* data, std::size_t size) {
          auto& server = *static_cast<Server*>(self);
          auto copy = Bytes(data, data + size);
          if (server.tamper && server.done) {
            copy.back() ^= 1u;
          }
          const auto taken = server.tcp.write(std::as_bytes(std::span{copy}));
          server.tcp.flush();
          return taken == 0u ? MBEDTLS_ERR_SSL_WANT_WRITE : static_cast<int>(taken);
        },
        [](void* self, unsigned char* data, std::size_t size) {
          const auto taken = static_cast<Server*>(self)->tcp.read(std::as_writable_bytes(std::span{data, size}));
          auto& heard = static_cast<Server*>(self)->heard;
          heard.insert(heard.end(), data, data + taken);
          return taken == 0u ? MBEDTLS_ERR_SSL_WANT_READ : static_cast<int>(taken);
        },
        nullptr);
  }
  ~Server() {
    const auto memory = PcMemory{};
    certificate_.raw = own_raw_;
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config_);
    mbedtls_hmac_drbg_free(&random_);
    mbedtls_entropy_free(&entropy_);
    mbedtls_x509_crt_free(&certificate_);
    mbedtls_pk_free(&key_);
  }
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  void update() {
    const auto memory = PcMemory{};
    waiting.erase(waiting.begin(),
                  waiting.begin() + static_cast<std::ptrdiff_t>(tcp.write(std::as_bytes(std::span{waiting}))));
    tcp.flush();
    if (!done && tcp.connected()) {
      result = mbedtls_ssl_handshake(&ssl);
      was_told_off = was_told_off || result == MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE;
      done = result == 0;
      tcp.flush();
    }
    if (done && !deaf) {
      auto buffer = std::array<unsigned char, 1024>{};
      while ((result = mbedtls_ssl_read(&ssl, buffer.data(), buffer.size())) > 0) {
        text.append(reinterpret_cast<const char*>(buffer.data()), static_cast<std::size_t>(result));
      }
    }
  }

  // Returns how much it took.
  std::size_t send(std::string_view data) {
    const auto memory = PcMemory{};
    const auto code = mbedtls_ssl_write(&ssl, reinterpret_cast<const unsigned char*>(data.data()), data.size());
    return code > 0 ? static_cast<std::size_t>(code) : 0u;
  }

  // Sends a record made by hand: larger than the socket's own mbedTLS would make it, or one that it would not send.
  // Needs kChaCha, and send() does not work any more afterwards.
  void send_record(std::uint8_t type, std::string_view text) {
    auto head = std::array<std::uint8_t, 13>{};  // what is signed too: a number, the type, the version and the size
    head[7] = ++sequence_;                       // 0 was the end of the handshake
    head[8] = type;
    head[9] = 3u;
    head[10] = 3u;
    head[11] = static_cast<std::uint8_t>(text.size() >> 8u);
    head[12] = static_cast<std::uint8_t>(text.size());
    auto nonce = std::array<std::uint8_t, 12>{};
    std::copy_n(keys_.begin() + 76, 12, nonce.begin());
    nonce[11] ^= sequence_;
    const auto size = text.size() + 16u;
    auto record = Bytes{type, 3u, 3u, static_cast<std::uint8_t>(size >> 8u), static_cast<std::uint8_t>(size)};
    record.resize(5u + size);
    auto cipher = mbedtls_chachapoly_context{};
    mbedtls_chachapoly_init(&cipher);
    EXPECT_EQ(mbedtls_chachapoly_setkey(&cipher, keys_.data() + 32), 0);
    EXPECT_EQ(mbedtls_chachapoly_encrypt_and_tag(&cipher, text.size(), nonce.data(), head.data(), head.size(),
                                                 reinterpret_cast<const unsigned char*>(text.data()),
                                                 record.data() + 5u, record.data() + 5u + text.size()),
              0);
    mbedtls_chachapoly_free(&cipher);
    waiting.insert(waiting.end(), record.begin(), record.end());
  }

  void say_goodbye() {
    const auto memory = PcMemory{};
    EXPECT_EQ(mbedtls_ssl_close_notify(&ssl), 0);
  }

  net::TcpSocket tcp{};
  mbedtls_ssl_context ssl{};
  bool done{false};
  bool deaf{false};
  bool tamper{false};
  bool was_told_off{false};  // the client sent a fatal alert during the handshake
  int result{0};
  std::string text{};
  std::string asked_for{};  // the name in the client's first message
  Bytes heard{};            // all that came, as it was on the way
  Bytes waiting{};          // to be sent as it is

 private:
  std::array<int, 2> ciphers_{};
  std::array<std::uint8_t, 88> keys_{};  // of ChaCha20: the client's and the server's key, then their nonces
  std::uint8_t sequence_{0u};
  mbedtls_x509_buf own_raw_{};
  mbedtls_ssl_config config_{};
  mbedtls_hmac_drbg_context random_{};
  mbedtls_entropy_context entropy_{};
  mbedtls_x509_crt certificate_{};
  mbedtls_pk_context key_{};
};

class TlsTest : public testing::Test {
 protected:
  void SetUp() override {
    g_random_works = true;
    ASSERT_TRUE(Net::start(kLink, "consulate-test"));
    for (auto i = 0; i < 1000 && !Net::config(); ++i) {
      turn();
    }
    ASSERT_TRUE(Net::config());
    ASSERT_TRUE(listener.listen(kPort));
  }

  void TearDown() override {
    socket.abort();
    listener.close();
    for (auto i = 0; i < 20; ++i) {
      turn();
    }
  }

  void connect(const net::TlsPeer& peer, const ServerKind& kind = {}) {
    ASSERT_TRUE(socket.connect(kRouterAddress, kPort, peer));
    if (!socket.finished()) {
      server.emplace(kind);
    }
  }

  // Runs both sides until something is true, or for long enough.
  bool run_until(const std::function<bool()>& is_done, int turns = 3000) {
    for (auto i = 0; i < turns; ++i) {
      if (is_done()) {
        return true;
      }
      turn();
      if (server) {
        static_cast<void>(listener.accept(server->tcp));
        server->update();
      }
      if (!socket.finished()) {
        slices += socket.state() == TlsSocket::State::Connecting ? 1 : 0;
        socket.update();
      }
    }
    return is_done();
  }

  std::string read(std::size_t limit = 100'000u) {
    auto text = std::string{};
    auto buffer = std::array<std::byte, 700>{};
    run_until([&] {
      const auto size = socket.read(std::span{buffer}.first(std::min(buffer.size(), limit - text.size())));
      text.append(reinterpret_cast<const char*>(buffer.data()), size);
      return socket.finished() || text.size() == limit;
    });
    return text;
  }

  void expect_error(const net::TlsPeer& peer, TlsError error, const ServerKind& kind = {}) {
    connect(peer, kind);
    EXPECT_TRUE(run_until([&] {
      return socket.finished();
    }));
    EXPECT_EQ(socket.error(), error) << (socket.error() ? net::name(*socket.error()) : "none");
    EXPECT_FALSE(socket.connected());
  }

  net::TcpListener listener{};
  TlsSocket socket{};
  std::optional<Server> server{};
  int slices{0};
};

constexpr auto kAlert = std::uint8_t{21u};
constexpr auto kData = std::uint8_t{23u};

std::string pattern(std::size_t size) {
  auto text = std::string(size, '\0');
  for (auto i = std::size_t{0u}; i < size; ++i) {
    text[i] = static_cast<char>('a' + (i * 7u + i / 251u) % 26u);
  }
  return text;
}

// Of lwIP; to be given back with mem_free().
std::vector<void*> take_all_memory() {
  auto taken = std::vector<void*>{};
  for (auto size = 4096u; size > 0u; size /= 2u) {
    while (auto* const memory = mem_malloc(static_cast<std::uint16_t>(size))) {
      taken.push_back(memory);
    }
  }
  return taken;
}

constexpr auto kPeer = net::TlsPeer{.host = "board.test", .roots = kRoots};

TEST_F(TlsTest, TalksToAServerItTrusts) {
  for (const auto& kind :
       {ServerKind{}, kRsa, ServerKind{.cipher = MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256}, kChaCha}) {
    connect(kPeer, kind);
    EXPECT_EQ(socket.state(), TlsSocket::State::Connecting);
    EXPECT_EQ(socket.write(bytes("too early")), 0u);
    ASSERT_TRUE(run_until([&] {
      return socket.connected() && server->done;
    }));
    EXPECT_EQ(socket.write(bytes("GET /")), 5u);
    socket.flush();
    ASSERT_TRUE(run_until([&] {
      return server->text == "GET /";
    }));
    EXPECT_NE(server->send("hello"), 0u);
    EXPECT_EQ(read(2u), "he");
    EXPECT_EQ(read(3u), "llo");
    EXPECT_FALSE(socket.finished());
    EXPECT_NE(server->send("bye"), 0u);
    server->say_goodbye();
    EXPECT_EQ(read(), "bye");
    EXPECT_TRUE(socket.finished());
    EXPECT_FALSE(socket.error());
  }
}

TEST_F(TlsTest, CalculatesInSlices) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected();
  }));
  EXPECT_EQ(server->asked_for, "board.test");
  EXPECT_GT(slices, 65);  // 52 if each calculation is done at once
}

TEST_F(TlsTest, SaysGoodbye) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  EXPECT_EQ(socket.write(bytes("last words")), 10u);
  socket.close();
  EXPECT_TRUE(socket.finished());
  EXPECT_FALSE(socket.error());
  EXPECT_TRUE(run_until([&] {
    return server->result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
  }));
  EXPECT_EQ(server->text, "last words");
}

TEST_F(TlsTest, SendsAllThatItTookBeforeItCloses) {
  for (const auto turns : {0, 1, 3}) {
    for (const auto size : {100u, 1000u, 6000u}) {
      connect(kPeer);
      ASSERT_TRUE(run_until([&] {
        return socket.connected() && server->done;
      }));
      auto sent = std::string{};
      for (auto i = 0; i < 80; ++i) {
        const auto text = std::string(size, static_cast<char>('a' + i % 26));
        sent += text.substr(0u, socket.write(bytes(text)));
        run_until(
            [] {
              return false;
            },
            turns);
      }
      EXPECT_GT(sent.size(), 4000u);
      socket.close();
      EXPECT_FALSE(socket.error());
      EXPECT_TRUE(run_until([&] {
        return server->result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
      })) << turns
          << " " << size;
      EXPECT_EQ(server->text, sent);
    }
  }
}

TEST_F(TlsTest, SaysSoIfItCouldNotSendAll) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  const auto taken = take_all_memory();
  EXPECT_EQ(socket.write(bytes("lost")), 4u);
  EXPECT_EQ(socket.write(bytes("not taken")), 0u);
  socket.close();
  EXPECT_EQ(socket.error(), TlsError::Cut);
  std::ranges::for_each(taken, mem_free);
}

TEST_F(TlsTest, SaysSoIfItCouldNotSayGoodbye) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  const auto taken = take_all_memory();
  socket.close();
  EXPECT_EQ(socket.error(), TlsError::Cut);
  std::ranges::for_each(taken, mem_free);
}

TEST_F(TlsTest, TakesAGoodbyeFromAServerThatIsGoneByNow) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  EXPECT_NE(server->send("bye"), 0u);
  server->say_goodbye();
  run_until(
      [] {
        return false;
      },
      100);  // TCP waits for the answer to what it sent before
  server->tcp.abort();
  run_until(
      [] {
        return false;
      },
      5);
  EXPECT_TRUE(socket.network_error());
  EXPECT_EQ(read(), "bye");
  EXPECT_TRUE(socket.finished());
  EXPECT_FALSE(socket.error());
}

TEST_F(TlsTest, NeedsNoMemoryToTakeAGoodbye) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  server->say_goodbye();
  run_until(
      [] {
        return false;
      },
      100);
  const auto taken = take_all_memory();
  auto buffer = std::array<std::byte, 8>{};
  EXPECT_EQ(socket.read(buffer), 0u);
  EXPECT_TRUE(socket.finished());
  EXPECT_FALSE(socket.error());
  std::ranges::for_each(taken, mem_free);
}

TEST_F(TlsTest, SendsLaterWhatLwipHadNoMemoryFor) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  const auto taken = take_all_memory();
  EXPECT_EQ(socket.write(bytes("late")), 4u);
  std::ranges::for_each(taken, mem_free);
  EXPECT_TRUE(run_until([&] {
    return server->text == "late";
  }));
}

TEST_F(TlsTest, ClosesWhenItGoesOutOfScope) {
  {
    auto brief = TlsSocket{};
    ASSERT_TRUE(brief.connect(kRouterAddress, kPort, kPeer));
  }
  connect(kPeer);
  EXPECT_TRUE(run_until([&] {
    return socket.connected();
  }));
}

TEST_F(TlsTest, LeavesNothingInItsMemory) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected();
  }));
  const auto used = [] {
    return std::ranges::any_of(std::span{g_block_begin, g_block_end}, [](auto byte) {
      return byte != 0u;
    });
  };
  ASSERT_GT(g_block_end - g_block_begin, 16'384);
  EXPECT_TRUE(used());
  socket.abort();
  EXPECT_FALSE(used());
}

TEST_F(TlsTest, TrustsOnlyTheGivenRoots) {
  expect_error({.host = "board.test", .roots = kOtherRoots}, TlsError::Untrusted);
  EXPECT_TRUE(run_until([&] {
    return server->was_told_off;
  }));
  expect_error({.host = "other.test", .roots = kOtherRoots}, TlsError::Untrusted);
  expect_error({.host = "board.test", .roots = kOtherRoots}, TlsError::Untrusted, kRsa);
  connect({.host = "board.test", .roots = kBothRoots});
  EXPECT_FALSE(socket.error());  // the last one is forgotten
  EXPECT_TRUE(run_until([&] {
    return socket.connected();
  }));
}

TEST_F(TlsTest, ChecksTheName) {
  expect_error({.host = "other.test", .roots = kRoots}, TlsError::WrongName);
  expect_error({.host = "board.test.example", .roots = kRoots}, TlsError::WrongName);
  expect_error({.host = "a.b.wild.test", .roots = kRoots}, TlsError::WrongName);
  expect_error({.host = "192.168.7.2", .roots = kRoots}, TlsError::WrongName);
  for (const auto* host : {"BOARD.test", "board.test.", "a.wild.test", "192.168.7.1"}) {
    connect({.host = host, .roots = kRoots});
    EXPECT_TRUE(run_until([&] {
      return socket.connected();
    })) << host;
    socket.abort();
  }
}

TEST_F(TlsTest, ChecksTheDatesIfItKnowsTheTime) {
  expect_error({.host = "board.test", .roots = kRoots, .time = kTooEarly}, TlsError::WrongTime);
  expect_error({.host = "board.test", .roots = kRoots, .time = kLastSecond + 1u}, TlsError::WrongTime);
  expect_error({.host = "other.test", .roots = kRoots, .time = kTooEarly}, TlsError::WrongName);
  for (const auto time : {kTooEarly + 1u, kInTime, kLastSecond}) {
    connect({.host = "board.test", .roots = kRoots, .time = time});
    EXPECT_TRUE(run_until([&] {
      return socket.connected();
    })) << time;
    socket.abort();
  }
}

TEST_F(TlsTest, NeedsRootsAndRandomNumbers) {
  expect_error({.host = "board.test"}, TlsError::BadRoots);
  constexpr auto kHalf = std::array{kRoots[0].first(kRoots[0].size() / 2u)};
  expect_error({.host = "board.test", .roots = kHalf}, TlsError::BadRoots);
  const auto one_bad = std::array{kRoots[0], kHalf[0]};
  expect_error({.host = "board.test", .roots = one_bad}, TlsError::BadRoots);
  const auto first_bad = std::array{kHalf[0], kRoots[0]};
  expect_error({.host = "board.test", .roots = first_bad}, TlsError::BadRoots);
  g_random_works = false;
  expect_error(kPeer, TlsError::NoRandom);
}

TEST_F(TlsTest, RefusesWhatItCannotUse) {
  EXPECT_EQ(socket.connect(kRouterAddress, kPort, {.host = "", .roots = kRoots}).error(), NetError::InvalidArg);
  EXPECT_EQ(socket.connect(kRouterAddress, kPort, {.host = ".", .roots = kRoots}).error(), NetError::InvalidArg);
  EXPECT_EQ(socket.connect(kRouterAddress, kPort, {.host = std::string(254u, 'a'), .roots = kRoots}).error(),
            NetError::InvalidArg);
  using namespace std::string_view_literals;
  EXPECT_EQ(socket.connect(kRouterAddress, kPort, {.host = "board.test\0.evil"sv, .roots = kRoots}).error(),
            NetError::InvalidArg);
  EXPECT_EQ(socket.connect(kRouterAddress, 0u, kPeer).error(), NetError::InvalidArg);
  // A failed connect() leaves the memory free.
  connect(kPeer);
  auto second = TlsSocket{};
  EXPECT_EQ(second.connect(kRouterAddress, kPort, kPeer).error(), NetError::Busy);
  EXPECT_EQ(socket.connect(kRouterAddress, kPort, kPeer).error(), NetError::Busy);
  second.abort();  // which leaves the first one alone
  EXPECT_TRUE(run_until([&] {
    return socket.connected();
  }));
}

TEST_F(TlsTest, NoticesACutConnection) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  EXPECT_NE(server->send("half of"), 0u);
  ASSERT_TRUE(run_until([&] {
    return true;
  }));
  server->tcp.close();  // without a word
  EXPECT_EQ(read(), "half of");
  EXPECT_EQ(socket.error(), TlsError::Cut);

  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  server->tcp.abort();
  EXPECT_EQ(read(), "");
  EXPECT_EQ(socket.error(), TlsError::Network);
  EXPECT_EQ(socket.network_error(), NetError::Lost);
}

TEST_F(TlsTest, SaysWhyItCannotConnect) {
  listener.close();
  ASSERT_TRUE(socket.connect(kRouterAddress, kPort, kPeer));
  EXPECT_TRUE(run_until([&] {
    return socket.finished();
  }));
  EXPECT_EQ(socket.error(), TlsError::Network);
  EXPECT_EQ(socket.network_error(), NetError::Refused);
}

TEST_F(TlsTest, NoticesWhatWasChangedOnTheWay) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  EXPECT_NE(server->send("good"), 0u);
  EXPECT_EQ(read(4u), "good");
  server->tamper = true;
  EXPECT_NE(server->send("evil"), 0u);
  EXPECT_EQ(read(), "");
  EXPECT_EQ(socket.error(), TlsError::Broken);
}

TEST_F(TlsTest, NoticesThatTheOtherSideDoesNotSpeakTls) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return listener.accept(server->tcp) || server->tcp.connected();
  }));
  EXPECT_NE(server->tcp.write(bytes("HTTP/1.1 400 Bad Request\r\n\r\n")), 0u);
  server->tcp.flush();
  EXPECT_TRUE(run_until([&] {
    return socket.finished();
  }));
  EXPECT_EQ(socket.error(), TlsError::Broken);
}

TEST_F(TlsTest, RefusesACertificateThatIsNotForServers) {
  expect_error(kPeer, TlsError::Untrusted, {.shown = test_certificates::kEcClient});
}

TEST_F(TlsTest, SaysThatItDoesNotKnowTheKindOfCertificate) {
  expect_error(kPeer, TlsError::NoAgreement, {.shown = test_certificates::kPss});
  expect_error(kPeer, TlsError::NoAgreement, {.shown = test_certificates::kP521});
  expect_error(kPeer, TlsError::NoAgreement, {.shown = test_certificates::kEd25519});
}

TEST_F(TlsTest, SaysThatTheServerDoesNotWantTo) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return listener.accept(server->tcp) || server->tcp.connected();
  }));
  constexpr auto kGoodbye = std::array<std::uint8_t, 7>{21, 3, 3, 0, 2, 1, 0};
  server->waiting.assign(kGoodbye.begin(), kGoodbye.end());
  EXPECT_TRUE(run_until([&] {
    return socket.finished();
  }));
  EXPECT_EQ(socket.error(), TlsError::NoAgreement);
}

TEST_F(TlsTest, SaysThatTheServerGaveUpLater) {
  connect(kPeer, kChaCha);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  server->send_record(kAlert, "\x02\x14");  // fatal: a record did not check out
  EXPECT_EQ(read(), "");
  EXPECT_EQ(socket.error(), TlsError::Broken);
}

TEST_F(TlsTest, TakesEmptyRecords) {
  connect(kPeer, kChaCha);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  server->send_record(kData, "");
  server->send_record(kData, "");
  server->send_record(kData, "data");
  server->send_record(kAlert, {"\x01\0", 2u});  // goodbye
  EXPECT_EQ(read(), "data");
  EXPECT_FALSE(socket.error());
}

TEST_F(TlsTest, TakesTheLargestRecords) {
  connect(kPeer, kChaCha);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  const auto sent = pattern(3u * 16'384u);
  for (auto at = 0u; at < sent.size(); at += 16'384u) {
    server->send_record(kData, std::string_view{sent}.substr(at, 16'384u));
  }
  EXPECT_EQ(read(sent.size()), sent);
}

// Without it, whoever can choose both sides' keys could join two connections: RFC 7627.
TEST_F(TlsTest, AsksForTheExtendedMasterSecret) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected();
  }));
  constexpr auto kExtension = std::array<std::uint8_t, 4>{0, 23, 0, 0};
  const auto hello = std::span{server->heard}.first(5u + server->heard[4] + server->heard[3] * 256u);
  EXPECT_FALSE(std::ranges::search(hello, kExtension).empty());
}

TEST_F(TlsTest, SaysThatThereIsNoCommonCipher) {
  // An elliptic-curve cipher, for a server with an RSA key.
  expect_error(kPeer, TlsError::NoAgreement,
               {.certificate = test_certificates::kRsaServer,
                .key = test_certificates::kRsaServerKey,
                .cipher = MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256});
}

TEST_F(TlsTest, SendsWhatItTookWithoutBeingAskedAgain) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  server->deaf = true;
  auto sent = std::string{};
  for (auto i = 0; i < 100; ++i) {
    const auto text = std::string(1500u, static_cast<char>('a' + i % 26));
    sent += text.substr(0u, socket.write(bytes(text)));
    run_until(
        [] {
          return false;
        },
        1);
  }
  EXPECT_LT(sent.size(), 20'000u);
  server->deaf = false;
  EXPECT_TRUE(run_until(
      [&] {
        return server->text.size() == sent.size();
      },
      500));
  EXPECT_EQ(server->text, sent);
}

TEST_F(TlsTest, CarriesMoreThanFitsBothWays) {
  connect(kPeer);
  ASSERT_TRUE(run_until([&] {
    return socket.connected() && server->done;
  }));
  const auto big = pattern(60'000u);

  // More than fits anywhere: some is taken, none is lost.
  server->deaf = true;
  auto sent = std::size_t{0u};
  for (auto i = 0; i < 100; ++i) {
    sent += socket.write(bytes(std::string_view{big}.substr(sent)));
    run_until(
        [] {
          return false;
        },
        1);
  }
  EXPECT_GT(sent, 4000u);
  EXPECT_LT(sent, 20'000u);
  server->deaf = false;
  run_until([&] {
    sent += socket.write(bytes(std::string_view{big}.substr(sent)));
    return server->text.size() == big.size();
  });
  EXPECT_EQ(server->text, big);

  auto left = std::string_view{big};
  auto received = std::string{};
  auto buffer = std::array<std::byte, 1000>{};
  EXPECT_TRUE(run_until([&] {
    if (!left.empty()) {
      left.remove_prefix(server->send(left));
    }
    const auto size = socket.read(buffer);
    received.append(reinterpret_cast<const char*>(buffer.data()), size);
    return received.size() == big.size();
  }));
  EXPECT_EQ(received, big);
}

// Wherever that happens, the connection fails, and nobody is trusted by mistake.
TEST_F(TlsTest, RunsOutOfMemoryWithoutHarm) {
  for (const auto& kind : {ServerKind{}, kRsa}) {
    auto failures = 0;
    for (auto allocations = 0;; allocations += allocations < 100 ? 1 : 29) {
      g_allocations_left = allocations;
      connect(kPeer, kind);
      run_until([&] {
        return socket.connected() || socket.finished();
      });
      g_allocations_left = -1;
      if (socket.connected()) {
        socket.abort();
        break;
      }
      ASSERT_LT(allocations, 5000);
      ASSERT_TRUE(socket.error());
      EXPECT_NE(socket.error(), TlsError::Network) << allocations;
      if (allocations == 0) {
        EXPECT_EQ(socket.error(), TlsError::NoMemory);
      }
      ++failures;
      for (auto i = 0; i < 5; ++i) {
        turn();
      }
    }
    EXPECT_GT(failures, 20);
  }
}

TEST_F(TlsTest, CanBeUsedAgainAndAgain) {
  for (auto i = 0; i < 12; ++i) {
    connect(kPeer);
    ASSERT_TRUE(run_until([&] {
      return i % 3 == 0 || (socket.connected() && server->done);
    })) << i;
    if (i % 2 == 0) {
      socket.close();
    } else {
      socket.abort();
    }
    for (auto k = 0; k < 20; ++k) {
      turn();
    }
  }
}

// The library looks these up in a table. This switch is what notices a new enumerator: without a case it does not
// compile.
constexpr const char* expected_name(TlsError error) {
  switch (error) {
    case TlsError::Network:
      return "network error";
    case TlsError::NoMemory:
      return "out of memory";
    case TlsError::NoRandom:
      return "no random numbers";
    case TlsError::BadRoots:
      return "no valid root certificate given";
    case TlsError::Untrusted:
      return "the server's certificate is not trusted";
    case TlsError::WrongName:
      return "the server's certificate is for another name";
    case TlsError::WrongTime:
      return "the server's certificate is not valid at this time";
    case TlsError::NoAgreement:
      return "no agreement with the server on how to encrypt";
    case TlsError::Cut:
      return "the connection was cut";
    case TlsError::Broken:
      return "invalid data";
  }
  return "unknown";
}

TEST(TlsErrorNames, EveryErrorHasTheRightName) {
  for (auto index = 0u; index <= static_cast<unsigned>(net::TlsError::Broken) + 1u; ++index) {
    const auto error = static_cast<net::TlsError>(index);
    EXPECT_STREQ(net::name(error), expected_name(error)) << index;
  }
}

}  // namespace

extern "C" std::uint32_t sys_now(void) { return g_now_ms; }
extern "C" unsigned int consulate_lwip_rand(void) {
  static auto state = 0x12345678u;
  return state = state * 1664525u + 1013904223u;
}
// The linker sends mbedTLS's calls here (tests/CMakeLists.txt).
extern "C" void* __real_mbedtls_calloc(std::size_t count, std::size_t size);
extern "C" void __real_mbedtls_free(void* memory);
extern "C" void* __wrap_mbedtls_calloc(std::size_t count, std::size_t size) {
  if (PcMemory::users > 0) {
    return std::calloc(count, size);
  }
  if (g_allocations_left == 0) {
    return nullptr;
  }
  g_allocations_left -= g_allocations_left > 0 ? 1 : 0;
  auto* const memory = static_cast<unsigned char*>(__real_mbedtls_calloc(count, size));
  if (memory != nullptr) {
    g_block_begin = g_block_begin == nullptr ? memory : std::min(g_block_begin, memory);
    g_block_end = std::max(g_block_end, memory + count * size);
  }
  return memory;
}
extern "C" void __wrap_mbedtls_free(void* memory) {
  PcMemory::users > 0 ? std::free(memory) : __real_mbedtls_free(memory);
}
extern "C" int mbedtls_hardware_poll(void*, unsigned char* out, std::size_t size, std::size_t* written) {
  static auto device = std::random_device{};
  std::generate_n(out, size, [] {
    return static_cast<unsigned char>(device());
  });
  *written = size;
  return g_random_works ? 0 : MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
}
