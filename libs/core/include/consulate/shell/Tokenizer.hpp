#ifndef CONSULATE_SHELL_TOKENIZER_HPP
#define CONSULATE_SHELL_TOKENIZER_HPP

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

// Zero-heap command-line tokenizer for the consulate shell.
//
//   auto tokens = std::array<std::string_view, 8>{};
//   auto scratch = std::array<char, 128>{};
//   const auto result = shell::tokenize("set msg \"hello $USER\"", scratch, tokens, resolver);
//   // result.count == 3; tokens[2] == "hello <value of USER>"
//
// Syntax (POSIX-shell flavoured, deliberately small):
//   - Tokens are separated by spaces and tabs.
//   - 'single quotes' keep every character literally (no escapes, no expansion).
//   - "double quotes" keep spaces; inside them `\"`, `\\` and `\$` are escapes and `$var` / `${var}` expand.
//   - Outside quotes, `\x` yields `x` (so `\ ` is a literal space) and `$var` / `${var}` expand.
//   - `$name` takes the longest run of [A-Za-z0-9_]; a `$` not followed by a name character or `{` is literal.
//   - An unset or empty variable expands to nothing, and a word that is only such an expansion disappears (as in POSIX
//     shells: `echo $NOPE x` has one argument). Quote it to keep an empty argument: `""`, `''` and `"$NOPE"` all
//     produce an empty token.
//   - A `#` that starts a token begins a comment that runs to the end of the line.
//
// The tokens are copied (and expanded) into the caller's scratch buffer, so the input line can be reused at once.
// Nothing here allocates or throws; failures are reported through `TokenizeError`.

namespace consulate::shell {

enum class TokenizeError {
  None,
  TooManyTokens,      // more tokens than the output span can hold
  ScratchFull,        // the expanded text does not fit in the scratch buffer
  UnterminatedQuote,  // a ' or " was never closed
  TrailingEscape,     // the line ends with a lone backslash
  BadVariable,        // `${` without a closing `}` or with an invalid name
};

[[nodiscard]] constexpr std::string_view to_string(TokenizeError error) noexcept {
  switch (error) {
    case TokenizeError::None:
      return "ok";
    case TokenizeError::TooManyTokens:
      return "too many arguments";
    case TokenizeError::ScratchFull:
      return "line too long after expansion";
    case TokenizeError::UnterminatedQuote:
      return "unterminated quote";
    case TokenizeError::TrailingEscape:
      return "trailing backslash";
    case TokenizeError::BadVariable:
      return "bad variable reference";
  }
  return "unknown error";
}

struct TokenizeResult {
  std::size_t count = 0u;  // tokens written to the output span
  TokenizeError error = TokenizeError::None;
  bool open = false;  // if ok(): the line ends inside a word or comment, not between words

  [[nodiscard]] constexpr bool ok() const noexcept { return error == TokenizeError::None; }
};

// Type-erased variable lookup: returns the value of `name`, or nullopt if it is not set.
struct VarResolver {
  using LookupFn = std::optional<std::string_view> (*)(const void* ctx, std::string_view name) noexcept;

  LookupFn fn = nullptr;
  const void* ctx = nullptr;

  [[nodiscard]] std::optional<std::string_view> lookup(std::string_view name) const noexcept {
    return fn == nullptr ? std::nullopt : fn(ctx, name);
  }
};

namespace detail {

// `std::string_view::find` and `substr` need `memchr` and an exception for out-of-range arguments, neither of which
// exists in a freestanding firmware image. These do the same job with a plain loop; `slice` trusts its arguments.
inline constexpr auto kNotFound = ~std::size_t{0u};

[[nodiscard]] constexpr std::size_t find_char(std::string_view text, char ch, std::size_t from) noexcept {
  for (auto i = from; i < text.size(); ++i) {
    if (text[i] == ch) {
      return i;
    }
  }
  return kNotFound;
}

[[nodiscard]] constexpr std::string_view slice(std::string_view text, std::size_t from, std::size_t length) noexcept {
  return std::string_view{text.data() + from, length};
}

// `text.starts_with(prefix)` goes through `substr`, which can reference a throwing libstdc++ helper at -O0.
[[nodiscard]] constexpr bool starts_with(std::string_view text, std::string_view prefix) noexcept {
  return text.size() >= prefix.size() && slice(text, 0u, prefix.size()) == prefix;
}

[[nodiscard]] constexpr bool is_blank(char ch) noexcept { return ch == ' ' || ch == '\t'; }

[[nodiscard]] constexpr bool is_name_char(char ch) noexcept {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
}

// Appends text to the scratch buffer; returns false (and writes nothing) if it does not fit.
class ScratchWriter {
 public:
  explicit constexpr ScratchWriter(std::span<char> buffer) noexcept : buffer_(buffer) {}

  [[nodiscard]] constexpr bool put(char ch) noexcept {
    if (size_ >= buffer_.size()) {
      return false;
    }
    buffer_[size_++] = ch;
    return true;
  }

  [[nodiscard]] constexpr bool put(std::string_view text) noexcept {
    if (text.size() > buffer_.size() - size_) {
      return false;
    }
    for (const char ch : text) {
      buffer_[size_++] = ch;
    }
    return true;
  }

  [[nodiscard]] constexpr std::size_t size() const noexcept { return size_; }
  [[nodiscard]] constexpr const char* data() const noexcept { return buffer_.data(); }

 private:
  std::span<char> buffer_;
  std::size_t size_ = 0u;
};

// Parses a variable reference starting just after the '$' at line[pos]. On success appends its value to `out`,
// advances `pos` past the reference and returns None. A '$' that does not start a reference is appended literally.
[[nodiscard]] inline TokenizeError expand_variable(std::string_view line, std::size_t& pos, ScratchWriter& out,
                                                   const VarResolver& resolver) noexcept {
  auto name = std::string_view{};
  if (pos < line.size() && line[pos] == '{') {
    const auto close = find_char(line, '}', pos + 1u);
    if (close == kNotFound) {
      return TokenizeError::BadVariable;
    }
    name = slice(line, pos + 1u, close - pos - 1u);
    if (name.empty()) {
      return TokenizeError::BadVariable;
    }
    for (const char ch : name) {
      if (!is_name_char(ch)) {
        return TokenizeError::BadVariable;
      }
    }
    pos = close + 1u;
  } else {
    auto end = pos;
    while (end < line.size() && is_name_char(line[end])) {
      ++end;
    }
    if (end == pos) {
      return out.put('$') ? TokenizeError::None : TokenizeError::ScratchFull;
    }
    name = slice(line, pos, end - pos);
    pos = end;
  }

  const auto value = resolver.lookup(name);
  if (value.has_value() && !out.put(*value)) {
    return TokenizeError::ScratchFull;
  }
  return TokenizeError::None;
}

}  // namespace detail

// Splits `line` into tokens. Token text is stored in `scratch`; `tokens[i]` views into it. On error the tokens that
// were completed before the failure are still in `tokens[0, count)`, but callers should treat the line as rejected.
[[nodiscard]] inline TokenizeResult tokenize(std::string_view line, std::span<char> scratch,
                                             std::span<std::string_view> tokens,
                                             const VarResolver& resolver = {}) noexcept {
  auto out = detail::ScratchWriter{scratch};
  auto result = TokenizeResult{};

  auto in_token = false;
  auto token_quoted = false;  // the token contains a quote or an escape, so an empty result is a real argument
  auto token_start = std::size_t{0u};

  // Closes the token being built (if any) and stores its view. Returns false when `tokens` is full.
  const auto finish_token = [&]() noexcept {
    if (!in_token) {
      return true;
    }
    if (out.size() == token_start && !token_quoted) {
      in_token = false;  // nothing but an expansion that came out empty: the word vanishes
      return true;
    }
    if (result.count >= tokens.size()) {
      return false;
    }
    tokens[result.count++] = std::string_view{out.data() + token_start, out.size() - token_start};
    in_token = false;
    return true;
  };

  const auto begin_token = [&]() noexcept {
    if (!in_token) {
      in_token = true;
      token_quoted = false;
      token_start = out.size();
    }
  };

  const auto fail = [&](TokenizeError error) noexcept {
    result.error = error;
    return result;
  };

  auto pos = std::size_t{0u};
  while (pos < line.size()) {
    const char ch = line[pos];

    if (detail::is_blank(ch)) {
      if (!finish_token()) {
        return fail(TokenizeError::TooManyTokens);
      }
      ++pos;
      continue;
    }

    if (ch == '#' && !in_token) {
      result.open = true;
      break;  // comment to end of line
    }

    begin_token();

    if (ch == '\'' || ch == '"' || ch == '\\') {
      token_quoted = true;
    }

    if (ch == '\'') {
      const auto close = detail::find_char(line, '\'', pos + 1u);
      if (close == detail::kNotFound) {
        return fail(TokenizeError::UnterminatedQuote);
      }
      if (!out.put(detail::slice(line, pos + 1u, close - pos - 1u))) {
        return fail(TokenizeError::ScratchFull);
      }
      pos = close + 1u;
    } else if (ch == '"') {
      ++pos;
      auto closed = false;
      while (pos < line.size()) {
        const char inner = line[pos];
        if (inner == '"') {
          closed = true;
          ++pos;
          break;
        }
        if (inner == '\\' && pos + 1u < line.size() &&
            (line[pos + 1u] == '"' || line[pos + 1u] == '\\' || line[pos + 1u] == '$')) {
          if (!out.put(line[pos + 1u])) {
            return fail(TokenizeError::ScratchFull);
          }
          pos += 2u;
        } else if (inner == '$') {
          ++pos;
          if (const auto error = detail::expand_variable(line, pos, out, resolver); error != TokenizeError::None) {
            return fail(error);
          }
        } else {
          if (!out.put(inner)) {
            return fail(TokenizeError::ScratchFull);
          }
          ++pos;
        }
      }
      if (!closed) {
        return fail(TokenizeError::UnterminatedQuote);
      }
    } else if (ch == '\\') {
      if (pos + 1u >= line.size()) {
        return fail(TokenizeError::TrailingEscape);
      }
      if (!out.put(line[pos + 1u])) {
        return fail(TokenizeError::ScratchFull);
      }
      pos += 2u;
    } else if (ch == '$') {
      ++pos;
      if (const auto error = detail::expand_variable(line, pos, out, resolver); error != TokenizeError::None) {
        return fail(error);
      }
    } else {
      if (!out.put(ch)) {
        return fail(TokenizeError::ScratchFull);
      }
      ++pos;
    }
  }

  result.open = result.open || in_token;
  if (!finish_token()) {
    return fail(TokenizeError::TooManyTokens);
  }
  return result;
}

}  // namespace consulate::shell

#endif
