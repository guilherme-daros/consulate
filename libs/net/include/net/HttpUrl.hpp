#ifndef CONSULATE_NET_HTTP_URL_HPP
#define CONSULATE_NET_HTTP_URL_HPP

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>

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

}  // namespace net

#endif
