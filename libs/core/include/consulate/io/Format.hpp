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
// Useful where there is no hardware FPU and soft-float adds Flash overhead.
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

// The character at `i`, or '\0' past the end.
constexpr char char_at(std::string_view sv, std::size_t i) noexcept { return i < sv.size() ? sv[i] : '\0'; }

// Moves `i` past `ch` if it is the next character.
constexpr bool take_char(std::string_view sv, std::size_t& i, char ch) noexcept {
  if (i >= sv.size() || sv[i] != ch) {
    return false;
  }
  ++i;
  return true;
}

// Reads the digits at `i` as a number of up to 1024.
constexpr bool parse_number(std::string_view raw, std::size_t& i, std::uint16_t& number) noexcept {
  std::uint32_t value = 0u;
  for (; i < raw.size() && is_digit(raw[i]); ++i) {
    value = value * 10u + static_cast<std::uint32_t>(raw[i] - '0');
    if (value > 1024u) {
      return false;
    }
  }
  number = static_cast<std::uint16_t>(value);
  return true;
}

// Optional [fill] align
constexpr bool parse_align(std::string_view raw, std::size_t& i, FormatSpec& spec) noexcept {
  if (is_align(char_at(raw, i + 1u))) {
    if (raw[i] == '{' || raw[i] == '}') {
      return false;
    }
    spec.fill = raw[i];
    spec.align = raw[i + 1u];
    i += 2u;
  } else if (is_align(char_at(raw, i))) {
    spec.align = raw[i];
    ++i;
  }
  return true;
}

// Optional width
constexpr bool parse_width(std::string_view raw, std::size_t& i, FormatSpec& spec) noexcept {
  if (!is_digit(char_at(raw, i))) {
    return true;
  }
  return raw[i] != '0' && parse_number(raw, i, spec.width);
}

// Optional '.' precision
constexpr bool parse_precision(std::string_view raw, std::size_t& i, FormatSpec& spec) noexcept {
  if (!take_char(raw, i, '.')) {
    return true;
  }
  if (!is_digit(char_at(raw, i))) {
    return false;
  }
  spec.has_precision = true;
  return parse_number(raw, i, spec.precision);
}

constexpr bool parse_spec(std::string_view raw, FormatSpec& spec) noexcept {
  std::size_t i = 0u;
  if (!parse_align(raw, i, spec)) {
    return false;
  }

  // Optional sign
  if (const char sign = char_at(raw, i); sign == '+' || sign == '-' || sign == ' ') {
    spec.sign = sign;
    ++i;
  }

  // Optional '#'
  if (take_char(raw, i, '#')) {
    spec.alt_form = true;
  }

  // Optional '0' (zero-pad)
  if (take_char(raw, i, '0')) {
    spec.zero_pad = true;
  }

  if (!parse_width(raw, i, spec) || !parse_precision(raw, i, spec)) {
    return false;
  }

  // Optional single presentation type character
  if (i < raw.size()) {
    spec.type = raw[i];
    ++i;
  }

  return i == raw.size();
}

// The two halves of a replacement field, "[arg-id][:spec]".
struct FieldParts {
  std::string_view id;
  std::string_view spec;
};

constexpr FieldParts split_field(std::string_view field) noexcept {
  const std::size_t colon = find_char(field, ':');
  if (colon == std::string_view::npos) {
    return {field, {}};
  }
  return {slice(field, 0u, colon), slice_from(field, colon + 1u)};
}

// True for the "{{" and "}}" that stand for one brace.
constexpr bool is_escaped_brace(std::string_view fmt, std::size_t i) noexcept {
  return (fmt[i] == '{' || fmt[i] == '}') && i + 1u < fmt.size() && fmt[i + 1u] == fmt[i];
}

consteval void reject_precision(const FormatSpec& spec) {
  if (spec.has_precision) {
    format_error_precision_not_allowed();
  }
}

consteval void reject_alternate_form(const FormatSpec& spec) {
  if (spec.alt_form) {
    format_error_alternate_form_not_allowed();
  }
}

consteval void reject_sign(const FormatSpec& spec) {
  if (spec.sign != '-') {
    format_error_sign_not_allowed();
  }
}

consteval void reject_zero_pad(const FormatSpec& spec) {
  if (spec.zero_pad) {
    format_error_zero_pad_not_allowed();
  }
}

// Text takes none of the options of a number.
consteval void reject_number_options(const FormatSpec& spec) {
  reject_alternate_form(spec);
  reject_sign(spec);
  reject_zero_pad(spec);
}

consteval void require_type(const FormatSpec& spec, char type) {
  if (spec.type != '\0' && spec.type != type) {
    format_error_invalid_type_specifier();
  }
}

// Integers, bool and char: all print as a number in any base, and as text with `text_type`.
consteval void validate_integer_spec(const FormatSpec& spec, char text_type, bool text_by_default) {
  reject_precision(spec);
  if (spec.type == text_type || (text_by_default && spec.type == '\0')) {
    reject_number_options(spec);
  } else if (spec.type != '\0' && find_char("dxXbBo", spec.type) == std::string_view::npos) {
    format_error_invalid_type_specifier();
  }
}

template <typename T>
consteval void validate_arg_spec(const FormatSpec& spec) {
  using U = std::remove_cvref_t<T>;

  if constexpr (CustomFormattable<U>) {
    if (!Formatter<U>::validate(spec)) {
      format_error_custom_formatter_rejected_spec();
    }
  } else if constexpr (IntLike<U>) {
    validate_integer_spec(spec, 'c', false);
  } else if constexpr (std::same_as<U, bool>) {
    validate_integer_spec(spec, 's', true);
  } else if constexpr (std::same_as<U, char>) {
    validate_integer_spec(spec, 'c', true);
  } else if constexpr (StringLike<U>) {
    reject_number_options(spec);
    require_type(spec, 's');
  } else if constexpr (PointerLike<U>) {
    reject_precision(spec);
    reject_alternate_form(spec);
    reject_sign(spec);
    require_type(spec, 'p');
  } else if constexpr (std::floating_point<U> || kIsFixed<U>) {
    reject_alternate_form(spec);
    require_type(spec, 'f');
  } else {
    static_assert(Formattable<U>, "Argument type is not formattable; specialize consulate::io::Formatter<T>");
  }
}

template <typename... Args>
consteval void validate_arg_at(std::size_t index, const FormatSpec& spec) {
  std::size_t cur = 0u;
  ((cur++ == index ? (validate_arg_spec<Args>(spec), 0) : 0), ...);
}

// Which argument each field takes, and whether the string numbers them itself.
struct ArgIds {
  std::size_t count;
  std::size_t next_auto = 0u;
  bool used_auto = false;
  bool used_manual = false;

  consteval std::size_t take_next() {
    if (used_manual) {
      format_error_mixed_indexing();
    }
    used_auto = true;
    if (next_auto >= count) {
      format_error_too_few_arguments();
    }
    return next_auto++;
  }

  consteval std::size_t take(std::string_view id) {
    if (id.empty()) {
      return take_next();
    }
    if (used_auto) {
      format_error_mixed_indexing();
    }
    used_manual = true;
    std::size_t index = 0u;
    for (const char c : id) {
      if (!is_digit(c)) {
        format_error_invalid_format_spec();
      }
      index = index * 10u + static_cast<std::size_t>(c - '0');
    }
    if (index >= count) {
      format_error_argument_index_out_of_range();
    }
    return index;
  }

  consteval void check_all_used() const {
    const std::size_t used = used_manual ? count : next_auto;
    if (used < count) {
      format_error_too_many_arguments();
    }
  }
};

// The index of the '}' that ends the field starting at `i`.
consteval std::size_t require_field_end(std::string_view fmt, std::size_t i) {
  while (i < fmt.size() && fmt[i] != '}') {
    if (fmt[i] == '{') {
      format_error_unclosed_brace();
    }
    ++i;
  }
  if (i >= fmt.size()) {
    format_error_unclosed_brace();
  }
  return i;
}

template <typename... Args>
consteval void validate_field(std::string_view field, ArgIds& ids) {
  const FieldParts parts = split_field(field);
  const std::size_t arg_index = ids.take(parts.id);
  FormatSpec spec{};
  if (!parse_spec(parts.spec, spec)) {
    format_error_invalid_format_spec();
  }
  validate_arg_at<Args...>(arg_index, spec);
}

template <typename... Args>
consteval void validate_format_string(std::string_view fmt) {
  ArgIds ids{.count = sizeof...(Args)};
  std::size_t i = 0u;
  while (i < fmt.size()) {
    if (is_escaped_brace(fmt, i)) {
      i += 2u;
    } else if (fmt[i] == '{') {
      const std::size_t end = require_field_end(fmt, i + 1u);
      validate_field<Args...>(slice(fmt, i + 1u, end - i - 1u), ids);
      i = end + 1u;
    } else if (fmt[i] == '}') {
      format_error_stray_closing_brace();
    } else {
      ++i;
    }
  }
  ids.check_all_used();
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

[[nodiscard]] constexpr unsigned base_of(char type) noexcept {
  switch (type) {
    case 'x':
    case 'X':
      return 16u;
    case 'b':
    case 'B':
      return 2u;
    case 'o':
      return 8u;
    default:
      return 10u;
  }
}

// The sign and, in the alternative form, what says the base. Returns how long that is.
[[nodiscard]] constexpr std::size_t write_integer_prefix(std::array<char, 4>& out, bool negative, bool is_zero,
                                                         const FormatSpec& spec) noexcept {
  std::size_t length = 0u;
  if (negative) {
    out[length++] = '-';
  } else if (spec.sign == '+' || spec.sign == ' ') {
    out[length++] = spec.sign;
  }
  if (!spec.alt_form) {
    return length;
  }
  const auto base = base_of(spec.type);
  if (base == 16u || base == 2u) {
    out[length++] = '0';
    out[length++] = spec.type;
  } else if (base == 8u && !is_zero) {
    out[length++] = '0';
  }
  return length;
}

template <typename Uint>
void format_integer_impl(Uint mag, bool negative, const FormatSpec& spec, OutputStream out) noexcept {
  if (spec.type == 'c') {
    const char ch = static_cast<char>(mag & 0xffu);
    write_padded(out, {}, std::string_view(&ch, 1u), spec, '<');
    return;
  }

  std::array<char, 4> prefix{};
  const std::size_t prefix_len = write_integer_prefix(prefix, negative, mag == 0u, spec);

  constexpr char kLower[] = "0123456789abcdef";
  constexpr char kUpper[] = "0123456789ABCDEF";
  const char* alphabet = spec.type == 'X' ? kUpper : kLower;
  const Uint base = base_of(spec.type);
  std::array<char, 64> digits{};
  std::size_t pos = digits.size();
  do {
    digits[--pos] = alphabet[mag % base];
    mag /= base;
  } while (mag != 0u);

  write_padded(out, std::string_view(prefix.data(), prefix_len), std::string_view(&digits[pos], digits.size() - pos),
               spec, '>');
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

// '\0' if none is to be printed.
constexpr char sign_char_for(bool negative, const FormatSpec& spec) noexcept {
  if (negative) {
    return '-';
  }
  return (spec.sign == '+' || spec.sign == ' ') ? spec.sign : '\0';
}

// The number of decimals to print: at most 9, as the fraction is kept in 32 bits.
constexpr std::uint8_t decimals_for(const FormatSpec& spec, std::uint8_t by_default) noexcept {
  if (!spec.has_precision) {
    return by_default;
  }
  return static_cast<std::uint8_t>(spec.precision <= 9u ? spec.precision : 9u);
}

// Writes "whole.frac" to the end of `buf` and returns it.
template <typename Uint>
std::string_view write_decimal(std::span<char> buf, Uint whole, std::uint32_t frac, std::uint8_t decimals) noexcept {
  std::size_t pos = buf.size();
  if (decimals > 0u) {
    for (std::uint8_t d = 0u; d < decimals; ++d) {
      buf[--pos] = static_cast<char>('0' + (frac % 10u));
      frac /= 10u;
    }
    buf[--pos] = '.';
  }
  do {
    buf[--pos] = static_cast<char>('0' + (whole % 10u));
    whole /= 10u;
  } while (whole != 0u);
  return std::string_view(&buf[pos], buf.size() - pos);
}

// Changes the decimals of a fraction, with half-up rounding (which may carry into `whole`) if there are fewer.
inline void rescale_fraction(std::uint32_t& whole, std::uint32_t& frac, std::uint8_t from, std::uint8_t to) noexcept {
  if (to >= from) {
    frac *= pow10_u32(static_cast<std::uint8_t>(to - from));
    return;
  }
  const std::uint32_t div = pow10_u32(static_cast<std::uint8_t>(from - to));
  const std::uint32_t rem = frac % div;
  frac /= div;
  if (rem * 2u < div) {
    return;
  }
  ++frac;
  if (frac >= pow10_u32(to)) {
    frac = 0u;
    ++whole;
  }
}

template <std::uint8_t Decimals>
void format_fixed_impl(std::int32_t scaled, const FormatSpec& spec, OutputStream out) noexcept {
  const bool neg = scaled < 0;
  const std::uint32_t mag = neg ? (static_cast<std::uint32_t>(-(scaled + 1)) + 1u) : static_cast<std::uint32_t>(scaled);
  constexpr std::uint32_t kScale = pow10_u32(Decimals);
  std::uint32_t whole = mag / kScale;
  std::uint32_t frac = mag % kScale;

  const std::uint8_t out_dec = decimals_for(spec, Decimals);
  rescale_fraction(whole, frac, Decimals, out_dec);

  std::array<char, 24> buf{};
  const std::string_view body = write_decimal(std::span<char>(buf), whole, frac, out_dec);
  const char sign_char = sign_char_for(neg, spec);
  const std::string_view prefix = (sign_char != '\0') ? std::string_view(&sign_char, 1u) : std::string_view{};
  write_padded(out, prefix, body, spec, '>');
}

// IEEE-754 fixed-point double formatter (instantiated only if float/double is passed).
inline void format_double_impl(double value, const FormatSpec& spec, OutputStream out) noexcept {
  const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
  const bool neg = (bits >> 63u) != 0u;
  const std::uint32_t exp = static_cast<std::uint32_t>((bits >> 52u) & 0x7ffu);
  const std::uint64_t mant = bits & 0x000f'ffff'ffff'ffffULL;

  const char sign_char = sign_char_for(neg, spec);
  const std::string_view prefix = (sign_char != '\0') ? std::string_view(&sign_char, 1u) : std::string_view{};

  if (exp == 0x7ffu) {
    const std::string_view special = (mant != 0u) ? std::string_view("nan") : std::string_view("inf");
    FormatSpec no_zero = spec;
    no_zero.zero_pad = false;
    write_padded(out, (mant != 0u && !neg && spec.sign == '-') ? std::string_view{} : prefix, special, no_zero, '>');
    return;
  }

  const double abs_val = neg ? -value : value;
  const std::uint8_t prec = decimals_for(spec, 6u);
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
  write_padded(out, prefix, write_decimal(std::span<char>(buf), whole, frac, prec), spec, '>');
}

// Type-erased stack descriptor for a single argument.
struct FormatArg {
  using Thunk = void (*)(const void*, const FormatSpec&, OutputStream) noexcept;

  const void* ptr = nullptr;
  Thunk fn = nullptr;

  void format(const FormatSpec& spec, OutputStream out) const noexcept { fn(ptr, spec, out); }
};

template <IntLike U>
void format_integer_arg(U value, const FormatSpec& spec, OutputStream out) noexcept {
  using Uint = std::conditional_t<sizeof(U) <= 4u, std::uint32_t, std::uint64_t>;
  if constexpr (std::is_signed_v<U>) {
    const auto v = static_cast<std::make_signed_t<Uint>>(value);
    const bool neg = v < 0;
    const Uint mag = neg ? (static_cast<Uint>(-(v + 1)) + 1u) : static_cast<Uint>(v);
    format_integer_impl<Uint>(mag, neg, spec, out);
  } else {
    format_integer_impl<Uint>(static_cast<Uint>(value), false, spec, out);
  }
}

constexpr std::string_view text_or_null(const char* text) noexcept {
  return text != nullptr ? std::string_view(text) : std::string_view("(null)");
}

template <typename T>
void format_arg_thunk(const void* ptr, const FormatSpec& spec, OutputStream out) noexcept {
  using U = std::remove_cvref_t<T>;
  const auto& value = *static_cast<const T*>(ptr);

  if constexpr (CustomFormattable<U>) {
    Formatter<U>::format(value, spec, out);
  } else if constexpr (IntLike<U>) {
    format_integer_arg<U>(value, spec, out);
  } else if constexpr (std::same_as<U, bool>) {
    format_bool_impl(value, spec, out);
  } else if constexpr (std::same_as<U, char>) {
    format_char_impl(value, spec, out);
  } else if constexpr (std::same_as<U, std::string_view>) {
    format_string_impl(value, spec, out);
  } else if constexpr (IsCharArray<U>::value) {
    format_string_impl(std::string_view(value), spec, out);
  } else if constexpr (std::same_as<U, const char*> || std::same_as<U, char*>) {
    format_string_impl(text_or_null(value), spec, out);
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

// Prints the argument that a replacement field (the text between the braces) stands for.
inline void print_field(OutputStream out, std::string_view field, std::span<const FormatArg> args,
                        std::size_t& next_auto) noexcept {
  const FieldParts parts = split_field(field);
  std::size_t arg_index = 0u;
  if (parts.id.empty()) {
    arg_index = next_auto++;
  } else {
    for (const char c : parts.id) {
      arg_index = arg_index * 10u + static_cast<std::size_t>(c - '0');
    }
  }

  FormatSpec spec{};
  (void)parse_spec(parts.spec, spec);
  if (arg_index < args.size()) {
    args[arg_index].format(spec, out);
  }
}

// Single shared runtime format parser & emitter (zero per-call-site template bloat).
inline void vprint(OutputStream out, std::string_view fmt, std::span<const FormatArg> args) noexcept {
  std::size_t next_auto = 0u;
  std::size_t literal_start = 0u;
  std::size_t i = 0u;

  while (i < fmt.size()) {
    const bool escaped = is_escaped_brace(fmt, i);
    if (!escaped && fmt[i] != '{') {
      ++i;
      continue;
    }

    if (i > literal_start) {
      out.write(slice(fmt, literal_start, i - literal_start));
    }
    if (escaped) {
      out.write_char(fmt[i]);
      i += 2u;
    } else {
      const std::string_view rest = slice_from(fmt, i + 1u);
      const std::size_t close = find_char(rest, '}');
      const std::string_view field = close == std::string_view::npos ? rest : slice(rest, 0u, close);
      print_field(out, field, args, next_auto);
      i += field.size() + 2u;  // both braces
    }
    literal_start = i;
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
