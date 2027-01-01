#ifndef CONSULATE_IO_FORMAT_SPEC_HPP
#define CONSULATE_IO_FORMAT_SPEC_HPP

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

// What the compile-time check and the runtime formatter share: the format spec and its parser, the output stream and
// the kinds of argument. Include consulate/io/Format.hpp to print.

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

namespace detail {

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

}  // namespace detail

}  // namespace consulate::io

#endif
