#ifndef CONSULATE_DEMO_WIFI_STATION_INTERNET_HPP
#define CONSULATE_DEMO_WIFI_STATION_INTERNET_HPP

// Two small clients: a web page over TCP or TLS (SecurePage.hpp), and the time over UDP.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "net/Net.hpp"
#include "net/Sockets.hpp"

namespace demo {

namespace io = consulate::io;

inline constexpr std::uint64_t kTimeLimitUs = 15'000'000u;

// Looks a name up first; what follows is the derived class's.
class Client {
 public:
  [[nodiscard]] bool busy() const noexcept { return state_ != State::Idle; }

 protected:
  enum class State : std::uint8_t { Idle, Lookup, Working };

  void start(std::string_view host, std::uint64_t now_us) {
    if (busy()) {
      return;
    }
    started_us_ = now_us;
    if (const auto lookup = net::Net::start_lookup(host); !lookup) {
      io::println("Cannot look up {}: {}", host, net::name(lookup.error()));
      return;
    }
    io::println("Looking up {}...", host);
    state_ = State::Lookup;
  }

  // The address, once.
  [[nodiscard]] std::optional<net::Ipv4Address> address(std::string_view host) {
    const auto result = net::Net::lookup_result();
    if (state_ != State::Lookup || !result) {
      return std::nullopt;
    }
    if (!*result) {
      io::println("{}: {}", host, net::name(result->error()));
      state_ = State::Idle;
      return std::nullopt;
    }
    const auto& o = (*result)->octets;
    io::println("{} is {}.{}.{}.{}", host, o[0], o[1], o[2], o[3]);
    state_ = State::Working;
    return **result;
  }

  [[nodiscard]] bool too_late(std::uint64_t now_us) const noexcept {
    return busy() && now_us - started_us_ > kTimeLimitUs;
  }

  [[nodiscard]] std::uint32_t elapsed_ms(std::uint64_t now_us) const noexcept {
    return static_cast<std::uint32_t>((now_us - started_us_) / 1000u);
  }

  State state_{State::Idle};
  std::uint64_t started_us_{0u};
};

// Where a page is, and how to get there.
struct PlainPage {
  using Socket = net::TcpSocket;
  static constexpr std::string_view kHost = "example.com";
  static constexpr std::string_view kRequest = "GET / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n";

  [[nodiscard]] static auto connect(Socket& socket, net::Ipv4Address address) noexcept {
    return socket.connect(address, 80u);
  }
  static void update(Socket&) noexcept {}
  // Why the connection ended, or nullptr if the server just ended it.
  [[nodiscard]] static const char* failure(const Socket& socket) noexcept {
    return socket.error() ? net::name(*socket.error()) : nullptr;
  }
};

template <typename Page>
class PageFetcher : public Client {
 public:
  static constexpr auto kHost = Page::kHost;
  static constexpr std::size_t kShown = 600u;  // characters; the rest is only counted

  void fetch(std::uint64_t now_us) {
    received_ = 0u;
    asked_ = false;
    start(kHost, now_us);
  }

  void update(std::uint64_t now_us) {
    if (const auto found = address(kHost)) {
      found_ms_ = elapsed_ms(now_us);
      if (const auto connecting = Page::connect(socket_, *found); !connecting) {
        io::println("Cannot connect: {}", net::name(connecting.error()));
        state_ = State::Idle;
        return;
      }
    }
    if (too_late(now_us)) {
      stop("gave up after 15 seconds");
      return;
    }
    if (state_ != State::Working) {
      return;
    }
    Page::update(socket_);
    if (socket_.connected() && !asked_) {
      asked_ = true;
      connected_ms_ = elapsed_ms(now_us);
      static_cast<void>(socket_.write(std::as_bytes(std::span{Page::kRequest})));  // a new connection has room for it
      socket_.flush();
    }
    const auto is_first = received_ == 0u;
    show();
    if (is_first && received_ != 0u) {
      answered_ms_ = elapsed_ms(now_us);
    }
    if (socket_.finished()) {
      finish(now_us);
    }
  }

 private:
  void finish(std::uint64_t now_us) {
    if (const auto* failure = Page::failure(socket_)) {
      stop(failure);
      return;
    }
    io::println();
    io::println("=== {} bytes in {} ms ===", received_, elapsed_ms(now_us));
    io::println("After {} ms the address, {} ms connected, {} ms the first answer", found_ms_, connected_ms_,
                answered_ms_);
    socket_.close();
    state_ = State::Idle;
  }

  void show() {
    auto bytes = std::array<std::byte, kShownAtOnce>{};
    while (const auto size = socket_.read(bytes)) {
      show(std::span{bytes}.first(size));
    }
  }

  void show(std::span<const std::byte> bytes) {  // at most kShownAtOnce
    auto text = std::array<char, 2u * kShownAtOnce>{};
    auto length = std::size_t{0u};
    for (const auto byte : bytes) {
      const auto ch = static_cast<char>(byte);
      if (received_++ >= kShown || ch == '\r') {
        continue;
      }
      // Whatever the server sends, it must not control the terminal, which needs both characters for a new line.
      if (ch == '\n') {
        text[length++] = '\r';
        text[length++] = '\n';
      } else {
        text[length++] = ch >= ' ' && ch <= '~' ? ch : '.';
      }
    }
    if (length != 0u) {
      io::print("{}", std::string_view{text.data(), length});
    }
  }

  void stop(const char* why) {
    io::println();
    io::println("Fetching {} failed: {}", kHost, why);
    socket_.abort();
    state_ = State::Idle;
  }

  static constexpr std::size_t kShownAtOnce = 128u;

  typename Page::Socket socket_{};
  std::uint32_t received_{0u};
  std::uint32_t found_ms_{0u};
  std::uint32_t connected_ms_{0u};
  std::uint32_t answered_ms_{0u};
  bool asked_{false};
};

// SNTP: one question, one answer, right to about the time those take.
class TimeFetcher : public Client {
 public:
  static constexpr std::string_view kHost = "pool.ntp.org";

  void fetch(std::uint64_t now_us) { start(kHost, now_us); }

  void update(std::uint64_t now_us) {
    if (const auto found = address(kHost)) {
      auto question = std::array<std::byte, kPacketSize>{};
      question[0] = std::byte{0x23};  // version 4, from a client
      server_ = *found;
      auto sent = socket_.open();
      if (sent) {
        sent = socket_.send(server_, kPort, question);
      }
      if (!sent) {
        stop(net::name(sent.error()));
        return;
      }
    }
    if (too_late(now_us)) {
      stop("no answer");
      return;
    }
    if (state_ != State::Working) {
      return;
    }
    auto answer = std::array<std::byte, kPacketSize>{};
    const auto datagram = socket_.receive(answer);
    if (!datagram || !is_from_server(*datagram) || !has_time(answer)) {
      return;
    }
    auto seconds = std::uint32_t{0u};
    for (const auto byte : std::span{answer}.subspan(40u, 4u)) {
      seconds = seconds << 8u | std::to_integer<std::uint32_t>(byte);
    }
    print_time(seconds - kSecondsTo1970);  // right until 2106
    socket_.close();
    state_ = State::Idle;
  }

 private:
  static constexpr std::uint16_t kPort = 123u;
  static constexpr std::size_t kPacketSize = 48u;
  static constexpr std::uint32_t kSecondsTo1970 = 2'208'988'800u;  // NTP counts from 1900

  [[nodiscard]] bool is_from_server(const auto& datagram) const noexcept {
    return datagram.address == server_ && datagram.port == kPort && datagram.size >= kPacketSize;
  }

  // From a server (4), which does not refuse (stratum 0).
  [[nodiscard]] static bool has_time(std::span<const std::byte, kPacketSize> answer) noexcept {
    return (std::to_integer<unsigned>(answer[0]) & 0x7u) == 4u && answer[1] != std::byte{0};
  }

  static void print_time(std::uint32_t unix_seconds) {
    const auto of_day = unix_seconds % 86'400u;
    auto day = unix_seconds / 86'400u;
    auto year = 1970u;
    const auto is_leap = [&] {
      return year % 4u == 0u && (year % 100u != 0u || year % 400u == 0u);
    };
    while (day >= (is_leap() ? 366u : 365u)) {
      day -= is_leap() ? 366u : 365u;
      ++year;
    }
    auto month = std::size_t{0u};
    const auto lengths = std::array{31u, is_leap() ? 29u : 28u, 31u, 30u, 31u, 30u, 31u, 31u, 30u, 31u, 30u, 31u};
    while (day >= lengths[month]) {
      day -= lengths[month++];
    }
    io::println("It is {}-{:02}-{:02} {:02}:{:02}:{:02} UTC", year, month + 1u, day + 1u, of_day / 3600u,
                of_day / 60u % 60u, of_day % 60u);
  }

  void stop(const char* why) {
    io::println("Asking {} for the time failed: {}", kHost, why);
    socket_.close();
    state_ = State::Idle;
  }

  net::UdpSocket socket_{};
  net::Ipv4Address server_{};
};

}  // namespace demo

#endif
