#ifndef CONSULATE_NET_HTTP_HEAD_HPP
#define CONSULATE_NET_HTTP_HEAD_HPP

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

#include "net/HttpUrl.hpp"

namespace net {

namespace detail {
// Takes a number off the beginning of the text.
[[nodiscard]] constexpr std::optional<std::uint32_t> number(std::string_view& text) noexcept {
  auto value = std::uint32_t{0u};
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
  if (parsed.ec != std::errc{}) {
    return std::nullopt;
  }
  text.remove_prefix(static_cast<std::size_t>(parsed.ptr - text.data()));
  return value;
}
[[nodiscard]] constexpr bool take(std::string_view& text, std::string_view expected) noexcept {
  if (!detail::starts_with(text, expected)) {
    return false;
  }
  text.remove_prefix(expected.size());
  return true;
}

// `field` is in small letters.
[[nodiscard]] constexpr bool is_named(std::string_view name, std::string_view field) noexcept {
  const auto lower = [](char ch) {
    return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
  };
  return std::ranges::equal(name, field, {}, lower);
}
[[nodiscard]] constexpr std::string_view trimmed(std::string_view text) noexcept {
  while (text.starts_with(' ') || text.starts_with('\t')) {
    text.remove_prefix(1u);
  }
  while (text.ends_with(' ') || text.ends_with('\t')) {
    text.remove_suffix(1u);
  }
  return text;
}
}  // namespace detail

// What comes before the data: the status, and the lines that say which part of the file follows.
class HttpHead {
 public:
  static constexpr std::size_t kMaxSize = 8192u;

  enum class Progress : std::uint8_t { More, Done, Bad };

  [[nodiscard]] constexpr Progress feed(char ch) noexcept {
    if (++size_ > kMaxSize) {
      return Progress::Bad;
    }
    if (ch != '\n') {
      if (line_size_ < line_.size()) {
        line_[line_size_] = ch;
      }
      ++line_size_;  // the rest of a long line is of no interest, but it may not be taken for a short one
      return Progress::More;
    }
    auto line = std::string_view{line_.data(), std::min(line_size_, line_.size())};
    const auto is_cut = line_size_ > line_.size();
    line_size_ = 0u;
    if (line.ends_with('\r')) {
      line.remove_suffix(1u);
    }
    if (status_ == 0u) {
      return take_status(line) ? Progress::More : Progress::Bad;
    }
    if (line.empty()) {
      return Progress::Done;
    }
    makes_sense_ = take_field(line, is_cut) && makes_sense_;
    return Progress::More;
  }

  [[nodiscard]] constexpr std::uint16_t status() const noexcept { return status_; }
  // False if a line about the data could not be understood. That does not matter if the status is a refusal.
  [[nodiscard]] constexpr bool makes_sense() const noexcept { return makes_sense_; }
  // What the server says about the size of what follows, and with status 206 about where in the file it is.
  [[nodiscard]] constexpr std::optional<std::uint32_t> length() const noexcept { return length_; }
  struct Range {
    std::uint32_t first{0u};
    std::uint32_t last{0u};
    std::optional<std::uint32_t> total{};  // of the file
  };
  [[nodiscard]] constexpr std::optional<Range> range() const noexcept { return range_; }
  // With status 416, if the server says it.
  [[nodiscard]] constexpr std::optional<std::uint32_t> file_size() const noexcept { return file_size_; }

 private:
  [[nodiscard]] constexpr bool take_status(std::string_view line) noexcept {
    if (!detail::take(line, "HTTP/1.") || line.size() < 5u || line[1] != ' ' || (line.size() > 5u && line[5] != ' ')) {
      return false;
    }
    line = detail::part(line, 2u, 3u);
    const auto status = detail::number(line);
    status_ = static_cast<std::uint16_t>(status.value_or(0u));
    return line.empty() && status_ >= 100u;
  }

  [[nodiscard]] constexpr bool take_field(std::string_view line, bool is_cut) noexcept {
    const auto colon = detail::find(line, ':');
    if (colon == line.size()) {
      return is_cut;
    }
    const auto name = detail::part(line, 0u, colon);
    auto value = detail::trimmed(detail::from(line, colon + 1u));
    if (detail::is_named(name, "content-length")) {
      length_ = detail::number(value);
      return length_ && value.empty() && !is_cut;
    }
    if (detail::is_named(name, "content-range")) {
      return take_range(value, is_cut);
    }
    // The file in pieces with their own sizes, or compressed. Servers do neither with a file like this.
    if (detail::is_named(name, "transfer-encoding") || detail::is_named(name, "content-encoding")) {
      return value == "identity";
    }
    return true;
  }

  [[nodiscard]] constexpr bool take_range(std::string_view value, bool is_cut) noexcept {
    if (detail::take(value, "bytes */")) {  // with status 416: there is no such part
      file_size_ = detail::number(value);
      return true;
    }
    range_ = Range{};
    const auto first = detail::take(value, "bytes ") ? detail::number(value) : std::nullopt;
    const auto last = first && detail::take(value, "-") ? detail::number(value) : std::nullopt;
    if (!last || !detail::take(value, "/")) {
      return false;
    }
    range_ = Range{.first = *first, .last = *last, .total = detail::number(value)};
    return (range_->total ? value.empty() : value == "*") && !is_cut;
  }

  std::array<char, 96> line_{};
  std::size_t line_size_{0u};
  std::size_t size_{0u};
  std::uint16_t status_{0u};
  bool makes_sense_{true};
  std::optional<std::uint32_t> length_{};
  std::optional<Range> range_{};
  std::optional<std::uint32_t> file_size_{};
};

namespace detail {
struct HeadRead {
  HttpHead::Progress progress{HttpHead::Progress::More};
  bool moved{false};  // something came
};

// Feeds `head` with what has arrived, up to its end.
template <typename Socket>
[[nodiscard]] HeadRead read_head(Socket& socket, HttpHead& head) noexcept {
  auto out = HeadRead{};
  auto byte = std::byte{};
  while (out.progress == HttpHead::Progress::More && socket.read({&byte, 1u}) == 1u) {
    out.moved = true;
    out.progress = head.feed(static_cast<char>(byte));
    if (out.progress == HttpHead::Progress::Done && head.status() < 200u) {
      head = HttpHead{};  // "100 Continue": the answer is still to come
      out.progress = HttpHead::Progress::More;
    }
  }
  return out;
}
}  // namespace detail

}  // namespace net

#endif
