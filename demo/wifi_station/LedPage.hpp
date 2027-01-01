#ifndef CONSULATE_DEMO_WIFI_STATION_LED_PAGE_HPP
#define CONSULATE_DEMO_WIFI_STATION_LED_PAGE_HPP

// A web page with a button for the LED: just enough of an HTTP server for a browser. It knows no LED, only if one
// should be lit.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "net/Net.hpp"
#include "net/Sockets.hpp"

namespace demo {

class LedPage {
 public:
  static constexpr std::uint16_t kPort = 80u;
  // For the whole of a request. Browsers also open connections that they then do not use.
  static constexpr std::uint64_t kTimeLimitUs = 5'000'000u;

  [[nodiscard]] std::expected<void, net::NetError> start() noexcept { return listener_.listen(kPort); }
  [[nodiscard]] bool started() const noexcept { return listener_.listening(); }

  void update(std::uint64_t now_us, bool& lit) noexcept {
    for (auto& visitor : visitors_) {
      if (!visitor.busy) {
        if (!listener_.accept(visitor.socket)) {
          continue;
        }
        visitor.start(now_us);
      }
      visitor.update(now_us, lit);
    }
  }

 private:
  static constexpr std::string_view kOn =
      "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
      "<!doctype html><meta name=viewport content=\"width=device-width\"><title>Pico W</title>"
      "<style>body{font:1.5em sans-serif;text-align:center;margin-top:20vh}button{font:inherit;padding:1em 2em}</style>"
      "<p>The LED is on<form method=post action=/off><button>Turn it off</button></form>";
  static constexpr std::string_view kOff =
      "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
      "<!doctype html><meta name=viewport content=\"width=device-width\"><title>Pico W</title>"
      "<style>body{font:1.5em sans-serif;text-align:center;margin-top:20vh}button{font:inherit;padding:1em 2em}</style>"
      "<p>The LED is off<form method=post action=/on><button>Turn it on</button></form>";
  // Back to the page, so that loading it again does not press the button again.
  static constexpr std::string_view kSwitched =
      "HTTP/1.1 303 See Other\r\nLocation: /\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
  static constexpr std::string_view kNotFound =
      "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";

  // Not `request.starts_with()`: it goes through `substr`, which on some GCCs refers to a throwing libstdc++ helper
  // that a -nostdlib build does not have.
  [[nodiscard]] static bool begins(std::string_view request, std::string_view prefix) noexcept {
    return request.size() >= prefix.size() && std::string_view{request.data(), prefix.size()} == prefix;
  }

  // Only a POST switches: browsers may GET a page unasked. Any page open on the same network can send one too, which
  // is harmless for an LED and would not be for much else.
  [[nodiscard]] static std::string_view answer(std::string_view request, bool& lit) noexcept {
    if (begins(request, "GET / ")) {
      return lit ? kOn : kOff;
    }
    if (begins(request, "POST /on ") || begins(request, "POST /off ")) {
      lit = begins(request, "POST /on ");
      return kSwitched;
    }
    return kNotFound;
  }

  struct Visitor {
    net::TcpSocket socket{};
    std::array<char, 16> request{};  // its beginning, which is all that matters here
    std::size_t request_length{0u};
    unsigned line_ends{0u};  // in a row: two end the request
    std::string_view response{};
    std::uint64_t started_us{0u};
    bool busy{false};

    void start(std::uint64_t now_us) noexcept {
      request_length = 0u;
      line_ends = 0u;
      response = {};
      started_us = now_us;
      busy = true;
    }

    void read() noexcept {
      auto bytes = std::array<std::byte, 128>{};
      while (const auto size = socket.read(bytes)) {
        for (const auto byte : std::span{bytes}.first(size)) {
          take(static_cast<char>(byte));
        }
      }
    }

    void update(std::uint64_t now_us, bool& lit) noexcept {
      read();
      if (line_ends >= 2u && response.empty()) {
        response = answer({request.data(), request_length}, lit);
      }
      if (!response.empty()) {
        response.remove_prefix(socket.write(std::as_bytes(std::span{response})));
        if (response.empty()) {
          socket.close();  // once it is sent
          busy = false;
          return;
        }
      }
      if (now_us - started_us > kTimeLimitUs || !socket.connected() || (socket.finished() && response.empty())) {
        socket.abort();
        busy = false;
      }
    }

    void take(char ch) noexcept {
      if (line_ends >= 2u) {
        return;  // a body, which nothing here has a use for
      }
      if (ch == '\n') {
        ++line_ends;
      } else if (ch != '\r') {
        line_ends = 0u;
      }
      if (request_length < request.size()) {
        request[request_length++] = ch;
      }
    }
  };

  net::TcpListener listener_{};
  std::array<Visitor, 3> visitors_{};
};

}  // namespace demo

#endif
