#ifndef CONSULATE_IO_FORMAT_VALUE_HPP
#define CONSULATE_IO_FORMAT_VALUE_HPP

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "consulate/io/FormatSpec.hpp"

// Runtime formatting: turns type-erased arguments into text on an OutputStream.

namespace consulate::io::detail {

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
void format_text_arg(const T& value, const FormatSpec& spec, OutputStream out) noexcept {
  using U = std::remove_cvref_t<T>;
  if constexpr (std::same_as<U, const char*> || std::same_as<U, char*>) {
    format_string_impl(text_or_null(value), spec, out);
  } else {
    format_string_impl(std::string_view(value), spec, out);
  }
}

template <typename T>
void format_pointer_arg([[maybe_unused]] const T& value, const FormatSpec& spec, OutputStream out) noexcept {
  if constexpr (std::same_as<std::remove_cvref_t<T>, std::nullptr_t>) {
    format_pointer_impl(0u, spec, out);
  } else {
    format_pointer_impl(reinterpret_cast<std::uintptr_t>(value), spec, out);
  }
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
  } else if constexpr (StringLike<U>) {
    format_text_arg<T>(value, spec, out);
  } else if constexpr (PointerLike<U>) {
    format_pointer_arg<T>(value, spec, out);
  } else if constexpr (kIsFixed<U>) {
    constexpr std::uint8_t kDec = []<std::uint8_t D>(Fixed<D>) {
      return D;
    }(U{});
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

}  // namespace consulate::io::detail

#endif
