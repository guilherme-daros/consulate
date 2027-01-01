#ifndef CONSULATE_IO_COMMANDS_HPP
#define CONSULATE_IO_COMMANDS_HPP

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "consulate/io/Format.hpp"

// Zero-heap, chip-agnostic single-key command console.
//
// Replaces hand-written `switch (ch) { case 't': case 'T': ... }` loops in firmware demos:
//
//   auto commands = io::CommandTable{
//       io::Command{"t", "toggle LED", [&] { led.toggle(); }},
//       io::Command{"+-", "faster/slower", [&](char key) { adjust(key == '+'); }},
//       io::HelpCommand{"?"},
//   };
//   commands.poll(usb);          // drains usb.read_byte() and runs the matching handlers
//   commands.poll();             // same, from the compile-time consulate::io::DefaultSource
//   commands.print_help();       // "Commands: [t] toggle LED, [+/-] faster/slower, [?] help"
//
//   - Handlers are stored by value in a std::tuple (no heap, no type erasure, no dangling references).
//   - A handler is either `void()` or `void(char key)`; the latter lets one command own several keys.
//   - A key matches exactly first. If no command lists it as typed, ASCII letters then match in either case. So with
//     only "j" registered, 'J' also runs it (Caps Lock is harmless), while registering both "j" and "J" gives two
//     distinct commands. Every other key matches exactly.
//   - The help line is generated from the table, so it can never drift from the real key bindings.
//   - Works with any byte source exposing `std::optional<std::uint8_t> read_byte()`.

namespace consulate::io {

namespace detail {

[[nodiscard]] constexpr char fold_ascii_lower(char ch) noexcept {
  return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + ('a' - 'A')) : ch;
}

// `exact`: the key must appear as typed. Otherwise ASCII letters match in either case.
[[nodiscard]] constexpr bool command_accepts(std::string_view keys, char key, bool exact) noexcept {
  const char folded = fold_ascii_lower(key);
  for (const char candidate : keys) {
    if (exact ? candidate == key : fold_ascii_lower(candidate) == folded) {
      return true;
    }
  }
  return false;
}

// Index in `tables` of the command that should handle `key`, or tables.size() if none does: the first one that lists
// the key exactly as typed, failing that the first one that accepts it ignoring ASCII case. Deliberately a plain
// function, not a template, so every CommandTable in the firmware shares one copy of the matching code.
[[nodiscard]] inline std::size_t select_command(std::span<const std::string_view> key_lists, char key) noexcept {
  for (const bool exact : {true, false}) {
    for (auto i = std::size_t{0u}; i < key_lists.size(); ++i) {
      if (command_accepts(key_lists[i], key, exact)) {
        return i;
      }
    }
  }
  return key_lists.size();
}

// Writes one help entry ("[k] text", prefixed by "Commands: " or ", ") to `out`. Deliberately a plain function, not a
// template, so a table with N commands calls one shared copy instead of inlining N copies into Flash.
inline void write_help_entry(OutputStream out, bool& any, std::string_view keys, std::string_view help) noexcept {
  out.write(any ? std::string_view{", "} : std::string_view{"Commands: "});
  any = true;
  out.write_char('[');
  for (auto i = std::size_t{0u}; i < keys.size(); ++i) {
    if (i != 0u) {
      out.write_char('/');
    }
    out.write_char(keys[i]);
  }
  out.write("] ");
  out.write(help);
}

}  // namespace detail

// A byte-at-a-time input such as a USB CDC or UART console.
template <typename Source>
concept ByteSource = requires(Source& source) {
  { source.read_byte() } -> std::convertible_to<std::optional<std::uint8_t>>;
};

// Compile-time default input, mirroring `consulate::io::DefaultSink`. Define it once per firmware image:
//
//   struct consulate::io::DefaultSource { using type = MySerial; };
//
// The target must provide a static `std::optional<std::uint8_t> read_byte()`. It is used by the argument-less
// `CommandTable::poll()` overloads. Like DefaultSink, `DefaultSource` may also derive from / be the target itself.
struct DefaultSource;

template <typename Source>
concept StaticByteSource = requires {
  { Source::read_byte() } -> std::convertible_to<std::optional<std::uint8_t>>;
};

// One console command bound to one or more keys.
//   keys:    accepted keys, e.g. "t" or "+-" (a letter also matches in the other case unless another command
//            lists that case)
//   help:    description for print_help(); leave empty to hide the command from the help line
//   handler: `void()` or `void(char key)`
template <typename Handler>
  requires(std::invocable<Handler&> || std::invocable<Handler&, char>)
struct Command {
  std::string_view keys;
  std::string_view help;
  Handler handler;
};

// Built-in command that prints the table's own help line to the compile-time `consulate::io::DefaultSink`.
// It lists itself too, which avoids a handler that would have to reference the table it lives in.
struct HelpCommand {
  std::string_view keys{"h"};
  std::string_view help{"help"};
};

template <typename... Commands>
class CommandTable {
 public:
  constexpr explicit CommandTable(Commands... commands) : commands_(std::move(commands)...) {}

  [[nodiscard]] static constexpr std::size_t size() noexcept { return sizeof...(Commands); }

  // Runs the first command that lists `key` exactly as typed; failing that, the first one that accepts it ignoring
  // ASCII case. Returns false when no command matched.
  bool dispatch(char key) {
    const auto selected = select(key);
    if (selected == size()) {
      return false;
    }
    auto index = std::size_t{0u};
    std::apply(
        [&](auto&... command) {
          ((index++ == selected ? execute(command, key) : void()), ...);
        },
        commands_);
    return true;
  }

  // Drains `source`, dispatching every byte. Returns the number of bytes that matched a command.
  template <ByteSource Source>
  std::size_t poll(Source& source) {
    return poll(source, [](char) noexcept {});
  }

  // Same as above; `unmatched(char key)` is called for every byte no command accepted (e.g. to echo it).
  template <ByteSource Source, std::invocable<char> Unmatched>
  std::size_t poll(Source& source, Unmatched&& unmatched) {
    return drain(
        [&source] {
          return source.read_byte();
        },
        unmatched);
  }

  // Drains the compile-time `consulate::io::DefaultSource`.
  template <typename Source = DefaultSource>
  std::size_t poll() {
    return poll<Source>([](char) noexcept {});
  }

  // Drains the compile-time `consulate::io::DefaultSource`, passing unmatched keys to `unmatched(char key)`.
  template <typename Source = DefaultSource, std::invocable<char> Unmatched>
  std::size_t poll(Unmatched&& unmatched) {
    static_assert(
        requires { sizeof(Source); },
        "No default source configured. Define: struct consulate::io::DefaultSource { using type = YourSource; };");
    if constexpr (requires { sizeof(Source); }) {
      using Target = typename detail::ResolveStaticSink<Source>::type;
      static_assert(StaticByteSource<Target>,
                    "consulate::io::DefaultSource target must provide a static read_byte() returning "
                    "std::optional<std::uint8_t>.");
      if constexpr (StaticByteSource<Target>) {
        return drain(
            [] {
              return Target::read_byte();
            },
            unmatched);
      }
    }
    return 0u;
  }

  // Writes "Commands: [t] toggle LED, [+/-] faster/slower" plus a line ending to `sink`.
  // Prints nothing when every command is hidden.
  template <WriteSink Sink>
  void print_help(Sink&& sink) const {
    const auto out = detail::make_output_stream(sink);
    if (write_help(out)) {
      out.write(detail::line_ending_for<Sink>());
    }
  }

  // Same, to the compile-time `consulate::io::DefaultSink`.
  template <typename Sink = DefaultSink>
  void print_help() const {
    static_assert(
        requires { sizeof(Sink); },
        "No default sink configured. Define: struct consulate::io::DefaultSink { using type = YourSink; };");
    if constexpr (requires { sizeof(Sink); }) {
      using Target = typename detail::ResolveStaticSink<Sink>::type;
      const auto out = detail::make_static_output_stream<Target>();
      if (write_help(out)) {
        out.write(detail::line_ending_for<Target>());
      }
    }
  }

 private:
  template <typename Next, typename Unmatched>
  std::size_t drain(Next&& next, Unmatched& unmatched) {
    auto matched = std::size_t{0u};
    while (const auto byte = next()) {
      const auto key = static_cast<char>(*byte);
      if (dispatch(key)) {
        ++matched;
      } else {
        unmatched(key);
      }
    }
    return matched;
  }

  // The command that should handle `key`, or size() if none does. See detail::select_command.
  [[nodiscard]] std::size_t select(char key) const {
    const auto key_lists = std::apply(
        [](const auto&... command) {
          return std::array<std::string_view, sizeof...(Commands) + 1u>{command.keys..., {}};
        },
        commands_);
    return detail::select_command(std::span{key_lists.data(), sizeof...(Commands)}, key);
  }

  template <typename Handler>
  static void execute(Command<Handler>& command, char key) {
    if constexpr (std::invocable<Handler&, char>) {
      command.handler(key);
    } else {
      command.handler();
    }
  }

  void execute(HelpCommand&, char) { print_help(); }

  // Streams the help line body to `out` (no line ending); returns whether anything was written.
  bool write_help(OutputStream out) const {
    auto any = false;
    std::apply(
        [&](const auto&... command) {
          // Entries without help text stay hidden (e.g. "\r\n" keys).
          ((command.help.empty() ? void() : detail::write_help_entry(out, any, command.keys, command.help)), ...);
        },
        commands_);
    return any;
  }

  std::tuple<Commands...> commands_;
};

template <typename... Commands>
CommandTable(Commands...) -> CommandTable<Commands...>;

}  // namespace consulate::io

#endif
