#ifndef CONSULATE_SHELL_COMMAND_HPP
#define CONSULATE_SHELL_COMMAND_HPP

#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "consulate/io/Format.hpp"

// Command model of the consulate shell (U-Boot style: `name arg arg ...`, with optional nested groups).
//
//   // A command: name, one-line help, argument synopsis, min/max argument count, handler.
//   shell::Command{"led", "control the LED", "<on|off|toggle>", 1, 1,
//                  [&](shell::Args args, io::OutputStream out) {
//                    ...
//                    return shell::kOk;
//                  }};
//
//   // A group of subcommands: `i2c probe 0`, `i2c read 0x50 4`.
//   shell::Group{"i2c", "I2C bus tools",
//                shell::Command{"probe", "scan a bus", "<bus>", 1, 1, probe},
//                shell::Command{"read", "read bytes", "<addr> <count>", 2, 2, read}};
//
// A handler is invocable as `R(Args, io::OutputStream)`, `R(Args)` or `R()`, where R is `void` or `int`. `Args` holds
// only the arguments (not the command name) and the shell has already checked their count against min/max. Returning
// `kUsage` makes the shell print the command's usage line; any other non-zero value is a silent failure code.
//
// Everything is stored by value and nothing allocates. The shell never sees the handler types: each command is
// flattened into a small uniform `Node`, so the lookup, help and completion code is shared by all commands.

namespace consulate::shell {

using Args = std::span<const std::string_view>;

inline constexpr int kOk = 0;
inline constexpr int kFail = 1;
inline constexpr int kUsage = -1;  // "print my usage line", as U-Boot's CMD_RET_USAGE

// Uniform, type-erased description of a command or group. `Node`s of plain functions can live in flash (as a
// `constexpr` node in the `consulate_cmds` section, see Section.hpp); nodes of lambdas with state are built at run
// time by `TupleRegistry`.
struct Node {
  using InvokeFn = int (*)(void* ctx, Args args, io::OutputStream out);

  std::string_view name;
  std::string_view help;
  std::string_view usage;  // argument synopsis, e.g. "<addr> [count]"
  std::uint8_t min_args = 0u;
  std::uint8_t max_args = 255u;
  InvokeFn invoke = nullptr;  // null for a group
  void* ctx = nullptr;
  const Node* children = nullptr;
  std::size_t child_count = 0u;

  [[nodiscard]] constexpr bool is_group() const noexcept { return invoke == nullptr; }
  [[nodiscard]] constexpr std::span<const Node> subcommands() const noexcept { return {children, child_count}; }
};

template <typename Handler>
concept CommandHandler =
    std::invocable<Handler&, Args, io::OutputStream> || std::invocable<Handler&, Args> || std::invocable<Handler&>;

namespace detail {

template <typename Result>
constexpr int to_status(Result&& result) noexcept {
  static_assert(!std::is_same_v<std::remove_cvref_t<Result>, bool>,
                "a shell handler must return void or an int status (0 = ok), not bool: true would read as failure");
  static_assert(std::convertible_to<Result, int>, "a shell handler must return void or something convertible to int");
  return static_cast<int>(result);
}

// Calls `handler` as `R(Args, OutputStream)`, `R(Args)` or `R()`, whichever it accepts, and turns R into a status.
template <typename Handler>
int call_handler(Handler&& handler, Args args, io::OutputStream out) {
  if constexpr (std::invocable<Handler&, Args, io::OutputStream>) {
    if constexpr (std::is_void_v<std::invoke_result_t<Handler&, Args, io::OutputStream>>) {
      handler(args, out);
      return kOk;
    } else {
      return to_status(handler(args, out));
    }
  } else if constexpr (std::invocable<Handler&, Args>) {
    if constexpr (std::is_void_v<std::invoke_result_t<Handler&, Args>>) {
      handler(args);
      return kOk;
    } else {
      return to_status(handler(args));
    }
  } else {
    if constexpr (std::is_void_v<std::invoke_result_t<Handler&>>) {
      handler();
      return kOk;
    } else {
      return to_status(handler());
    }
  }
}

template <typename Handler>
int invoke_handler(void* ctx, Args args, io::OutputStream out) {
  return call_handler(*static_cast<Handler*>(ctx), args, out);
}

}  // namespace detail

// Adapter for plain functions: `&invoke_function<my_handler>` is a constant `Node::InvokeFn`, so the node that uses it
// can be a `constexpr` object placed in flash.
template <auto Function>
int invoke_function(void*, Args args, io::OutputStream out) {
  return detail::call_handler(Function, args, out);
}

// A command bound to a handler. `usage` may be empty for commands without arguments.
template <CommandHandler Handler>
struct Command {
  std::string_view name;
  std::string_view help;
  std::string_view usage;
  std::uint8_t min_args;
  std::uint8_t max_args;
  Handler handler;

  [[nodiscard]] Node node() noexcept {
    return Node{name, help, usage, min_args, max_args, &detail::invoke_handler<Handler>, &handler, nullptr, 0u};
  }
};

template <typename Handler>
Command(std::string_view, std::string_view, std::string_view, int, int, Handler) -> Command<Handler>;

// A named set of subcommands. Its nodes are built by `build()` once the group sits at its final address (that is
// `TupleRegistry`'s job), so a `Group` may be freely moved before then.
template <typename... Children>
class Group {
 public:
  constexpr Group(std::string_view name, std::string_view help, Children... children)
      : name_(name), help_(help), children_(std::move(children)...) {}

  [[nodiscard]] Node build() noexcept {
    std::apply(
        [this](auto&... child) {
          auto index = std::size_t{0u};
          ((child_nodes_[index++] = make_node(child)), ...);
        },
        children_);
    return Node{name_, help_, {}, 0u, 255u, nullptr, nullptr, child_nodes_.data(), child_nodes_.size()};
  }

 private:
  std::string_view name_;
  std::string_view help_;
  std::tuple<Children...> children_;
  std::array<Node, sizeof...(Children)> child_nodes_{};

  template <typename Handler>
  static Node make_node(Command<Handler>& command) noexcept {
    return command.node();
  }

  template <typename... Inner>
  static Node make_node(Group<Inner...>& group) noexcept {
    return group.build();
  }
};

// ---- Argument parsing helpers ---------------------------------------------------------------------------------------

namespace detail {

// Removes a sign from `text` and tells whether it was '-'.
[[nodiscard]] constexpr bool take_sign(std::string_view& text) noexcept {
  if (text.empty() || (text.front() != '-' && text.front() != '+')) {
    return false;
  }
  const auto negative = text.front() == '-';
  text.remove_prefix(1u);
  return negative;
}

// Removes a 0x or 0b prefix from `text` and returns the base it stands for.
[[nodiscard]] constexpr int take_base(std::string_view& text) noexcept {
  if (text.size() <= 2u || text[0] != '0') {
    return 10;
  }
  const auto base = (text[1] == 'x' || text[1] == 'X') ? 16 : (text[1] == 'b' || text[1] == 'B') ? 2 : 10;
  if (base != 10) {
    text.remove_prefix(2u);
  }
  return base;
}

// The number of that sign and magnitude, or nullopt if T cannot hold it.
template <std::integral T>
[[nodiscard]] constexpr std::optional<T> with_sign(std::uint64_t magnitude, bool negative) noexcept {
  if (!negative) {
    const auto fits = magnitude <= static_cast<std::uint64_t>(std::numeric_limits<T>::max());
    return fits ? std::optional<T>{static_cast<T>(magnitude)} : std::nullopt;
  }
  // Magnitude of the most negative value of T, computed without overflow.
  const auto limit = static_cast<std::uint64_t>(-(std::numeric_limits<T>::min() + 1)) + 1u;
  if (magnitude > limit) {
    return std::nullopt;
  }
  return magnitude == limit ? std::numeric_limits<T>::min() : static_cast<T>(-static_cast<T>(magnitude));
}

}  // namespace detail

// Parses an integer written in decimal, or in hexadecimal / binary with a 0x / 0b prefix, optionally negative for
// signed types. Returns nullopt if the text is not a number or the value is outside [min, max].
template <std::integral T>
[[nodiscard]] std::optional<T> parse_integer(std::string_view text, T min = std::numeric_limits<T>::min(),
                                             T max = std::numeric_limits<T>::max()) noexcept {
  const auto negative = detail::take_sign(text);
  const auto base = detail::take_base(text);
  if (text.empty() || (negative && !std::is_signed_v<T>)) {
    return std::nullopt;
  }

  // Parse the magnitude as unsigned 64-bit, then range-check in a wide signed/unsigned-safe way.
  auto magnitude = std::uint64_t{0u};
  const auto* const end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, magnitude, base);
  if (parsed.ec != std::errc{} || parsed.ptr != end) {
    return std::nullopt;
  }

  const auto value = detail::with_sign<T>(magnitude, negative);
  return (value.has_value() && *value >= min && *value <= max) ? value : std::nullopt;
}

// Index of `text` in `choices`, or nullopt. `parse_choice("on", {"off", "on"})` is 1.
[[nodiscard]] inline std::optional<std::size_t> parse_choice(std::string_view text,
                                                             std::span<const std::string_view> choices) noexcept {
  for (auto i = std::size_t{0u}; i < choices.size(); ++i) {
    if (choices[i] == text) {
      return i;
    }
  }
  return std::nullopt;
}

[[nodiscard]] inline std::optional<std::size_t> parse_choice(std::string_view text,
                                                             std::initializer_list<std::string_view> choices) noexcept {
  return parse_choice(text, std::span<const std::string_view>{choices.begin(), choices.size()});
}

// Prints "Invalid value 'x' for 'name' (expected ...)" and returns kFail, for one-line argument errors.
inline int invalid_value(io::OutputStream out, std::string_view name, std::string_view value,
                         std::string_view expected) noexcept {
  out.write("Invalid value '");
  out.write(value);
  out.write("' for '");
  out.write(name);
  out.write("' (expected ");
  out.write(expected);
  out.write(")\r\n");
  return kFail;
}

}  // namespace consulate::shell

#endif
