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

// Zero-soft-float fixed-point integer wrapper (e.g. Fixed<1>{245} -> "24.5").
// Useful on Cortex-M0+ where hardware FPU is absent and soft-float adds Flash overhead.
template <std::uint8_t Decimals>
struct Fixed {
  static_assert(Decimals >= 1u && Decimals <= 9u, "Fixed<Decimals> supports 1..9 decimal places");
  std::int32_t scaled = 0;
};

// Parsed C++23-style format specification:
//   [ [fill] align ] [ sign ] [ '#' ] [ '0' ] [ width ] [ '.' precision ] [ type ]
struct FormatSpec {
  char fill = ' ';
  char align = '\0';  // '\0' (default), '<', '>', '^'
  char sign = '-';    // '-', '+', ' '
  bool alt_form = false;
  bool zero_pad = false;
  std::uint16_t width = 0u;
  bool has_precision = false;
  std::uint16_t precision = 0u;
  char type = '\0';  // '\0', 'd', 'x', 'X', 'b', 'B', 'o', 'c', 's', 'f', 'p'
};

// Type-erased emit callback used by Formatters and vprint.
struct OutputStream {
  using EmitFn = void (*)(void*, std::string_view) noexcept;

  EmitFn fn = nullptr;
  void* ctx = nullptr;

  void write(std::string_view sv) const noexcept {
    if (!sv.empty() && fn != nullptr) {
      fn(ctx, sv);
    }
  }

  void write_char(char ch) const noexcept { write(std::string_view(&ch, 1u)); }

  void write_repeated(char ch, std::size_t count) const noexcept {
    if (count == 0u || fn == nullptr) {
      return;
    }
    std::array<char, 16> chunk{};
    chunk.fill(ch);
    while (count > 0u) {
      const std::size_t step = count < chunk.size() ? count : chunk.size();
      fn(ctx, std::string_view(chunk.data(), step));
      count -= step;
    }
  }
};

// Primary customization point for user-defined types.
// Specialize consulate::io::Formatter<MyType> with:
//   static constexpr bool validate(const consulate::io::FormatSpec& spec);
//   static void format(const MyType& value, const consulate::io::FormatSpec& spec, consulate::io::OutputStream out)
//   noexcept;
template <typename T, typename Enable = void>
struct Formatter;

// Forward declaration of the optional compile-time default sink.
// Define once at the top of a translation unit to enable sink-less io::print / io::println:
//
//   struct consulate::io::DefaultSink { using type = rp2040::usb::UsbSerial; };
//   // or:
//   struct consulate::io::DefaultSink : rp2040::usb::UsbSerial {};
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

// Non-constexpr error hooks called inside consteval validation so -fno-exceptions
// builds still fail compilation with clear, specific diagnostics.
void format_error_unclosed_brace() noexcept;
void format_error_stray_closing_brace() noexcept;
void format_error_too_few_arguments() noexcept;
void format_error_too_many_arguments() noexcept;
void format_error_argument_index_out_of_range() noexcept;
void format_error_mixed_indexing() noexcept;
void format_error_invalid_format_spec() noexcept;
void format_error_invalid_type_specifier() noexcept;
void format_error_precision_not_allowed() noexcept;
void format_error_alternate_form_not_allowed() noexcept;
void format_error_sign_not_allowed() noexcept;
void format_error_zero_pad_not_allowed() noexcept;
void format_error_custom_formatter_rejected_spec() noexcept;

template <typename T>
struct IsFixed : std::false_type {};

template <std::uint8_t Decimals>
struct IsFixed<Fixed<Decimals>> : std::true_type {};

template <typename T>
inline constexpr bool kIsFixed = IsFixed<std::remove_cvref_t<T>>::value;

template <typename T>
struct IsCharArray : std::false_type {};

template <std::size_t N>
struct IsCharArray<char[N]> : std::true_type {};

template <std::size_t N>
struct IsCharArray<const char[N]> : std::true_type {};

template <typename T>
concept StringLike =
    std::same_as<std::remove_cvref_t<T>, std::string_view> || std::same_as<std::remove_cvref_t<T>, const char*> ||
    std::same_as<std::remove_cvref_t<T>, char*> || IsCharArray<std::remove_cvref_t<T>>::value;

template <typename T>
concept IntLike = std::integral<std::remove_cvref_t<T>> && !std::same_as<std::remove_cvref_t<T>, bool> &&
                  !std::same_as<std::remove_cvref_t<T>, char>;

template <typename T>
concept PointerLike =
    std::same_as<std::remove_cvref_t<T>, const void*> || std::same_as<std::remove_cvref_t<T>, void*> ||
    std::same_as<std::remove_cvref_t<T>, std::nullptr_t>;

template <typename T>
concept CustomFormattable = requires(const std::remove_cvref_t<T>& v, const FormatSpec& spec, OutputStream out) {
  { Formatter<std::remove_cvref_t<T>>::validate(spec) } -> std::convertible_to<bool>;
  { Formatter<std::remove_cvref_t<T>>::format(v, spec, out) };
};

template <typename T>
concept Formattable = IntLike<T> || std::same_as<std::remove_cvref_t<T>, bool> ||
                      std::same_as<std::remove_cvref_t<T>, char> || StringLike<T> || PointerLike<T> ||
                      std::floating_point<std::remove_cvref_t<T>> || kIsFixed<T> || CustomFormattable<T>;

constexpr bool is_digit(char ch) noexcept { return ch >= '0' && ch <= '9'; }

constexpr bool is_align(char ch) noexcept { return ch == '<' || ch == '>' || ch == '^'; }

// Freestanding string_view helpers (avoid std::string_view::substr's __throw_out_of_range_fmt
// and std::string_view::find's libc memchr dependency under -nostdlib).
constexpr std::string_view slice(std::string_view sv, std::size_t pos, std::size_t len) noexcept {
  return std::string_view(sv.data() + pos, len);
}

constexpr std::string_view slice_from(std::string_view sv, std::size_t pos) noexcept {
  return std::string_view(sv.data() + pos, sv.size() - pos);
}

constexpr std::size_t find_char(std::string_view sv, char ch) noexcept {
  for (std::size_t i = 0u; i < sv.size(); ++i) {
    if (sv[i] == ch) {
      return i;
    }
  }
  return std::string_view::npos;
}

constexpr bool parse_spec(std::string_view raw, FormatSpec& spec) noexcept {
  std::size_t i = 0u;
  const std::size_t n = raw.size();

  // Optional [fill] align
  if (i + 1u < n && is_align(raw[i + 1u])) {
    if (raw[i] == '{' || raw[i] == '}') {
      return false;
    }
    spec.fill = raw[i];
    spec.align = raw[i + 1u];
    i += 2u;
  } else if (i < n && is_align(raw[i])) {
    spec.align = raw[i];
    ++i;
  }

  // Optional sign
  if (i < n && (raw[i] == '+' || raw[i] == '-' || raw[i] == ' ')) {
    spec.sign = raw[i];
    ++i;
  }

  // Optional '#'
  if (i < n && raw[i] == '#') {
    spec.alt_form = true;
    ++i;
  }

  // Optional '0' (zero-pad)
  if (i < n && raw[i] == '0') {
    spec.zero_pad = true;
    ++i;
  }

  // Optional width
  if (i < n && is_digit(raw[i])) {
    if (raw[i] == '0') {
      return false;
    }
    std::uint32_t w = 0u;
    while (i < n && is_digit(raw[i])) {
      w = w * 10u + static_cast<std::uint32_t>(raw[i] - '0');
      if (w > 1024u) {
        return false;
      }
      ++i;
    }
    spec.width = static_cast<std::uint16_t>(w);
  }

  // Optional '.' precision
  if (i < n && raw[i] == '.') {
    ++i;
    if (i >= n || !is_digit(raw[i])) {
      return false;
    }
    spec.has_precision = true;
    std::uint32_t p = 0u;
    while (i < n && is_digit(raw[i])) {
      p = p * 10u + static_cast<std::uint32_t>(raw[i] - '0');
      if (p > 1024u) {
        return false;
      }
      ++i;
    }
    spec.precision = static_cast<std::uint16_t>(p);
  }

  // Optional single presentation type character
  if (i < n) {
    spec.type = raw[i];
    ++i;
  }

  return i == n;
}

template <typename T>
consteval void validate_arg_spec(const FormatSpec& spec) {
  using U = std::remove_cvref_t<T>;

  if constexpr (CustomFormattable<U>) {
    if (!Formatter<U>::validate(spec)) {
      format_error_custom_formatter_rejected_spec();
    }
  } else if constexpr (IntLike<U>) {
    if (spec.has_precision) {
      format_error_precision_not_allowed();
    }
    switch (spec.type) {
      case '\0':
      case 'd':
      case 'x':
      case 'X':
      case 'b':
      case 'B':
      case 'o':
        break;
      case 'c':
        if (spec.alt_form) {
          format_error_alternate_form_not_allowed();
        }
        if (spec.sign != '-') {
          format_error_sign_not_allowed();
        }
        if (spec.zero_pad) {
          format_error_zero_pad_not_allowed();
        }
        break;
      default:
        format_error_invalid_type_specifier();
        break;
    }
  } else if constexpr (std::same_as<U, bool>) {
    if (spec.has_precision) {
      format_error_precision_not_allowed();
    }
    switch (spec.type) {
      case '\0':
      case 's':
        if (spec.alt_form) {
          format_error_alternate_form_not_allowed();
        }
        if (spec.sign != '-') {
          format_error_sign_not_allowed();
        }
        if (spec.zero_pad) {
          format_error_zero_pad_not_allowed();
        }
        break;
      case 'd':
      case 'x':
      case 'X':
      case 'b':
      case 'B':
      case 'o':
        break;
      default:
        format_error_invalid_type_specifier();
        break;
    }
  } else if constexpr (std::same_as<U, char>) {
    if (spec.has_precision) {
      format_error_precision_not_allowed();
    }
    switch (spec.type) {
      case '\0':
      case 'c':
        if (spec.alt_form) {
          format_error_alternate_form_not_allowed();
        }
        if (spec.sign != '-') {
          format_error_sign_not_allowed();
        }
        if (spec.zero_pad) {
          format_error_zero_pad_not_allowed();
        }
        break;
      case 'd':
      case 'x':
      case 'X':
      case 'b':
      case 'B':
      case 'o':
        break;
      default:
        format_error_invalid_type_specifier();
        break;
    }
  } else if constexpr (StringLike<U>) {
    if (spec.alt_form) {
      format_error_alternate_form_not_allowed();
    }
    if (spec.sign != '-') {
      format_error_sign_not_allowed();
    }
    if (spec.zero_pad) {
      format_error_zero_pad_not_allowed();
    }
    if (spec.type != '\0' && spec.type != 's') {
      format_error_invalid_type_specifier();
    }
  } else if constexpr (PointerLike<U>) {
    if (spec.has_precision) {
      format_error_precision_not_allowed();
    }
    if (spec.alt_form) {
      format_error_alternate_form_not_allowed();
    }
    if (spec.sign != '-') {
      format_error_sign_not_allowed();
    }
    if (spec.type != '\0' && spec.type != 'p') {
      format_error_invalid_type_specifier();
    }
  } else if constexpr (std::floating_point<U> || kIsFixed<U>) {
    if (spec.alt_form) {
      format_error_alternate_form_not_allowed();
    }
    if (spec.type != '\0' && spec.type != 'f') {
      format_error_invalid_type_specifier();
    }
  } else {
    static_assert(Formattable<U>, "Argument type is not formattable; specialize consulate::io::Formatter<T>");
  }
}

template <typename... Args>
consteval void validate_arg_at(std::size_t index, const FormatSpec& spec) {
  std::size_t cur = 0u;
  ((cur++ == index ? (validate_arg_spec<Args>(spec), 0) : 0), ...);
}

template <typename... Args>
consteval void validate_format_string(std::string_view fmt) {
  constexpr std::size_t kArgCount = sizeof...(Args);
  bool used_auto = false;
  bool used_manual = false;
  std::size_t next_auto = 0u;

  std::size_t i = 0u;
  while (i < fmt.size()) {
    if (fmt[i] == '{') {
      if (i + 1u < fmt.size() && fmt[i + 1u] == '{') {
        i += 2u;
        continue;
      }
      ++i;

      // Find matching '}'
      const std::size_t field_start = i;
      while (i < fmt.size() && fmt[i] != '}') {
        if (fmt[i] == '{') {
          format_error_unclosed_brace();
        }
        ++i;
      }
      if (i >= fmt.size()) {
        format_error_unclosed_brace();
      }
      const std::string_view field = slice(fmt, field_start, i - field_start);
      ++i;  // skip '}'

      // Split optional arg-id and ':spec'
      const std::size_t colon = find_char(field, ':');
      const std::string_view id_part = (colon == std::string_view::npos) ? field : slice(field, 0u, colon);
      const std::string_view spec_part =
          (colon == std::string_view::npos) ? std::string_view{} : slice_from(field, colon + 1u);

      std::size_t arg_index = 0u;
      if (id_part.empty()) {
        if (used_manual) {
          format_error_mixed_indexing();
        }
        used_auto = true;
        if (next_auto >= kArgCount) {
          format_error_too_few_arguments();
        }
        arg_index = next_auto++;
      } else {
        if (used_auto) {
          format_error_mixed_indexing();
        }
        used_manual = true;
        std::size_t parsed = 0u;
        for (char c : id_part) {
          if (!is_digit(c)) {
            format_error_invalid_format_spec();
          }
          parsed = parsed * 10u + static_cast<std::size_t>(c - '0');
        }
        if (parsed >= kArgCount) {
          format_error_argument_index_out_of_range();
        }
        arg_index = parsed;
      }

      FormatSpec spec{};
      if (!parse_spec(spec_part, spec)) {
        format_error_invalid_format_spec();
      }
      validate_arg_at<Args...>(arg_index, spec);
    } else if (fmt[i] == '}') {
      if (i + 1u < fmt.size() && fmt[i + 1u] == '}') {
        i += 2u;
        continue;
      }
      format_error_stray_closing_brace();
    } else {
      ++i;
    }
  }

  if (used_auto && next_auto < kArgCount) {
    format_error_too_many_arguments();
  }
  if (!used_auto && !used_manual && kArgCount > 0u) {
    format_error_too_many_arguments();
  }
}

// --- Runtime formatting helpers ---

inline void write_padded(OutputStream out, std::string_view prefix, std::string_view body, const FormatSpec& spec,
                         char default_align) noexcept {
  const std::size_t content_len = prefix.size() + body.size();
  if (spec.width <= content_len) {
    out.write(prefix);
    out.write(body);
    return;
  }

  const std::size_t pad = static_cast<std::size_t>(spec.width) - content_len;

  // Zero-pad places '0' between sign/base prefix and digits when no explicit align is given.
  if (spec.zero_pad && spec.align == '\0') {
    out.write(prefix);
    out.write_repeated('0', pad);
    out.write(body);
    return;
  }

  const char align = spec.align != '\0' ? spec.align : default_align;
  if (align == '<') {
    out.write(prefix);
    out.write(body);
    out.write_repeated(spec.fill, pad);
  } else if (align == '^') {
    const std::size_t left = pad / 2u;
    const std::size_t right = pad - left;
    out.write_repeated(spec.fill, left);
    out.write(prefix);
    out.write(body);
    out.write_repeated(spec.fill, right);
  } else {
    out.write_repeated(spec.fill, pad);
    out.write(prefix);
    out.write(body);
  }
}

template <typename Uint>
void format_integer_impl(Uint mag, bool negative, const FormatSpec& spec, OutputStream out) noexcept {
  if (spec.type == 'c') {
    const char ch = static_cast<char>(mag & 0xffu);
    write_padded(out, {}, std::string_view(&ch, 1u), spec, '<');
    return;
  }

  Uint base = 10u;
  bool upper = false;
  switch (spec.type) {
    case 'x':
      base = 16u;
      break;
    case 'X':
      base = 16u;
      upper = true;
      break;
    case 'b':
      base = 2u;
      break;
    case 'B':
      base = 2u;
      upper = true;
      break;
    case 'o':
      base = 8u;
      break;
    default:
      base = 10u;
      break;
  }

  constexpr char kLower[] = "0123456789abcdef";
  constexpr char kUpper[] = "0123456789ABCDEF";
  const char* alphabet = upper ? kUpper : kLower;

  std::array<char, 64> digits{};
  std::size_t pos = digits.size();
  const bool is_zero = (mag == 0u);
  do {
    digits[--pos] = alphabet[mag % base];
    mag /= base;
  } while (mag != 0u);

  std::array<char, 4> prefix_buf{};
  std::size_t prefix_len = 0u;
  if (negative) {
    prefix_buf[prefix_len++] = '-';
  } else if (spec.sign == '+' || spec.sign == ' ') {
    prefix_buf[prefix_len++] = spec.sign;
  }

  if (spec.alt_form) {
    if (spec.type == 'x' || spec.type == 'X') {
      prefix_buf[prefix_len++] = '0';
      prefix_buf[prefix_len++] = spec.type;
    } else if (spec.type == 'b' || spec.type == 'B') {
      prefix_buf[prefix_len++] = '0';
      prefix_buf[prefix_len++] = spec.type;
    } else if (spec.type == 'o' && !is_zero) {
      prefix_buf[prefix_len++] = '0';
    }
  }

  write_padded(out, std::string_view(prefix_buf.data(), prefix_len),
               std::string_view(&digits[pos], digits.size() - pos), spec, '>');
}

inline void format_string_impl(std::string_view text, const FormatSpec& spec, OutputStream out) noexcept {
  if (spec.has_precision && spec.precision < text.size()) {
    text = slice(text, 0u, spec.precision);
  }
  write_padded(out, {}, text, spec, '<');
}

inline void format_bool_impl(bool value, const FormatSpec& spec, OutputStream out) noexcept {
  if (spec.type == '\0' || spec.type == 's') {
    write_padded(out, {}, value ? std::string_view("true") : std::string_view("false"), spec, '<');
  } else {
    format_integer_impl<std::uint32_t>(value ? 1u : 0u, false, spec, out);
  }
}

inline void format_char_impl(char value, const FormatSpec& spec, OutputStream out) noexcept {
  if (spec.type == '\0' || spec.type == 'c') {
    write_padded(out, {}, std::string_view(&value, 1u), spec, '<');
  } else {
    const auto code = static_cast<unsigned char>(value);
    format_integer_impl<std::uint32_t>(code, false, spec, out);
  }
}

inline void format_pointer_impl(std::uintptr_t addr, const FormatSpec& spec, OutputStream out) noexcept {
  FormatSpec hex_spec = spec;
  hex_spec.type = 'x';
  hex_spec.alt_form = true;
  if constexpr (sizeof(std::uintptr_t) <= 4u) {
    format_integer_impl<std::uint32_t>(static_cast<std::uint32_t>(addr), false, hex_spec, out);
  } else {
    format_integer_impl<std::uint64_t>(static_cast<std::uint64_t>(addr), false, hex_spec, out);
  }
}

inline constexpr std::uint32_t pow10_u32(std::uint8_t exp) noexcept {
  std::uint32_t res = 1u;
  for (std::uint8_t i = 0u; i < exp; ++i) {
    res *= 10u;
  }
  return res;
}

template <std::uint8_t Decimals>
void format_fixed_impl(std::int32_t scaled, const FormatSpec& spec, OutputStream out) noexcept {
  const bool neg = scaled < 0;
  const std::uint32_t mag = neg ? (static_cast<std::uint32_t>(-(scaled + 1)) + 1u) : static_cast<std::uint32_t>(scaled);
  constexpr std::uint32_t kScale = pow10_u32(Decimals);
  std::uint32_t whole = mag / kScale;
  std::uint32_t frac = mag % kScale;

  const std::uint8_t out_dec =
      spec.has_precision ? static_cast<std::uint8_t>(spec.precision <= 9u ? spec.precision : 9u) : Decimals;

  // Adjust fractional precision (with half-up rounding if reducing decimals).
  if (out_dec < Decimals) {
    const std::uint32_t div = pow10_u32(static_cast<std::uint8_t>(Decimals - out_dec));
    const std::uint32_t rem = frac % div;
    frac /= div;
    if (rem * 2u >= div) {
      ++frac;
      const std::uint32_t limit = pow10_u32(out_dec);
      if (frac >= limit) {
        frac = 0u;
        ++whole;
      }
    }
  } else if (out_dec > Decimals) {
    frac *= pow10_u32(static_cast<std::uint8_t>(out_dec - Decimals));
  }

  std::array<char, 24> buf{};
  std::size_t pos = buf.size();
  if (out_dec > 0u) {
    for (std::uint8_t d = 0u; d < out_dec; ++d) {
      buf[--pos] = static_cast<char>('0' + (frac % 10u));
      frac /= 10u;
    }
    buf[--pos] = '.';
  }
  do {
    buf[--pos] = static_cast<char>('0' + (whole % 10u));
    whole /= 10u;
  } while (whole != 0u);

  char sign_char = '\0';
  if (neg) {
    sign_char = '-';
  } else if (spec.sign == '+' || spec.sign == ' ') {
    sign_char = spec.sign;
  }
  const std::string_view prefix = (sign_char != '\0') ? std::string_view(&sign_char, 1u) : std::string_view{};
  write_padded(out, prefix, std::string_view(&buf[pos], buf.size() - pos), spec, '>');
}

// IEEE-754 fixed-point double formatter (instantiated only if float/double is passed).
inline void format_double_impl(double value, const FormatSpec& spec, OutputStream out) noexcept {
  const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
  const bool neg = (bits >> 63u) != 0u;
  const std::uint32_t exp = static_cast<std::uint32_t>((bits >> 52u) & 0x7ffu);
  const std::uint64_t mant = bits & 0x000f'ffff'ffff'ffffULL;

  char sign_char = '\0';
  if (neg) {
    sign_char = '-';
  } else if (spec.sign == '+' || spec.sign == ' ') {
    sign_char = spec.sign;
  }
  const std::string_view prefix = (sign_char != '\0') ? std::string_view(&sign_char, 1u) : std::string_view{};

  if (exp == 0x7ffu) {
    const std::string_view special = (mant != 0u) ? std::string_view("nan") : std::string_view("inf");
    FormatSpec no_zero = spec;
    no_zero.zero_pad = false;
    write_padded(out, (mant != 0u && !neg && spec.sign == '-') ? std::string_view{} : prefix, special, no_zero, '>');
    return;
  }

  const double abs_val = neg ? -value : value;
  const std::uint8_t prec =
      spec.has_precision ? static_cast<std::uint8_t>(spec.precision <= 9u ? spec.precision : 9u) : 6u;
  const std::uint32_t scale = pow10_u32(prec);

  // Clamp very large magnitudes safely to uint64_t range.
  constexpr double kMaxWhole = 1e18;
  if (abs_val >= kMaxWhole) {
    write_padded(out, prefix, "ovf", spec, '>');
    return;
  }

  std::uint64_t whole = static_cast<std::uint64_t>(abs_val);
  const double frac_d = (abs_val - static_cast<double>(whole)) * static_cast<double>(scale) + 0.5;
  std::uint32_t frac = static_cast<std::uint32_t>(frac_d);
  if (frac >= scale) {
    frac = 0u;
    ++whole;
  }

  std::array<char, 36> buf{};
  std::size_t pos = buf.size();
  if (prec > 0u) {
    for (std::uint8_t d = 0u; d < prec; ++d) {
      buf[--pos] = static_cast<char>('0' + (frac % 10u));
      frac /= 10u;
    }
    buf[--pos] = '.';
  }
  do {
    buf[--pos] = static_cast<char>('0' + (whole % 10u));
    whole /= 10u;
  } while (whole != 0u);

  write_padded(out, prefix, std::string_view(&buf[pos], buf.size() - pos), spec, '>');
}

// Type-erased stack descriptor for a single argument.
struct FormatArg {
  using Thunk = void (*)(const void*, const FormatSpec&, OutputStream) noexcept;

  const void* ptr = nullptr;
  Thunk fn = nullptr;

  void format(const FormatSpec& spec, OutputStream out) const noexcept { fn(ptr, spec, out); }
};

template <typename T>
void format_arg_thunk(const void* ptr, const FormatSpec& spec, OutputStream out) noexcept {
  using U = std::remove_cvref_t<T>;
  const auto& value = *static_cast<const T*>(ptr);

  if constexpr (CustomFormattable<U>) {
    Formatter<U>::format(value, spec, out);
  } else if constexpr (IntLike<U>) {
    if constexpr (std::is_signed_v<U>) {
      if constexpr (sizeof(U) <= 4u) {
        const auto v = static_cast<std::int32_t>(value);
        const bool neg = v < 0;
        const std::uint32_t mag = neg ? (static_cast<std::uint32_t>(-(v + 1)) + 1u) : static_cast<std::uint32_t>(v);
        format_integer_impl<std::uint32_t>(mag, neg, spec, out);
      } else {
        const auto v = static_cast<std::int64_t>(value);
        const bool neg = v < 0;
        const std::uint64_t mag = neg ? (static_cast<std::uint64_t>(-(v + 1)) + 1u) : static_cast<std::uint64_t>(v);
        format_integer_impl<std::uint64_t>(mag, neg, spec, out);
      }
    } else {
      if constexpr (sizeof(U) <= 4u) {
        format_integer_impl<std::uint32_t>(static_cast<std::uint32_t>(value), false, spec, out);
      } else {
        format_integer_impl<std::uint64_t>(static_cast<std::uint64_t>(value), false, spec, out);
      }
    }
  } else if constexpr (std::same_as<U, bool>) {
    format_bool_impl(value, spec, out);
  } else if constexpr (std::same_as<U, char>) {
    format_char_impl(value, spec, out);
  } else if constexpr (std::same_as<U, std::string_view>) {
    format_string_impl(value, spec, out);
  } else if constexpr (IsCharArray<U>::value) {
    format_string_impl(std::string_view(value), spec, out);
  } else if constexpr (std::same_as<U, const char*> || std::same_as<U, char*>) {
    format_string_impl(value != nullptr ? std::string_view(value) : std::string_view("(null)"), spec, out);
  } else if constexpr (std::same_as<U, std::nullptr_t>) {
    format_pointer_impl(0u, spec, out);
  } else if constexpr (PointerLike<U>) {
    format_pointer_impl(reinterpret_cast<std::uintptr_t>(value), spec, out);
  } else if constexpr (kIsFixed<U>) {
    constexpr std::uint8_t kDec = []<std::uint8_t D>(Fixed<D>) { return D; }(U{});
    format_fixed_impl<kDec>(value.scaled, spec, out);
  } else if constexpr (std::floating_point<U>) {
    format_double_impl(static_cast<double>(value), spec, out);
  }
}

template <typename T>
FormatArg make_format_arg(const T& value) noexcept {
  return FormatArg{static_cast<const void*>(&value), &format_arg_thunk<T>};
}

// Single shared runtime format parser & emitter (zero per-call-site template bloat).
inline void vprint(OutputStream out, std::string_view fmt, std::span<const FormatArg> args) noexcept {
  std::size_t next_auto = 0u;
  std::size_t literal_start = 0u;
  std::size_t i = 0u;

  while (i < fmt.size()) {
    if (fmt[i] == '{') {
      if (i > literal_start) {
        out.write(slice(fmt, literal_start, i - literal_start));
      }
      if (i + 1u < fmt.size() && fmt[i + 1u] == '{') {
        out.write_char('{');
        i += 2u;
        literal_start = i;
        continue;
      }

      ++i;
      const std::size_t field_start = i;
      while (i < fmt.size() && fmt[i] != '}') {
        ++i;
      }
      const std::string_view field = slice(fmt, field_start, i - field_start);
      if (i < fmt.size()) {
        ++i;  // skip '}'
      }
      literal_start = i;

      const std::size_t colon = find_char(field, ':');
      const std::string_view id_part = (colon == std::string_view::npos) ? field : slice(field, 0u, colon);
      const std::string_view spec_part =
          (colon == std::string_view::npos) ? std::string_view{} : slice_from(field, colon + 1u);

      std::size_t arg_index = 0u;
      if (id_part.empty()) {
        arg_index = next_auto++;
      } else {
        for (char c : id_part) {
          arg_index = arg_index * 10u + static_cast<std::size_t>(c - '0');
        }
      }

      FormatSpec spec{};
      (void)parse_spec(spec_part, spec);
      if (arg_index < args.size()) {
        args[arg_index].format(spec, out);
      }
    } else if (fmt[i] == '}' && i + 1u < fmt.size() && fmt[i + 1u] == '}') {
      if (i > literal_start) {
        out.write(slice(fmt, literal_start, i - literal_start));
      }
      out.write_char('}');
      i += 2u;
      literal_start = i;
    } else {
      ++i;
    }
  }

  if (literal_start < fmt.size()) {
    out.write(slice_from(fmt, literal_start));
  }
}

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
