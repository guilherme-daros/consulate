#ifndef CONSULATE_NET_HTTP_CALL_HPP
#define CONSULATE_NET_HTTP_CALL_HPP

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "net/HttpUrl.hpp"
#include "net/Net.hpp"

namespace net {

namespace detail {

// The text that asks for a part of a file, and how much of it has been sent.
class HttpRequest {
 public:
  static constexpr std::size_t kMaxUrl = 255u;

  void write(const HttpUrl& url, std::uint32_t first, std::uint32_t count) noexcept {
    size_ = 0u;
    sent_ = 0u;
    const auto put = [&](std::string_view text) {
      size_ = static_cast<std::size_t>(std::ranges::copy(text, text_.begin() + static_cast<std::ptrdiff_t>(size_)).out -
                                       text_.begin());
    };
    const auto put_number = [&](std::uint32_t value) {
      auto digits = std::array<char, 10>{};
      const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value).ptr;
      put({digits.data(), static_cast<std::size_t>(end - digits.data())});
    };
    put("GET ");
    put(url.path.starts_with('/') ? "" : "/");
    put(url.path);
    put(" HTTP/1.1\r\nHost: ");
    put(url.host);
    if (url.port != 80u) {
      put(":");
      put_number(url.port);
    }
    put("\r\nRange: bytes=");
    put_number(first);
    put("-");
    put_number(first + (count - 1u));
    put("\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
  }

  [[nodiscard]] std::span<const std::byte> unsent() const noexcept {
    return std::as_bytes(std::span{text_}.first(size_).subspan(sent_));
  }
  void take_sent(std::size_t count) noexcept { sent_ += count; }

 private:
  std::array<char, kMaxUrl + 160u> text_{};
  std::size_t size_{0u};
  std::size_t sent_{0u};
};

// Finds the server, connects to it and sends the request.
template <typename Stack>
class HttpCall {
 public:
  enum class Progress : std::uint8_t { Waiting, Moved, Sent, Cut };
  using Result = std::expected<Progress, NetError>;

  [[nodiscard]] std::expected<void, NetError> start(const HttpUrl& url, std::uint32_t first,
                                                    std::uint32_t count) noexcept {
    step_ = Step::Resolving;
    request_.write(url, first, count);
    return Stack::start_lookup(url.host);
  }

  // Until it is Sent or Cut, or fails.
  [[nodiscard]] Result update(std::uint16_t port) noexcept {
    switch (step_) {
      case Step::Resolving:
        return connect(port);
      case Step::Connecting:
        return await_connection();
      case Step::Sending:
        return send();
    }
    return Progress::Waiting;
  }

  [[nodiscard]] typename Stack::Socket& socket() noexcept { return socket_; }

 private:
  enum class Step : std::uint8_t { Resolving, Connecting, Sending };

  // Once the address is known.
  [[nodiscard]] Result connect(std::uint16_t port) noexcept {
    const auto address = Stack::lookup_result();
    if (!address) {
      return Progress::Waiting;
    }
    if (!*address) {
      return std::unexpected(address->error());
    }
    if (const auto connected = socket_.connect(**address, port); !connected) {
      return std::unexpected(connected.error());
    }
    step_ = Step::Connecting;
    return Progress::Moved;
  }

  [[nodiscard]] Result await_connection() noexcept {
    if (socket_.connected()) {
      step_ = Step::Sending;
      return Progress::Moved;
    }
    if (const auto error = socket_.error()) {
      return std::unexpected(*error);
    }
    return Progress::Waiting;
  }

  [[nodiscard]] Result send() noexcept {
    request_.take_sent(socket_.write(request_.unsent()));
    if (request_.unsent().empty()) {
      socket_.flush();
      return Progress::Sent;
    }
    return socket_.connected() ? Progress::Waiting : Progress::Cut;
  }

  typename Stack::Socket socket_{};
  HttpRequest request_{};
  Step step_{Step::Resolving};
};

}  // namespace detail

}  // namespace net

#endif
