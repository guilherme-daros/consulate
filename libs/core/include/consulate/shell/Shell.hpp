#ifndef CONSULATE_SHELL_SHELL_HPP
#define CONSULATE_SHELL_SHELL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "consulate/io/Commands.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/shell/Builtins.hpp"
#include "consulate/shell/Command.hpp"
#include "consulate/shell/CommandTree.hpp"
#include "consulate/shell/Completion.hpp"
#include "consulate/shell/Env.hpp"
#include "consulate/shell/History.hpp"
#include "consulate/shell/LineEditor.hpp"
#include "consulate/shell/LineRunner.hpp"
#include "consulate/shell/Registry.hpp"

// U-Boot-style interactive shell for a serial console: line editing, history, tab completion, quoting, environment
// variables, nested commands and generated help. Zero heap, no exceptions, no printf.
//
//   struct consulate::io::DefaultSource { using type = MySerial; };
//   struct consulate::io::DefaultSink { using type = MySerial; };
//
//   auto commands = shell::TupleRegistry{shell::Command{"led", "control the LED", "<on|off>", 1, 1, led_handler}};
//   auto section = shell::SectionRegistry{};              // optional: `constexpr` nodes in the consulate_cmds section
//   auto sh = shell::Shell{commands, section};
//   sh.print_prompt();
//   for (;;) {
//     sh.poll();                                          // drains the DefaultSource, runs complete lines
//   }
//
// Sizes are template parameters (`shell::Shell<shell::Config{.history_entries = 4}, ...>` via `make_shell`), so a
// firmware pays RAM only for what it asks for. All logic lives in the non-template `ShellBase`
// and the classes it is made of (LineRunner.hpp, Completion.hpp, CommandTree.hpp, Builtins.hpp, Help.hpp).
//
// Built-in commands: `help [command [subcommand]]` (also `?`), `history`, `set <name> [value]`, `unset <name>`,
// `printenv [name]`, `echo [args...]`. A registry command with the same name takes precedence over a built-in.
//
// Line syntax is described in Tokenizer.hpp (quotes, escapes, `$var` expansion, `#` comments). Lines end with CR, LF or
// CRLF; output uses CRLF so it displays correctly on any terminal.

namespace consulate::shell {

// Compile-time sizing of a shell instance (all RAM it needs is a few arrays of these sizes).
struct Config {
  std::size_t line_bytes = 128u;     // longest line that can be typed
  std::size_t scratch_bytes = 256u;  // room for the line after quote removal and $variable expansion
  std::size_t max_args = 16u;        // most words on a line, including the command name
  std::size_t history_bytes = 256u;  // text of remembered lines
  std::size_t history_entries = 8u;  // number of remembered lines
  std::size_t env_slots = 8u;        // number of variables
  std::size_t env_bytes = 256u;      // text of all variable names and values
};

class ShellBase {
 public:
  ShellBase(const ShellBase&) = delete;
  ShellBase& operator=(const ShellBase&) = delete;

  void set_prompt(std::string_view prompt) noexcept { prompt_ = prompt; }

  // How many commands have run and returned kOk. Unlike the bytes poll() counts, noise on a line is very unlikely to
  // raise it, and an empty or unknown command cannot.
  [[nodiscard]] std::size_t commands_succeeded() const noexcept { return runner_.commands_succeeded(); }
  [[nodiscard]] std::string_view prompt() const noexcept { return prompt_; }
  void print_prompt(io::OutputStream out) const noexcept { out.write(prompt_); }

  // Prints the prompt to the compile-time `io::DefaultSink`.
  template <typename Sink = io::DefaultSink>
  void print_prompt() const noexcept {
    static_assert(
        requires { sizeof(Sink); },
        "No default sink configured. Define: struct consulate::io::DefaultSink { using type = YourSink; };");
    if constexpr (requires { sizeof(Sink); }) {
      using Target = typename io::detail::ResolveStaticSink<Sink>::type;
      static_assert(io::detail::StaticWriteSink<Target>, "DefaultSink target must provide a static write().");
      if constexpr (io::detail::StaticWriteSink<Target>) {
        print_prompt(io::detail::make_static_output_stream<Target>());
      }
    }
  }

  [[nodiscard]] EnvBase& env() noexcept { return env_; }
  [[nodiscard]] const EnvBase& env() const noexcept { return env_; }
  [[nodiscard]] HistoryBase& history() noexcept { return history_; }
  [[nodiscard]] const HistoryBase& history() const noexcept { return history_; }
  [[nodiscard]] LineEditorBase& editor() noexcept { return editor_; }

  // Drops the line being typed (and any history browsing) without printing anything. Call it when a new terminal
  // session starts, so a half-typed line or a half-received escape sequence from the previous one cannot corrupt the
  // first command.
  void reset_line() noexcept {
    editor_.reset();
    history_.reset_navigation();
  }

  // Processes one received byte: edits the line, and on Enter runs it and prints the next prompt.
  void feed(std::uint8_t byte, io::OutputStream out) {
    switch (editor_.feed(byte, out)) {
      case LineEvent::None:
        break;
      case LineEvent::Line: {
        const auto line = editor_.line();
        history_.add(line);
        (void)execute(line, out);
        print_prompt(out);
        break;
      }
      case LineEvent::Cancel:
        history_.reset_navigation();  // the abandoned line is gone, so any history browsing ends with it
        print_prompt(out);
        break;
      case LineEvent::Complete:
        complete(out);
        break;
      case LineEvent::HistoryPrev:
        show_previous(out);
        break;
      case LineEvent::HistoryNext:
        show_next(out);
        break;
    }
  }

  // Drains `source` into the shell; returns the number of bytes consumed.
  template <io::ByteSource Source, io::WriteSink Sink>
  std::size_t poll(Source& source, Sink& sink) {
    const auto out = io::detail::make_output_stream(sink);
    auto consumed = std::size_t{0u};
    while (const auto byte = source.read_byte()) {
      feed(*byte, out);
      ++consumed;
    }
    return consumed;
  }

  // Same, using the compile-time `io::DefaultSource` and `io::DefaultSink`.
  template <typename Source = io::DefaultSource, typename Sink = io::DefaultSink>
  std::size_t poll() {
    static_assert(
        requires { sizeof(Source); },
        "No default source configured. Define: struct consulate::io::DefaultSource { using type = YourSource; };");
    static_assert(
        requires { sizeof(Sink); },
        "No default sink configured. Define: struct consulate::io::DefaultSink { using type = YourSink; };");
    auto consumed = std::size_t{0u};
    if constexpr (requires { sizeof(Source); } && requires { sizeof(Sink); }) {
      using SourceTarget = typename io::detail::ResolveStaticSink<Source>::type;
      using SinkTarget = typename io::detail::ResolveStaticSink<Sink>::type;
      static_assert(io::StaticByteSource<SourceTarget>, "DefaultSource target must provide a static read_byte().");
      static_assert(io::detail::StaticWriteSink<SinkTarget>, "DefaultSink target must provide a static write().");
      if constexpr (io::StaticByteSource<SourceTarget> && io::detail::StaticWriteSink<SinkTarget>) {
        const auto out = io::detail::make_static_output_stream<SinkTarget>();
        while (const auto byte = SourceTarget::read_byte()) {
          feed(*byte, out);
          ++consumed;
        }
      }
    }
    return consumed;
  }

  // Tokenizes and runs one line, returning the command's status (`kOk` on success). Errors are reported on `out`.
  // A handler must not call `execute()` itself: the tokens it was given live in storage the nested call would reuse,
  // so a nested call is refused with `kFail`.
  int execute(std::string_view line, io::OutputStream out) { return runner_.execute(line, out); }

 protected:
  ShellBase(LineEditorBase& editor, HistoryBase& history, EnvBase& env, std::span<char> scratch,
            std::span<std::string_view> tokens) noexcept
      : editor_(editor),
        history_(history),
        env_(env),
        runner_(tree_, env, scratch, tokens),
        builtins_(detail::make_builtins(tree_, history, env)) {}
  ~ShellBase() = default;

  [[nodiscard]] std::span<const Node> builtin_nodes() const noexcept { return builtins_; }
  void attach_tables(std::span<const std::span<const Node>> tables) noexcept { tree_.set_tables(tables); }

 private:
  void show_previous(io::OutputStream out) {
    if (!history_.browsing()) {
      editor_.stash();
    }
    if (const auto entry = history_.prev(); entry.has_value()) {
      editor_.replace(*entry, out);
    }
  }

  void show_next(io::OutputStream out) {
    if (const auto entry = history_.next(); entry.has_value()) {
      editor_.replace(history_.browsing() ? *entry : editor_.stashed(), out);
    }
  }

  void complete(io::OutputStream out) {
    const auto finder = detail::CandidateFinder{tree_, env_};
    if (detail::Completer{editor_, runner_, finder}.complete(out)) {
      print_prompt(out);
      editor_.redraw(out);
    }
  }

  LineEditorBase& editor_;
  HistoryBase& history_;
  EnvBase& env_;
  detail::CommandTree tree_;
  detail::LineRunner runner_;
  std::array<Node, detail::kBuiltinCount> builtins_;
  std::string_view prompt_ = "> ";
};

// The storage of a shell. It is a base class listed before `ShellBase`, so every array exists (its lifetime has begun)
// by the time `ShellBase` takes references and spans to them.
template <Config C>
struct ShellStorage {
  LineEditor<C.line_bytes> line_editor{};
  History<C.history_bytes, C.history_entries> command_history{};
  Env<C.env_slots, C.env_bytes> variables{};
  std::array<char, C.scratch_bytes> scratch{};
  std::array<std::string_view, C.max_args> tokens{};
};

// A shell with storage sized by `C` that searches `Registries` (in order) before its built-in commands.
//
// The registries are held by reference and must outlive the shell, so they must be named objects: passing a temporary
// (`Shell{TupleRegistry{...}}`, alone or next to named registries) is rejected at compile time because it would be
// destroyed while the shell still points into it. That includes a temporary `SectionRegistry`; give it a name.
template <Config C, NodeRegistry... Registries>
class Shell final : private ShellStorage<C>, public ShellBase {
  static_assert(C.max_args >= 1u, "Config::max_args must allow at least the command name");
  static_assert(C.scratch_bytes >= C.line_bytes,
                "Config::scratch_bytes must be at least line_bytes, or a plain line could fail to tokenize");

 public:
  explicit Shell(const Registries&... registries)
      : ShellBase(this->line_editor, this->command_history, this->variables, this->scratch, this->tokens),
        registry_tables_{registries.nodes()..., builtin_nodes()} {
    attach_tables(registry_tables_);
  }

  // Rejects any call that passes a temporary (alone or next to named registries): it would dangle.
  template <typename... Args>
    requires(sizeof...(Args) > 0u && ((!std::is_lvalue_reference_v<Args>) || ...))
  Shell(Args&&...) = delete;

 private:
  std::array<std::span<const Node>, sizeof...(Registries) + 1u> registry_tables_;
};

template <NodeRegistry... Registries>
Shell(const Registries&...) -> Shell<Config{}, Registries...>;

// Chooses a non-default configuration: `auto sh = shell::make_shell<shell::Config{.max_args = 8}>(commands);`
// The registries must be named objects, as for `Shell`.
template <Config C, NodeRegistry... Registries>
[[nodiscard]] Shell<C, Registries...> make_shell(const Registries&... registries) {
  return Shell<C, Registries...>{registries...};
}

template <Config C, typename... Registries>
  requires((!std::is_lvalue_reference_v<Registries>) || ...)
void make_shell(Registries&&...) = delete;  // a temporary registry would dangle

}  // namespace consulate::shell

#endif
