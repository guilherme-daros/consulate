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

// The name at the start of `text`; empty if it does not start with one.
[[nodiscard]] constexpr std::string_view leading_name(std::string_view text) noexcept {
  auto length = std::size_t{0u};
  while (length < text.size() && is_name_char(text[length])) {
    ++length;
  }
  return slice(text, 0u, length);
}

[[nodiscard]] constexpr bool is_at(std::string_view line, std::size_t pos, char ch) noexcept {
  return pos < line.size() && line[pos] == ch;
}

// Parses a variable reference starting just after the '$' at line[pos]. On success appends its value to `out`,
// advances `pos` past the reference and returns None. A '$' that does not start a reference is appended literally.
[[nodiscard]] inline TokenizeError expand_variable(std::string_view line, std::size_t& pos, ScratchWriter& out,
                                                   const VarResolver& resolver) noexcept {
  const auto braced = is_at(line, pos, '{');
  const auto start = braced ? pos + 1u : pos;
  const auto name = leading_name(slice(line, start, line.size() - start));
  const auto end = start + name.size();
  if (braced && (name.empty() || !is_at(line, end, '}'))) {
    return TokenizeError::BadVariable;
  }
  if (name.empty()) {
    return out.put('$') ? TokenizeError::None : TokenizeError::ScratchFull;
  }
  pos = braced ? end + 1u : end;

  const auto value = resolver.lookup(name);
  if (value.has_value() && !out.put(*value)) {
    return TokenizeError::ScratchFull;
  }
  return TokenizeError::None;
}

// One run of tokenize().
class LineSplitter {
 public:
  LineSplitter(std::string_view line, std::span<char> scratch, std::span<std::string_view> tokens,
               const VarResolver& resolver) noexcept
      : line_(line), out_(scratch), tokens_(tokens), resolver_(resolver) {}

  [[nodiscard]] TokenizeResult run() noexcept {
    auto result = TokenizeResult{};
    while (result.error == TokenizeError::None && pos_ < line_.size() && !in_comment_) {
      result.error = step();
    }
    if (result.error == TokenizeError::None) {
      result.open = in_comment_ || in_token_;
      result.error = finish_token();
    }
    result.count = count_;
    return result;
  }

 private:
  // Takes a blank, the start of a comment, or a piece of a word: a quoted part, an escape, a variable or a character.
  [[nodiscard]] TokenizeError step() noexcept {
    const char ch = line_[pos_];
    if (is_blank(ch)) {
      ++pos_;
      return finish_token();
    }
    if (ch == '#' && !in_token_) {
      in_comment_ = true;  // to the end of the line
      return TokenizeError::None;
    }

    begin_token();
    ++pos_;
    switch (ch) {
      case '\'':
        return take_single_quoted();
      case '"':
        return take_double_quoted();
      case '\\':
        return take_escaped();
      case '$':
        return expand_variable(line_, pos_, out_, resolver_);
      default:
        return put(ch);
    }
  }

  void begin_token() noexcept {
    if (!in_token_) {
      in_token_ = true;
      token_quoted_ = false;
      token_start_ = out_.size();
    }
  }

  // Closes the token being built (if any) and stores its view.
  [[nodiscard]] TokenizeError finish_token() noexcept {
    if (!in_token_) {
      return TokenizeError::None;
    }
    if (out_.size() == token_start_ && !token_quoted_) {
      in_token_ = false;  // nothing but an expansion that came out empty: the word vanishes
      return TokenizeError::None;
    }
    if (count_ >= tokens_.size()) {
      return TokenizeError::TooManyTokens;
    }
    tokens_[count_++] = std::string_view{out_.data() + token_start_, out_.size() - token_start_};
    in_token_ = false;
    return TokenizeError::None;
  }

  // The rest are called with `pos_` just after the character that chose them.

  [[nodiscard]] TokenizeError take_single_quoted() noexcept {
    token_quoted_ = true;
    const auto close = find_char(line_, '\'', pos_);
    if (close == kNotFound) {
      return TokenizeError::UnterminatedQuote;
    }
    const auto text = slice(line_, pos_, close - pos_);
    pos_ = close + 1u;
    return out_.put(text) ? TokenizeError::None : TokenizeError::ScratchFull;
  }

  [[nodiscard]] TokenizeError take_double_quoted() noexcept {
    token_quoted_ = true;
    while (pos_ < line_.size()) {
      const char ch = line_[pos_++];
      if (ch == '"') {
        return TokenizeError::None;
      }
      if (const auto error = take_inside_quotes(ch); error != TokenizeError::None) {
        return error;
      }
    }
    return TokenizeError::UnterminatedQuote;
  }

  [[nodiscard]] TokenizeError take_inside_quotes(char ch) noexcept {
    if (ch == '$') {
      return expand_variable(line_, pos_, out_, resolver_);
    }
    // A backslash only escapes what would otherwise mean something here.
    if (ch == '\\' && pos_ < line_.size() && (line_[pos_] == '"' || line_[pos_] == '\\' || line_[pos_] == '$')) {
      return put(line_[pos_++]);
    }
    return put(ch);
  }

  [[nodiscard]] TokenizeError take_escaped() noexcept {
    token_quoted_ = true;
    if (pos_ >= line_.size()) {
      return TokenizeError::TrailingEscape;
    }
    return put(line_[pos_++]);
  }

  [[nodiscard]] TokenizeError put(char ch) noexcept {
    return out_.put(ch) ? TokenizeError::None : TokenizeError::ScratchFull;
  }

  std::string_view line_;
  ScratchWriter out_;
  std::span<std::string_view> tokens_;
  const VarResolver& resolver_;
  std::size_t pos_ = 0u;
  std::size_t count_ = 0u;
  std::size_t token_start_ = 0u;
  bool in_comment_ = false;
  bool in_token_ = false;
  bool token_quoted_ = false;  // the token contains a quote or an escape, so an empty result is a real argument
};

}  // namespace detail

// Splits `line` into tokens. Token text is stored in `scratch`; `tokens[i]` views into it. On error the tokens that
// were completed before the failure are still in `tokens[0, count)`, but callers should treat the line as rejected.
[[nodiscard]] inline TokenizeResult tokenize(std::string_view line, std::span<char> scratch,
                                             std::span<std::string_view> tokens,
                                             const VarResolver& resolver = {}) noexcept {
  return detail::LineSplitter{line, scratch, tokens, resolver}.run();
}

}  // namespace consulate::shell

#endif
