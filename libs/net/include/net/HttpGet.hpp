#ifndef CONSULATE_NET_HTTP_GET_HPP
#define CONSULATE_NET_HTTP_GET_HPP

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include "net/Net.hpp"
#include "net/Sockets.hpp"

// Fetching a part of a file from a web server, by HTTP and without waiting:
//
//   auto http = net::HttpGet<net::LwipStack>{};
//   http.set_url("http://192.168.0.10:8000/app.rpimg");  // the text must live as long as it is used
//   http.start(160u, 4096u, now_us);  // from byte 160
//   ... in the main loop, besides Net::poll():
//   http.update(now_us);
//   const auto count = http.read(buffer, now_us);
//   ... until http.finished(), or http.error(). Keep calling both: once the data comes, read() watches the time
//
// The server need not know about parts (python3 -m http.server does not): it then sends the file from its beginning,
// and what comes before the part is dropped. There is no encryption, and no redirection is followed.

namespace net {

namespace detail {
// substr(), find() and starts_with() need a C++ library with exceptions, or a C library, with some compilers. `at` and
// `size` have to fit.
[[nodiscard]] constexpr std::string_view part(std::string_view text, std::size_t at, std::size_t size) noexcept {
  return {text.data() + at, size};
}
[[nodiscard]] constexpr std::string_view from(std::string_view text, std::size_t at) noexcept {
  return part(text, at, text.size() - at);
}
[[nodiscard]] constexpr bool starts_with(std::string_view text, std::string_view beginning) noexcept {
  return text.size() >= beginning.size() && std::ranges::equal(part(text, 0u, beginning.size()), beginning);
}
// Where the first `ch` is: the size of the text if nowhere.
[[nodiscard]] constexpr std::size_t find(std::string_view text, char ch) noexcept {
  return static_cast<std::size_t>(std::ranges::find(text, ch) - text.begin());
}
[[nodiscard]] constexpr bool belongs_in_url(char ch) noexcept {
  return ch > ' ' && ch <= '~' && ch != '#' && ch != '@' && ch != '[';
}
[[nodiscard]] constexpr std::optional<std::uint16_t> parse_port(std::string_view text) noexcept {
  auto port = std::uint16_t{0u};
  const auto* const end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, port);
  const auto is_port = parsed.ec == std::errc{} && parsed.ptr == end && port != 0u;
  return is_port ? std::optional{port} : std::nullopt;
}
}  // namespace detail

struct HttpUrl {
  std::string_view host{};
  std::uint16_t port{80u};
  std::string_view path{};
};

// "http://host[:port]/path". The path may be missing, and is then empty.
[[nodiscard]] constexpr std::optional<HttpUrl> parse_http_url(std::string_view url) noexcept {
  constexpr auto kScheme = std::string_view{"http://"};
  if (!detail::starts_with(url, kScheme) || !std::ranges::all_of(url, detail::belongs_in_url)) {
    return std::nullopt;
  }
  url.remove_prefix(kScheme.size());
  auto out = HttpUrl{};
  const auto slash = detail::find(url, '/');
  out.path = detail::from(url, slash);
  const auto server = detail::part(url, 0u, slash);
  const auto colon = detail::find(server, ':');
  out.host = detail::part(server, 0u, colon);
  if (colon != server.size()) {
    const auto port = detail::parse_port(detail::from(server, colon + 1u));
    if (!port) {
      return std::nullopt;
    }
    out.port = *port;
  }
  if (out.host.empty() || std::ranges::contains(out.host, '?')) {
    return std::nullopt;
  }
  return out;
}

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
  // Takes a number off the beginning of the text.
  [[nodiscard]] static constexpr std::optional<std::uint32_t> number(std::string_view& text) noexcept {
    auto value = std::uint32_t{0u};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{}) {
      return std::nullopt;
    }
    text.remove_prefix(static_cast<std::size_t>(parsed.ptr - text.data()));
    return value;
  }
  [[nodiscard]] static constexpr bool take(std::string_view& text, std::string_view expected) noexcept {
    if (!detail::starts_with(text, expected)) {
      return false;
    }
    text.remove_prefix(expected.size());
    return true;
  }

  [[nodiscard]] constexpr bool take_status(std::string_view line) noexcept {
    if (!take(line, "HTTP/1.") || line.size() < 5u || line[1] != ' ' || (line.size() > 5u && line[5] != ' ')) {
      return false;
    }
    line = detail::part(line, 2u, 3u);
    const auto status = number(line);
    status_ = static_cast<std::uint16_t>(status.value_or(0u));
    return line.empty() && status_ >= 100u;
  }

  // `field` is in small letters.
  [[nodiscard]] static constexpr bool is_named(std::string_view name, std::string_view field) noexcept {
    const auto lower = [](char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch; };
    return std::ranges::equal(name, field, {}, lower);
  }
  [[nodiscard]] static constexpr std::string_view trimmed(std::string_view text) noexcept {
    while (text.starts_with(' ') || text.starts_with('\t')) {
      text.remove_prefix(1u);
    }
    while (text.ends_with(' ') || text.ends_with('\t')) {
      text.remove_suffix(1u);
    }
    return text;
  }

  [[nodiscard]] constexpr bool take_field(std::string_view line, bool is_cut) noexcept {
    const auto colon = detail::find(line, ':');
    if (colon == line.size()) {
      return is_cut;
    }
    const auto name = detail::part(line, 0u, colon);
    auto value = trimmed(detail::from(line, colon + 1u));
    if (is_named(name, "content-length")) {
      length_ = number(value);
      return length_ && value.empty() && !is_cut;
    }
    if (is_named(name, "content-range")) {
      return take_range(value, is_cut);
    }
    // The file in pieces with their own sizes, or compressed. Servers do neither with a file like this.
    if (is_named(name, "transfer-encoding") || is_named(name, "content-encoding")) {
      return value == "identity";
    }
    return true;
  }

  [[nodiscard]] constexpr bool take_range(std::string_view value, bool is_cut) noexcept {
    if (take(value, "bytes */")) {  // with status 416: there is no such part
      file_size_ = number(value);
      return true;
    }
    range_ = Range{};
    const auto first = take(value, "bytes ") ? number(value) : std::nullopt;
    const auto last = first && take(value, "-") ? number(value) : std::nullopt;
    if (!last || !take(value, "/")) {
      return false;
    }
    range_ = Range{.first = *first, .last = *last, .total = number(value)};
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

struct LwipStack {
  using Socket = TcpSocket;
  static auto start_lookup(std::string_view name) noexcept { return Net::start_lookup(name); }
  static auto lookup_result() noexcept { return Net::lookup_result(); }
};

template <typename Stack>
class HttpGet {
 public:
  static constexpr std::uint64_t kSilenceUs = 20'000'000u;   // so long may nothing come, looking the name up included
  static constexpr std::uint64_t kLongestUs = 600'000'000u;  // and so long may all of it take
  static constexpr std::size_t kMaxUrl = 255u;

  HttpGet() noexcept = default;
  HttpGet(const HttpGet&) = delete;
  HttpGet& operator=(const HttpGet&) = delete;

  // Ends what runs. `url` must live as long as it is used.
  [[nodiscard]] std::expected<void, HttpError> set_url(std::string_view url) noexcept {
    stop();
    const auto parsed = url.size() <= kMaxUrl ? parse_http_url(url) : std::nullopt;
    url_ = parsed.value_or(HttpUrl{});
    return parsed ? std::expected<void, HttpError>{} : std::unexpected(HttpError::BadUrl);
  }

  // Asks for `count` bytes, at least one, from byte `first` on. Ends what runs. Everything that goes wrong is error().
  void start(std::uint32_t first, std::uint32_t count, std::uint64_t now_us) noexcept {
    stop();
    first_ = first;
    left_ = count;
    skip_ = 0u;
    head_ = HttpHead{};
    total_.reset();
    network_error_.reset();
    started_us_ = now_us;
    moved_us_ = now_us;
    if (url_.host.empty() || count == 0u || count - 1u > ~first) {
      fail(HttpError::BadUrl);
      return;
    }
    write_request();
    if (const auto started = Stack::start_lookup(url_.host); !started) {
      fail(started.error());
      return;
    }
    state_ = State::Resolving;
  }

  void update(std::uint64_t now_us) noexcept {
    switch (state_) {
      case State::Resolving:
        connect(now_us);
        break;
      case State::Connecting:
        if (socket_.connected()) {
          enter(State::Sending, now_us);
        } else if (const auto error = socket_.error()) {
          fail(*error);
        }
        break;
      case State::Sending:
        send(now_us);
        break;
      case State::Head:
        read_head(now_us);
        break;
      default:
        break;
    }
    if (is_running() && state_ != State::Body) {  // read() sees to that: something may have arrived
      check_time(now_us);
    }
  }

  // The next bytes of the part, or 0 if none have come.
  [[nodiscard]] std::size_t read(std::span<std::byte> out, std::uint64_t now_us) noexcept {
    if (state_ != State::Body) {
      return 0u;
    }
    while (skip_ > 0u) {
      auto unused = std::array<std::byte, 256>{};
      const auto size = socket_.read(std::span{unused}.first(std::min<std::size_t>(unused.size(), skip_)));
      if (size == 0u) {
        break;
      }
      skip_ -= static_cast<std::uint32_t>(size);
      moved_us_ = now_us;
    }
    const auto size = skip_ > 0u ? 0u : socket_.read(out.first(std::min<std::size_t>(out.size(), left_)));
    if (size > 0u) {
      left_ -= static_cast<std::uint32_t>(size);
      moved_us_ = now_us;
    }
    if (left_ == 0u) {
      socket_.abort();  // more of the file may be on its way
      state_ = State::Finished;
    } else if (socket_.finished()) {
      fail(HttpError::Cut);
    } else {
      check_time(now_us);
    }
    return size;
  }

  void stop() noexcept {
    socket_.abort();
    state_ = State::Idle;
    error_.reset();
  }

  [[nodiscard]] bool finished() const noexcept { return state_ == State::Finished; }
  [[nodiscard]] std::optional<HttpError> error() const noexcept { return error_; }
  [[nodiscard]] std::optional<NetError> network_error() const noexcept { return network_error_; }
  // 0 until the server has answered.
  [[nodiscard]] std::uint16_t status() const noexcept { return head_.status(); }
  // The size of the whole file, once the server has said it. Also if the part is not in it, which is an error.
  [[nodiscard]] std::optional<std::uint32_t> total() const noexcept { return total_; }

 private:
  enum class State : std::uint8_t { Idle, Resolving, Connecting, Sending, Head, Body, Finished };

  [[nodiscard]] bool is_running() const noexcept { return state_ != State::Idle && state_ != State::Finished; }

  void check_time(std::uint64_t now_us) noexcept {
    if (now_us - moved_us_ > kSilenceUs || now_us - started_us_ > kLongestUs) {
      fail(HttpError::TooSlow);
    }
  }
  void enter(State state, std::uint64_t now_us) noexcept {
    state_ = state;
    moved_us_ = now_us;
  }
  void fail(HttpError error) noexcept {
    stop();
    error_ = error;
  }
  void fail(NetError error) noexcept {
    fail(HttpError::Network);
    network_error_ = error;
  }

  void write_request() noexcept {
    request_size_ = 0u;
    sent_ = 0u;
    const auto put = [&](std::string_view text) {
      request_size_ = static_cast<std::size_t>(
          std::ranges::copy(text, request_.begin() + static_cast<std::ptrdiff_t>(request_size_)).out -
          request_.begin());
    };
    const auto put_number = [&](std::uint32_t value) {
      auto digits = std::array<char, 10>{};
      const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value).ptr;
      put({digits.data(), static_cast<std::size_t>(end - digits.data())});
    };
    put("GET ");
    put(url_.path.starts_with('/') ? "" : "/");
    put(url_.path);
    put(" HTTP/1.1\r\nHost: ");
    put(url_.host);
    if (url_.port != 80u) {
      put(":");
      put_number(url_.port);
    }
    put("\r\nRange: bytes=");
    put_number(first_);
    put("-");
    put_number(first_ + (left_ - 1u));
    put("\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
  }

  // Once the address is known.
  void connect(std::uint64_t now_us) noexcept {
    const auto address = Stack::lookup_result();
    if (!address) {
      return;
    }
    if (!*address) {
      fail(address->error());
    } else if (const auto connected = socket_.connect(**address, url_.port); !connected) {
      fail(connected.error());
    } else {
      enter(State::Connecting, now_us);
    }
  }

  void send(std::uint64_t now_us) noexcept {
    sent_ += socket_.write(std::as_bytes(std::span{request_}.first(request_size_).subspan(sent_)));
    if (sent_ == request_size_) {
      socket_.flush();
      enter(State::Head, now_us);
    } else if (!socket_.connected()) {
      fail(HttpError::Cut);
    }
  }

  void read_head(std::uint64_t now_us) noexcept {
    auto byte = std::byte{};
    while (socket_.read({&byte, 1u}) == 1u) {
      moved_us_ = now_us;
      const auto progress = head_.feed(static_cast<char>(byte));
      if (progress == HttpHead::Progress::Bad) {
        fail(HttpError::BadResponse);
        return;
      }
      if (progress == HttpHead::Progress::Done && head_.status() < 200u) {
        head_ = HttpHead{};  // "100 Continue": the answer is still to come
      } else if (progress == HttpHead::Progress::Done) {
        take_head();
        return;
      }
    }
    if (socket_.finished()) {
      fail(HttpError::Cut);
    }
  }

  void take_head() noexcept {
    if (head_.status() != 200u && head_.status() != 206u) {
      if (head_.status() == 416u) {
        total_ = head_.file_size();
      }
      fail(HttpError::Refused);
      return;
    }
    if (!head_.makes_sense() || !(head_.status() == 206u ? take_part() : take_whole())) {
      fail(HttpError::BadResponse);
      return;
    }
    state_ = State::Body;
  }

  // The part alone follows. False if it is another one than asked for.
  [[nodiscard]] bool take_part() noexcept {
    const auto range = head_.range();
    total_ = range ? range->total : std::nullopt;
    return range && range->first == first_ && range->last == first_ + (left_ - 1u);
  }

  // The file follows from its beginning. False if the part is not in it.
  [[nodiscard]] bool take_whole() noexcept {
    total_ = head_.length();
    skip_ = first_;
    return !total_ || (*total_ >= first_ && *total_ - first_ >= left_);
  }

  HttpUrl url_{};
  typename Stack::Socket socket_{};
  State state_{State::Idle};
  std::optional<HttpError> error_{};
  std::optional<NetError> network_error_{};
  HttpHead head_{};
  std::optional<std::uint32_t> total_{};
  std::uint32_t first_{0u};
  std::uint32_t left_{0u};
  std::uint32_t skip_{0u};
  std::uint64_t started_us_{0u};
  std::uint64_t moved_us_{0u};
  std::array<char, kMaxUrl + 160u> request_{};
  std::size_t request_size_{0u};
  std::size_t sent_{0u};
};

}  // namespace net

#endif
