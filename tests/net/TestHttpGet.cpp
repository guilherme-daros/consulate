#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "net/HttpGet.hpp"

namespace {

using net::HttpError;
using net::Ipv4Address;
using net::NetError;

// The network and the server: the test says what arrives and when.
struct FakeStack {
  static inline std::string name;
  static inline std::expected<void, NetError> lookup_starts{};
  static inline std::optional<std::expected<Ipv4Address, NetError>> address;
  static inline std::expected<void, NetError> connects{};
  static inline bool is_connected = false;
  static inline bool server_closed = false;
  static inline std::optional<NetError> failure;
  static inline std::uint16_t port = 0u;
  static inline std::size_t room = 1000u;  // for what is written at once
  static inline std::string request;
  static inline std::string arriving;
  static inline int aborts = 0;

  static void reset() {
    name.clear();
    lookup_starts = {};
    address = Ipv4Address{{10u, 0u, 0u, 1u}};
    connects = {};
    is_connected = true;
    server_closed = false;
    failure.reset();
    room = 1000u;
    request.clear();
    arriving.clear();
    aborts = 0;
  }

  static auto start_lookup(std::string_view host) noexcept {
    name = host;
    return lookup_starts;
  }
  static auto lookup_result() noexcept { return address; }

  struct Socket {
    std::expected<void, NetError> connect(Ipv4Address, std::uint16_t to) noexcept {
      port = to;
      return connects;
    }
    bool connected() const noexcept { return is_connected; }
    std::optional<NetError> error() const noexcept { return failure; }
    std::size_t write(std::span<const std::byte> data) noexcept {
      const auto size = std::min(data.size(), room);
      request.append(reinterpret_cast<const char*>(data.data()), size);
      return size;
    }
    void flush() noexcept {}
    std::size_t read(std::span<std::byte> out) noexcept {
      const auto size = std::min(out.size(), arriving.size());
      std::ranges::copy(std::as_bytes(std::span{arriving}.first(size)), out.begin());
      arriving.erase(0u, size);
      return size;
    }
    bool finished() const noexcept { return arriving.empty() && server_closed; }
    void abort() noexcept { ++aborts; }
  };
};

class HttpGetTest : public testing::Test {
 protected:
  void SetUp() override {
    FakeStack::reset();
    ASSERT_TRUE(http.set_url("http://pc.lan:8000/app.rpimg"));
  }
  void update(int times = 5) {
    for (auto i = 0; i < times; ++i) {
      http.update(now);
    }
  }
  // Asks for bytes 10 to 14, and gets this.
  void answer(std::string_view text) {
    FakeStack::arriving.clear();
    http.start(10u, 5u, now);
    update();
    FakeStack::arriving = text;
    update();
  }
  std::string read(std::size_t size = 100u) {
    auto buffer = std::array<std::byte, 100>{};
    const auto count = http.read(std::span{buffer}.first(size), now);
    return {reinterpret_cast<const char*>(buffer.data()), count};
  }

  net::HttpGet<FakeStack> http{};
  std::uint64_t now = 1'000'000u;
};

}  // namespace

TEST(HttpUrlTest, IsTakenApart) {
  const auto check = [](std::string_view url, std::string_view host, std::uint16_t port, std::string_view path) {
    const auto parsed = net::parse_http_url(url);
    ASSERT_TRUE(parsed) << url;
    EXPECT_EQ(parsed->host, host) << url;
    EXPECT_EQ(parsed->port, port) << url;
    EXPECT_EQ(parsed->path, path) << url;
  };
  check("http://10.0.0.1:8000/a/b.rpimg?x=1:2", "10.0.0.1", 8000u, "/a/b.rpimg?x=1:2");
  check("http://pc.lan/a", "pc.lan", 80u, "/a");
  check("http://pc.lan", "pc.lan", 80u, "");
  check("http://pc.lan:65535", "pc.lan", 65535u, "");
  for (const auto* const bad :
       {"", "http://", "http:///a", "https://pc.lan/a", "pc.lan/a", "http://pc.lan:/a", "http://pc.lan:0/a",
        "http://pc.lan:65536/a", "http://pc.lan:80x/a", "http://pc.lan:-1/a", "http://:80/a", "http://pc lan/a",
        "http://pc.lan/a\r\nX: y", "http://me@pc.lan/a", "http://[::1]/a", "http://pc.lan/a#b", "http://pc.lan?a",
        "http://pc.lan/\xc3\xa9"}) {
    EXPECT_FALSE(net::parse_http_url(bad)) << bad;
  }
}

TEST_F(HttpGetTest, AsksForAPartAndGetsIt) {
  answer(
      "HTTP/1.1 206 Partial Content\r\nServer: x\r\ncontent-RANGE:  bytes 10-14/200 \r\nContent-Length: 5\r\n\r\nab");
  EXPECT_EQ(FakeStack::name, "pc.lan");
  EXPECT_EQ(FakeStack::port, 8000u);
  EXPECT_EQ(FakeStack::request,
            "GET /app.rpimg HTTP/1.1\r\nHost: pc.lan:8000\r\nRange: bytes=10-14\r\n"
            "Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
  EXPECT_EQ(read(), "ab");
  EXPECT_EQ(read(), "");
  EXPECT_FALSE(http.finished());
  EXPECT_EQ(http.total(), 200u);
  FakeStack::arriving = "cdefg";
  EXPECT_EQ(read(1u), "c");
  const auto aborts = FakeStack::aborts;
  EXPECT_EQ(read(), "de");  // and no more, whatever the server sends
  EXPECT_GT(FakeStack::aborts, aborts);
  EXPECT_TRUE(http.finished());
  EXPECT_FALSE(http.error());
  EXPECT_EQ(read(), "");
}

TEST_F(HttpGetTest, AServerThatOnlyKnowsWholeFilesWillDo) {
  answer("HTTP/1.0 200 OK\r\nContent-Length: 1000\r\n\r\n01234");
  EXPECT_EQ(read(), "");
  FakeStack::arriving = "56789ab";
  EXPECT_EQ(read(), "ab");
  FakeStack::arriving = "cdefghi";
  EXPECT_EQ(read(), "cde");
  EXPECT_TRUE(http.finished());
  EXPECT_EQ(http.total(), 1000u);
}

TEST_F(HttpGetTest, ShortAddressesAndNoRoomForTheRequest) {
  ASSERT_TRUE(http.set_url("http://pc.lan"));
  FakeStack::room = 7u;
  http.start(0u, 1u, now);
  update(40);
  EXPECT_TRUE(FakeStack::request.starts_with("GET / HTTP/1.1\r\nHost: pc.lan\r\nRange: bytes=0-0\r\n"));
  EXPECT_TRUE(FakeStack::request.ends_with("close\r\n\r\n"));

  const auto longest = "http://h:65535/" + std::string(240u, 'p');
  ASSERT_TRUE(http.set_url(longest));
  FakeStack::room = 1000u;
  FakeStack::request.clear();
  http.start(4'294'967'293u, 2u, now);
  update();
  EXPECT_NE(FakeStack::request.find("Range: bytes=4294967293-4294967294\r\n"), std::string::npos);
  EXPECT_TRUE(FakeStack::request.ends_with("close\r\n\r\n"));
  EXPECT_EQ(http.set_url(longest + "p").error(), HttpError::BadUrl);
}

TEST_F(HttpGetTest, SaysWhatTheServerAnswered) {
  answer("HTTP/1.1 404 Not Found\r\n\r\n");
  EXPECT_EQ(http.error(), HttpError::Refused);
  EXPECT_EQ(http.status(), 404u);
  answer("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */7\r\n\r\n");
  EXPECT_EQ(http.error(), HttpError::Refused);
  EXPECT_EQ(http.status(), 416u);
  EXPECT_EQ(http.total(), 7u);  // it says how large the file is
  answer("HTTP/1.1 204 No Content\r\n\r\n");
  EXPECT_EQ(http.error(), HttpError::Refused);
  // How the page that explains it is sent does not matter.
  answer("HTTP/1.1 404 Not Found\r\nTransfer-Encoding: chunked\r\n\r\n");
  EXPECT_EQ(http.error(), HttpError::Refused);
  EXPECT_EQ(http.status(), 404u);
  answer("HTTP/1.1 301 Moved\r\nContent-Encoding: gzip\r\n\r\n");
  EXPECT_EQ(http.error(), HttpError::Refused);
  EXPECT_EQ(http.status(), 301u);
}

TEST_F(HttpGetTest, WaitsForTheAnswerAfterAContinue) {
  answer("HTTP/1.1 100 Continue\r\n\r\n");
  EXPECT_FALSE(http.error());
  FakeStack::arriving = "HTTP/1.1 206 P\r\nContent-Range: bytes 10-14/200\r\n\r\nabcde";
  update();
  EXPECT_EQ(read(), "abcde");
}

TEST_F(HttpGetTest, RefusesWhatIsNotThePart) {
  const auto part = std::string{"HTTP/1.1 206 P\r\nContent-Range: "};
  for (const auto& bad : {
           std::string{"SSH-2.0-OpenSSH\r\n"},
           std::string{"HTTP/1.1 2000 OK\r\n"},
           std::string{"HTTP/1.1 2x0 OK\r\n"},
           std::string{"HTTP/1.1\r\n"},
           std::string{"HTT\r\n"},
           std::string{"HTTP/1.1 206 P\r\n\r\n"},  // of which part?
           part + "bytes 9-13/200\r\n\r\n",
           part + "bytes 9-14/200\r\n\r\n",
           part + "bytes 10-13/200\r\n\r\n",
           part + "bytes 10-15/200\r\n\r\n",
           part + "bytes 10-14\r\n\r\n",
           part + "bytes 10-14/2x\r\n\r\n",
           part + "bytes 10-14/99999999999\r\n\r\n",
           part + "lines 10-14/200\r\n\r\n",
           std::string{"HTTP/1.1 200 OK\r\nContent-Length: 14\r\n\r\n"},  // too short
           std::string{"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\n"},
           std::string{"HTTP/1.1 200 OK\r\nContent-Length: 1x\r\n\r\n"},
           std::string{"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"},
           std::string{"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 200\r\n\r\n"},
           std::string{"HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\n\r\n"},
           std::string{"HTTP/1.1 200 OK\r\nnonsense\r\n\r\n"},
           "HTTP/1.1 200 OK\r\n" + std::string(10'000u, 'x'),
           // Lines longer than what is looked at.
           "HTTP/1.1 200 OK\r\nContent-Length:" + std::string(100u, ' ') + "15\r\n\r\n",
           "HTTP/1.1 200 OK\r\nContent-Length: 15" + std::string(100u, ' ') + "0\r\n\r\n",
           part + "bytes 10-14/200" + std::string(100u, ' ') + "0\r\n\r\n",
       }) {
    answer(bad);
    EXPECT_EQ(http.error(), HttpError::BadResponse) << bad.substr(0u, 60u);
    EXPECT_EQ(read(), "");
  }
  answer("HTTP/1.1 206 P\r\nContent-Range: bytes 10-12/13\r\n\r\nabc");  // the file ends there now
  EXPECT_EQ(http.error(), HttpError::BadResponse);
  EXPECT_EQ(http.total(), 13u);
  answer("HTTP/1.1 206 P\r\nContent-Range: bytes 10-14/*\r\n\r\nabcde");  // it does not know the size
  EXPECT_EQ(read(), "abcde");
  EXPECT_FALSE(http.total());
  answer("HTTP/1.1 200 OK\r\nX: " + std::string(500u, ':') + "\r\nContent-Length: 15\r\n\r\n");
  EXPECT_FALSE(http.error());
  EXPECT_EQ(http.total(), 15u);
}

TEST_F(HttpGetTest, NoticesEveryWayToFail) {
  FakeStack::lookup_starts = std::unexpected(NetError::NotReady);
  http.start(0u, 1u, now);
  EXPECT_EQ(http.error(), HttpError::Network);
  EXPECT_EQ(http.network_error(), NetError::NotReady);

  FakeStack::reset();
  FakeStack::address = std::unexpected(NetError::NotFound);
  http.start(0u, 1u, now);
  EXPECT_FALSE(http.error());  // a new start forgets the last failure
  EXPECT_FALSE(http.network_error());
  update();
  EXPECT_EQ(http.network_error(), NetError::NotFound);

  FakeStack::reset();
  FakeStack::connects = std::unexpected(NetError::NoMemory);
  http.start(0u, 1u, now);
  update();
  EXPECT_EQ(http.network_error(), NetError::NoMemory);

  FakeStack::reset();
  FakeStack::is_connected = false;
  http.start(0u, 1u, now);
  update();
  EXPECT_FALSE(http.error());
  FakeStack::failure = NetError::Refused;
  update();
  EXPECT_EQ(http.network_error(), NetError::Refused);

  FakeStack::reset();
  FakeStack::server_closed = true;
  answer("HTTP/1.1 200 OK\r\n");
  EXPECT_EQ(http.error(), HttpError::Cut);
  EXPECT_FALSE(http.network_error());

  FakeStack::reset();
  answer("HTTP/1.1 206 P\r\nContent-Range: bytes 10-14/200\r\n\r\nabc");
  FakeStack::server_closed = true;
  EXPECT_EQ(read(1u), "a");
  EXPECT_FALSE(http.error());  // not before all that came has been read
  EXPECT_EQ(read(), "bc");
  EXPECT_EQ(http.error(), HttpError::Cut);

  http.start(~0u, 2u, now);
  EXPECT_EQ(http.error(), HttpError::BadUrl);
  EXPECT_FALSE(http.set_url("ftp://pc.lan/"));
  http.start(0u, 1u, now);
  EXPECT_EQ(http.error(), HttpError::BadUrl);
}

TEST_F(HttpGetTest, GivesUpOnlyWhenNothingComes) {
  constexpr auto kSilence = net::HttpGet<FakeStack>::kSilenceUs;
  FakeStack::address.reset();
  http.start(10u, 5u, now);
  now += kSilence;
  update();
  EXPECT_FALSE(http.error());
  now += 1u;
  update();
  EXPECT_EQ(http.error(), HttpError::TooSlow);

  FakeStack::reset();
  answer("HTTP/1.1 206 P\r\n");
  now += kSilence;
  FakeStack::arriving = "Content-Range: bytes 10-14/200\r\n\r\n";
  update();
  for (auto i = 0; i < 4; ++i) {
    now += kSilence;
    FakeStack::arriving = "a";
    EXPECT_EQ(read(), "a");
    update();
    EXPECT_FALSE(http.error());
  }
  now += kSilence + 1u;
  FakeStack::arriving = "b";  // the program was busy, not the server
  update();
  EXPECT_EQ(read(), "b");
  EXPECT_TRUE(http.finished());

  answer("HTTP/1.1 206 P\r\nContent-Range: bytes 10-14/200\r\n\r\na");
  EXPECT_EQ(read(), "a");
  now += kSilence + 1u;
  EXPECT_EQ(read(), "");
  EXPECT_EQ(http.error(), HttpError::TooSlow);

  // Bytes that are only skipped count too.
  answer("HTTP/1.1 200 OK\r\n\r\n");
  for (auto i = 0; i < 9; ++i) {
    now += kSilence;
    FakeStack::arriving = "x";
    EXPECT_EQ(read(), "");
    EXPECT_FALSE(http.error()) << i;
  }

  // Each step has its own time.
  FakeStack::reset();
  FakeStack::is_connected = false;
  http.start(10u, 5u, now);
  now += kSilence;
  update();
  FakeStack::is_connected = true;
  FakeStack::room = 0u;
  update();
  now += kSilence;
  update();
  EXPECT_FALSE(http.error());
  FakeStack::room = 1000u;
  update();
  now += kSilence;
  update();
  EXPECT_FALSE(http.error());
  now += 1u;
  update();
  EXPECT_EQ(http.error(), HttpError::TooSlow);
}

TEST_F(HttpGetTest, GivesUpOnAServerThatTakesForever) {
  constexpr auto kLongest = net::HttpGet<FakeStack>::kLongestUs;
  FakeStack::arriving.clear();
  const auto begun = now;
  http.start(10u, 5u, now);
  update();
  FakeStack::arriving = "HTTP/1.1 206 P\r\nX: ";
  while (!http.error() && now - begun < 2u * kLongest) {
    update();
    now += 19'000'000u;
    FakeStack::arriving = "x";
  }
  EXPECT_EQ(http.error(), HttpError::TooSlow);
  EXPECT_GT(now - begun, kLongest);
  EXPECT_LT(now - begun, kLongest + 60'000'000u);
}

TEST_F(HttpGetTest, NoticesAConnectionThatEndsBeforeTheRequestIsOut) {
  FakeStack::room = 3u;
  http.start(10u, 5u, now);
  update();
  EXPECT_FALSE(http.error());
  FakeStack::room = 0u;
  FakeStack::is_connected = false;
  update();
  EXPECT_EQ(http.error(), HttpError::Cut);
}

TEST_F(HttpGetTest, StoppingEndsTheConnection) {
  answer("HTTP/1.1 206 P\r\nContent-Range: bytes 10-14/200\r\n\r\nabc");
  const auto aborts = FakeStack::aborts;
  http.stop();
  EXPECT_GT(FakeStack::aborts, aborts);
  EXPECT_EQ(read(), "");
  EXPECT_FALSE(http.finished());
  EXPECT_FALSE(http.error());
}
