#ifndef CONSULATE_SHELL_USAGE_CHOICES_HPP
#define CONSULATE_SHELL_USAGE_CHOICES_HPP

#include <cstddef>
#include <string_view>
#include <type_traits>

#include "consulate/shell/Tokenizer.hpp"

// Finds the literal choices a usage synopsis such as "<pin> [on|off]" offers for an argument, for tab completion.

namespace consulate::shell::detail {

// A non-owning reference to any function object taking a std::string_view. The completion code passes it around instead
// of being a template, so there is one copy of each walk in flash. It must not outlive the callable.
class NameSink {
 public:
  template <typename Fn>
    requires(!std::is_same_v<std::remove_cvref_t<Fn>, NameSink>)
  NameSink(Fn&& fn) noexcept  // NOLINT(google-explicit-constructor): a lambda converts where a sink is expected
      : ctx_(const_cast<void*>(static_cast<const void*>(&fn))), call_([](void* ctx, std::string_view name) {
          (*static_cast<std::remove_reference_t<Fn>*>(ctx))(name);
        }) {}

  void operator()(std::string_view name) const { call_(ctx_, name); }

 private:
  void* ctx_;
  void (*call_)(void*, std::string_view);
};

[[nodiscard]] constexpr bool opens_group(char c) noexcept { return c == '<' || c == '['; }
[[nodiscard]] constexpr bool closes_group(char c) noexcept { return c == '>' || c == ']'; }

// How much deeper into brackets `c` leads.
[[nodiscard]] constexpr int nesting_step(char c) noexcept { return opens_group(c) ? 1 : closes_group(c) ? -1 : 0; }

// True if the bracket that starts `text` is the one its last character closes, as in "<a|b>" but not "<a>|<b>".
[[nodiscard]] constexpr bool is_wrapped(std::string_view text) noexcept {
  if (text.size() < 2u || !opens_group(text.front()) || !closes_group(text.back())) {
    return false;
  }
  auto depth = 0;
  for (auto pos = std::size_t{0u}; pos + 1u < text.size(); ++pos) {
    depth += nesting_step(text[pos]);
    if (depth == 0) {
      return false;
    }
  }
  return true;
}

// True if `choice` can be typed as it stands: not empty, not "name...", and free of blanks and notation characters.
[[nodiscard]] constexpr bool is_literal_choice(std::string_view choice) noexcept {
  for (const char c : choice) {
    if (is_blank(c) || find_char("<>[]{}()", c, 0u) != kNotFound) {
      return false;
    }
  }
  return !choice.empty() && choice.back() != '.';
}

// The blank-separated item `index` outside any brackets, on the first line of `usage`; empty if there is none.
[[nodiscard]] constexpr std::string_view usage_item(std::string_view usage, std::size_t index) noexcept {
  auto depth = 0;
  auto start = std::size_t{0u};
  auto seen = std::size_t{0u};
  for (auto pos = std::size_t{0u}; pos <= usage.size(); ++pos) {
    const auto line_end = pos == usage.size() || usage[pos] == '\r' || usage[pos] == '\n';
    if (!line_end) {
      depth += nesting_step(usage[pos]);
      if (depth != 0 || !is_blank(usage[pos])) {
        continue;
      }
    }
    if (pos > start && seen++ == index) {
      return slice(usage, start, pos - start);
    }
    if (line_end) {
      break;
    }
    start = pos + 1u;
  }
  return {};
}

// The next '|' of `text` outside any brackets, or its end.
[[nodiscard]] constexpr std::size_t next_bar(std::string_view text) noexcept {
  auto nesting = 0;
  auto pos = std::size_t{0u};
  for (; pos < text.size() && (nesting != 0 || text[pos] != '|'); ++pos) {
    nesting += nesting_step(text[pos]);
  }
  return pos;
}

// Calls `sink` for each literal choice the usage synopsis gives argument `index` (0 = the first): in "<pin> [on|off]"
// argument 1 has "on" and "off". Arguments are the blank-separated items outside any brackets, on the first line only.
// A choice that is itself a placeholder ("<n>" in "<n>|all") or ends in "..." is skipped, and an item with no '|' has
// no choices.
inline void for_each_usage_choice(std::string_view usage, std::size_t index, NameSink sink) {
  auto item = usage_item(usage, index);
  while (is_wrapped(item)) {
    item = slice(item, 1u, item.size() - 2u);
  }
  if (next_bar(item) == item.size()) {
    return;
  }
  while (!item.empty()) {
    const auto bar = next_bar(item);
    const auto choice = slice(item, 0u, bar);
    item = bar == item.size() ? std::string_view{} : slice(item, bar + 1u, item.size() - bar - 1u);
    if (is_literal_choice(choice)) {
      sink(choice);
    }
  }
}

}  // namespace consulate::shell::detail

#endif
