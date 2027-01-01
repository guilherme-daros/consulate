#ifndef CONSULATE_NET_HTTP_GET_HPP
#define CONSULATE_NET_HTTP_GET_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include "net/HttpCall.hpp"
#include "net/HttpHead.hpp"
#include "net/HttpPart.hpp"
#include "net/HttpUrl.hpp"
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
  static constexpr std::size_t kMaxUrl = detail::HttpRequest::kMaxUrl;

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
    head_ = HttpHead{};
    network_error_.reset();
    started_us_ = now_us;
    moved_us_ = now_us;
    if (!part_.start(first, count) || url_.host.empty()) {
      fail(HttpError::BadUrl);
      return;
    }
    if (const auto started = call_.start(url_, first, count); !started) {
      fail(started.error());
      return;
    }
    state_ = State::Calling;
  }

  void update(std::uint64_t now_us) noexcept {
    if (state_ == State::Calling) {
      call(now_us);
    } else if (state_ == State::Head) {
      read_head(now_us);
    }
    if (state_ == State::Calling || state_ == State::Head) {  // read() sees to the rest: something may have arrived
      check_time(now_us);
    }
  }

  // The next bytes of the part, or 0 if none have come.
  [[nodiscard]] std::size_t read(std::span<std::byte> out, std::uint64_t now_us) noexcept {
    if (state_ != State::Body) {
      return 0u;
    }
    const auto received = part_.receive(call_.socket(), out);
    if (received.moved) {
      moved_us_ = now_us;
    }
    if (part_.is_complete()) {
      call_.socket().abort();  // more of the file may be on its way
      state_ = State::Finished;
    } else if (call_.socket().finished()) {
      fail(HttpError::Cut);
    } else {
      check_time(now_us);
    }
    return received.size;
  }

  void stop() noexcept {
    call_.socket().abort();
    state_ = State::Idle;
    error_.reset();
  }

  [[nodiscard]] bool finished() const noexcept { return state_ == State::Finished; }
  [[nodiscard]] std::optional<HttpError> error() const noexcept { return error_; }
  [[nodiscard]] std::optional<NetError> network_error() const noexcept { return network_error_; }
  // 0 until the server has answered.
  [[nodiscard]] std::uint16_t status() const noexcept { return head_.status(); }
  // The size of the whole file, once the server has said it. Also if the part is not in it, which is an error.
  [[nodiscard]] std::optional<std::uint32_t> total() const noexcept { return part_.total(); }

 private:
  enum class State : std::uint8_t { Idle, Calling, Head, Body, Finished };

  void check_time(std::uint64_t now_us) noexcept {
    if (now_us - moved_us_ > kSilenceUs || now_us - started_us_ > kLongestUs) {
      fail(HttpError::TooSlow);
    }
  }
  void fail(HttpError error) noexcept {
    stop();
    error_ = error;
  }
  void fail(NetError error) noexcept {
    fail(HttpError::Network);
    network_error_ = error;
  }

  void call(std::uint64_t now_us) noexcept {
    using Progress = typename detail::HttpCall<Stack>::Progress;
    const auto progress = call_.update(url_.port);
    if (!progress) {
      fail(progress.error());
    } else if (*progress == Progress::Cut) {
      fail(HttpError::Cut);
    } else if (*progress != Progress::Waiting) {
      moved_us_ = now_us;
      state_ = *progress == Progress::Sent ? State::Head : State::Calling;
    }
  }

  void read_head(std::uint64_t now_us) noexcept {
    const auto got = detail::read_head(call_.socket(), head_);
    if (got.moved) {
      moved_us_ = now_us;
    }
    if (got.progress == HttpHead::Progress::Bad) {
      fail(HttpError::BadResponse);
    } else if (got.progress == HttpHead::Progress::Done) {
      take_head();
    } else if (call_.socket().finished()) {
      fail(HttpError::Cut);
    }
  }

  void take_head() noexcept {
    if (const auto wrong = part_.take(head_)) {
      fail(*wrong);
      return;
    }
    state_ = State::Body;
  }

  HttpUrl url_{};
  detail::HttpCall<Stack> call_{};
  State state_{State::Idle};
  std::optional<HttpError> error_{};
  std::optional<NetError> network_error_{};
  HttpHead head_{};
  detail::HttpPart part_{};
  std::uint64_t started_us_{0u};
  std::uint64_t moved_us_{0u};
};

}  // namespace net

#endif
