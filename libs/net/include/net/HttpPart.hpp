#ifndef CONSULATE_NET_HTTP_PART_HPP
#define CONSULATE_NET_HTTP_PART_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "net/HttpHead.hpp"

namespace net {

enum class HttpError : std::uint8_t {
  BadUrl,
  Network,      // network_error() says what
  TooSlow,      // nothing came for a while, or the whole took too long
  Refused,      // the server's answer is not the file: status() says what
  BadResponse,  // nothing that this understands, or another part than asked for
  Cut,          // the connection ended before all had come
};

[[nodiscard]] constexpr const char* name(HttpError error) noexcept {
  switch (error) {
    case HttpError::BadUrl:
      return "not an http:// address";
    case HttpError::Network:
      return "network error";
    case HttpError::TooSlow:
      return "the server is too slow";
    case HttpError::Refused:
      return "the server does not give the file";
    case HttpError::BadResponse:
      return "the server's answer makes no sense";
    case HttpError::Cut:
      return "the connection ended too early";
  }
  return "unknown";
}

namespace detail {

// The part of the file that was asked for: where it is in what the server sends, and how much of it is still to come.
class HttpPart {
 public:
  struct Received {
    std::size_t size{0u};
    bool moved{false};  // something came, even if it was only dropped
  };

  // False if there is no such part in any file.
  [[nodiscard]] constexpr bool start(std::uint32_t first, std::uint32_t count) noexcept {
    first_ = first;
    left_ = count;
    skip_ = 0u;
    total_.reset();
    return count != 0u && count - 1u <= ~first;
  }

  // Says what is wrong if the part does not follow.
  [[nodiscard]] constexpr std::optional<HttpError> take(const HttpHead& head) noexcept {
    const auto status = head.status();
    if (status == 416u) {
      total_ = head.file_size();
    }
    if (status != 200u && status != 206u) {
      return HttpError::Refused;
    }
    if (!head.makes_sense() || !(status == 206u ? take_part(head) : take_whole(head))) {
      return HttpError::BadResponse;
    }
    return std::nullopt;
  }

  // The next bytes of the part, as far as they have come.
  template <typename Socket>
  [[nodiscard]] Received receive(Socket& socket, std::span<std::byte> out) noexcept {
    const auto dropped = drop(socket);
    const auto size = skip_ > 0u ? 0u : socket.read(out.first(std::min<std::size_t>(out.size(), left_)));
    left_ -= static_cast<std::uint32_t>(size);
    return {.size = size, .moved = dropped || size > 0u};
  }

  [[nodiscard]] constexpr bool is_complete() const noexcept { return left_ == 0u; }
  [[nodiscard]] constexpr std::optional<std::uint32_t> total() const noexcept { return total_; }

 private:
  // Drops what comes before the part. Returns whether any of it came.
  template <typename Socket>
  [[nodiscard]] bool drop(Socket& socket) noexcept {
    auto moved = false;
    while (skip_ > 0u) {
      auto unused = std::array<std::byte, 256>{};
      const auto size = socket.read(std::span{unused}.first(std::min<std::size_t>(unused.size(), skip_)));
      if (size == 0u) {
        break;
      }
      skip_ -= static_cast<std::uint32_t>(size);
      moved = true;
    }
    return moved;
  }

  // The part alone follows. False if it is another one than asked for.
  [[nodiscard]] constexpr bool take_part(const HttpHead& head) noexcept {
    const auto range = head.range();
    total_ = range ? range->total : std::nullopt;
    return range && range->first == first_ && range->last == first_ + (left_ - 1u);
  }

  // The file follows from its beginning. False if the part is not in it.
  [[nodiscard]] constexpr bool take_whole(const HttpHead& head) noexcept {
    total_ = head.length();
    skip_ = first_;
    return !total_ || (*total_ >= first_ && *total_ - first_ >= left_);
  }

  std::optional<std::uint32_t> total_{};
  std::uint32_t first_{0u};
  std::uint32_t left_{0u};
  std::uint32_t skip_{0u};
};

}  // namespace detail

}  // namespace net

#endif
