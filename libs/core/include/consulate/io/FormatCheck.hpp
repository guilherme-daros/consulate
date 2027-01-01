#ifndef CONSULATE_IO_FORMAT_CHECK_HPP
#define CONSULATE_IO_FORMAT_CHECK_HPP

#include <concepts>
#include <cstddef>
#include <string_view>
#include <type_traits>

#include "consulate/io/FormatSpec.hpp"

// Compile-time check of a format string against the types of its arguments.

namespace consulate::io::detail {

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

}  // namespace consulate::io::detail

#endif
