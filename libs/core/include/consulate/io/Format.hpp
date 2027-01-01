#ifndef CONSULATE_IO_FORMAT_HPP
#define CONSULATE_IO_FORMAT_HPP

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "consulate/io/FormatCheck.hpp"
#include "consulate/io/FormatSpec.hpp"
#include "consulate/io/FormatValue.hpp"

// Zero-heap, -nostdlib-compatible C++23 consteval-checked formatting and printing.
//
// Provides std::print / std::println ergonomics without <print>, <format>, <cstdio>,
// libstdc++ locale/Unicode tables, or dynamic memory allocation:
//   - Format strings are parsed and type-checked against argument types at compile
//     time via a consteval BasicFormatString constructor (works under -fno-exceptions).
//   - Runtime formatting uses type-erased stack FormatArg descriptors so there is a
//     single shared vprint loop in Flash regardless of how many call sites exist.
//   - Streams directly to any sink (UsbSerial, Uart, BufferSink, or lambda).
//   - Extensible to custom types via consulate::io::Formatter<T> specialization.

namespace consulate::io {

// Forward declaration of the optional compile-time default sink.
// Define once at the top of a translation unit to enable sink-less io::print / io::println:
//
//   struct consulate::io::DefaultSink { using type = MySerial; };
//   // or:
//   struct consulate::io::DefaultSink : MySerial {};
//   // or for a custom/stateful sink:
//   struct consulate::io::DefaultSink {
//     static constexpr std::string_view kLineEnding = "\r\n";
//     static void write(std::string_view sv) noexcept { ... }
//   };
struct DefaultSink;

// Any sink supporting write_all(sv), puts(sv), write(sv), or operator()(sv).
template <typename Sink>
concept WriteSink = requires(Sink& s, std::string_view sv) { s.write_all(sv); } ||
                    requires(Sink& s, std::string_view sv) { s.puts(sv); } ||
                    requires(Sink& s, std::string_view sv) { s.write(sv); } || std::invocable<Sink&, std::string_view>;

// Fixed-capacity stack/static string buffer sink (zero heap, truncates safely).
template <std::size_t Capacity>
class BufferSink {
 public:
  void write(std::string_view sv) noexcept {
    const std::size_t remaining = Capacity - size_;
    const std::size_t n = sv.size() < remaining ? sv.size() : remaining;
    for (std::size_t i = 0u; i < n; ++i) {
      data_[size_ + i] = sv[i];
    }
    size_ += n;
    total_written_ += sv.size();
  }

  void clear() noexcept {
    size_ = 0u;
    total_written_ = 0u;
  }

  [[nodiscard]] std::string_view view() const noexcept { return std::string_view(data_.data(), size_); }
  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  [[nodiscard]] std::size_t total_written() const noexcept { return total_written_; }
  [[nodiscard]] bool truncated() const noexcept { return total_written_ > Capacity; }

 private:
  std::array<char, Capacity> data_{};
  std::size_t size_ = 0u;
  std::size_t total_written_ = 0u;
};

namespace detail {

template <WriteSink Sink>
OutputStream make_output_stream(Sink& sink) noexcept {
  auto thunk = [](void* ctx, std::string_view sv) noexcept {
    auto& s = *static_cast<Sink*>(ctx);
    if constexpr (requires { s.write_all(sv); }) {
      s.write_all(sv);
    } else if constexpr (requires { s.puts(sv); }) {
      s.puts(sv);
    } else if constexpr (requires { s.write(sv); }) {
      (void)s.write(sv);
    } else {
      s(sv);
    }
  };
  return OutputStream{thunk, static_cast<void*>(const_cast<std::remove_const_t<Sink>*>(&sink))};
}

template <typename S>
struct ResolveStaticSink {
  using type = S;
};

template <typename S>
  requires requires { typename S::type; }
struct ResolveStaticSink<S> {
  using type = typename S::type;
};

template <typename S>
concept StaticWriteSink = requires(std::string_view sv) { S::write_all(sv); } || requires(std::string_view sv) {
  S::puts(sv);
} || requires(std::string_view sv) { S::write(sv); };

template <StaticWriteSink Target>
OutputStream make_static_output_stream() noexcept {
  auto thunk = [](void*, std::string_view sv) noexcept {
    if constexpr (requires { Target::write_all(sv); }) {
      Target::write_all(sv);
    } else if constexpr (requires { Target::puts(sv); }) {
      Target::puts(sv);
    } else {
      (void)Target::write(sv);
    }
  };
  return OutputStream{thunk, nullptr};
}

template <StaticWriteSink Target, typename... Args>
void vprint_static(std::string_view fmt, const Args&... args) noexcept {
  const OutputStream out = make_static_output_stream<Target>();
  if constexpr (sizeof...(Args) == 0u) {
    vprint(out, fmt, std::span<const FormatArg>{});
  } else {
    const std::array<FormatArg, sizeof...(Args)> table{make_format_arg(args)...};
    vprint(out, fmt, table);
  }
}

template <typename Sink>
constexpr std::string_view line_ending_for() noexcept {
  using S = std::remove_cvref_t<Sink>;
  if constexpr (requires { S::kLineEnding; }) {
    return S::kLineEnding;
  } else {
    return "\n";
  }
}

}  // namespace detail

// Compile-time validated format string wrapper (mirrors std::basic_format_string).
template <typename... Args>
struct BasicFormatString {
  std::string_view str;

  template <std::convertible_to<std::string_view> S>
  consteval BasicFormatString(const S& s) : str(s) {
    detail::validate_format_string<std::remove_cvref_t<Args>...>(str);
  }
};

template <typename... Args>
using FormatString = BasicFormatString<std::type_identity_t<Args>...>;

// Formats and writes directly into any WriteSink without newline.
template <WriteSink Sink, typename... Args>
  requires(detail::Formattable<Args> && ...)
void print(Sink&& sink, FormatString<Args...> fmt, const Args&... args) noexcept {
  const OutputStream out = detail::make_output_stream(sink);
  if constexpr (sizeof...(Args) == 0u) {
    detail::vprint(out, fmt.str, std::span<const detail::FormatArg>{});
  } else {
    const std::array<detail::FormatArg, sizeof...(Args)> table{detail::make_format_arg(args)...};
    detail::vprint(out, fmt.str, table);
  }
}

// Formats and writes directly into any WriteSink followed by the sink's line ending
// ("\n" by default, or Sink::kLineEnding such as "\r\n" for serial terminals).
template <WriteSink Sink, typename... Args>
  requires(detail::Formattable<Args> && ...)
void println(Sink&& sink, FormatString<Args...> fmt, const Args&... args) noexcept {
  print(sink, fmt, args...);
  detail::make_output_stream(sink).write(detail::line_ending_for<Sink>());
}

// Emits just the sink's line ending.
template <WriteSink Sink>
void println(Sink&& sink) noexcept {
  detail::make_output_stream(sink).write(detail::line_ending_for<Sink>());
}

// Formats and writes to the compile-time consulate::io::DefaultSink without newline.
template <typename... Args, typename Sink = DefaultSink>
  requires(detail::Formattable<Args> && ...)
void print(FormatString<Args...> fmt, const Args&... args) noexcept {
  static_assert(
      requires { sizeof(Sink); },
      "No default sink configured. Define: struct consulate::io::DefaultSink { using type = YourSink; };");
  if constexpr (requires { sizeof(Sink); }) {
    using Target = typename detail::ResolveStaticSink<Sink>::type;
    static_assert(detail::StaticWriteSink<Target>,
                  "consulate::io::DefaultSink target must provide static write_all(sv), puts(sv), or write(sv).");
    if constexpr (detail::StaticWriteSink<Target>) {
      detail::vprint_static<Target>(fmt.str, args...);
    }
  }
}

// Formats and writes to the compile-time consulate::io::DefaultSink followed by its line ending.
template <typename... Args, typename Sink = DefaultSink>
  requires(detail::Formattable<Args> && ...)
void println(FormatString<Args...> fmt, const Args&... args) noexcept {
  static_assert(
      requires { sizeof(Sink); },
      "No default sink configured. Define: struct consulate::io::DefaultSink { using type = YourSink; };");
  if constexpr (requires { sizeof(Sink); }) {
    using Target = typename detail::ResolveStaticSink<Sink>::type;
    static_assert(detail::StaticWriteSink<Target>,
                  "consulate::io::DefaultSink target must provide static write_all(sv), puts(sv), or write(sv).");
    if constexpr (detail::StaticWriteSink<Target>) {
      detail::vprint_static<Target>(fmt.str, args...);
      detail::make_static_output_stream<Target>().write(detail::line_ending_for<Target>());
    }
  }
}

// Emits just the compile-time consulate::io::DefaultSink's line ending.
template <typename Sink = DefaultSink>
void println() noexcept {
  static_assert(
      requires { sizeof(Sink); },
      "No default sink configured. Define: struct consulate::io::DefaultSink { using type = YourSink; };");
  if constexpr (requires { sizeof(Sink); }) {
    using Target = typename detail::ResolveStaticSink<Sink>::type;
    static_assert(detail::StaticWriteSink<Target>,
                  "consulate::io::DefaultSink target must provide static write_all(sv), puts(sv), or write(sv).");
    if constexpr (detail::StaticWriteSink<Target>) {
      detail::make_static_output_stream<Target>().write(detail::line_ending_for<Target>());
    }
  }
}

// Formats into a caller-provided span<char> (zero heap, truncates safely) and returns the written slice.
template <typename... Args>
  requires(detail::Formattable<Args> && ...)
[[nodiscard]] std::string_view format_to(std::span<char> dst, FormatString<Args...> fmt, const Args&... args) noexcept {
  std::size_t used = 0u;
  auto sink = [&](std::string_view sv) noexcept {
    const std::size_t rem = dst.size() - used;
    const std::size_t n = sv.size() < rem ? sv.size() : rem;
    for (std::size_t i = 0u; i < n; ++i) {
      dst[used + i] = sv[i];
    }
    used += n;
  };
  print(sink, fmt, args...);
  return std::string_view(dst.data(), used);
}

}  // namespace consulate::io

#endif
