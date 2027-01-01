#ifndef CONSULATE_SHELL_SHELL_HPP
#define CONSULATE_SHELL_SHELL_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "consulate/io/Commands.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/shell/Command.hpp"
#include "consulate/shell/Env.hpp"
#include "consulate/shell/History.hpp"
#include "consulate/shell/LineEditor.hpp"
#include "consulate/shell/Registry.hpp"
#include "consulate/shell/Tokenizer.hpp"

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
// firmware pays RAM only for what it asks for. All logic lives in the non-template `ShellBase`.
//
// Built-in commands: `help [command [subcommand]]` (also `?`), `history`, `set <name> [value]`, `unset <name>`,
// `printenv [name]`, `echo [args...]`. A registry command with the same name takes precedence over a built-in.
//
// Line syntax is described in Tokenizer.hpp (quotes, escapes, `$var` expansion, `#` comments). Lines end with CR, LF or
// CRLF; output uses CRLF so it displays correctly on any terminal.

namespace consulate::shell {

namespace detail {

// A non-owning reference to any function object taking a std::string_view. The completion code passes it around instead
// of being a template, so there is one copy of each walk in flash. It must not outlive the callable.
class NameSink {
 public:
  template <typename Fn>
    requires(!std::is_same_v<std::remove_cvref_t<Fn>, NameSink>)
  NameSink(Fn&& fn) noexcept  // NOLINT(google-explicit-constructor): a lambda converts where a sink is expected
      : ctx_(const_cast<void*>(static_cast<const void*>(&fn))),
        call_([](void* ctx, std::string_view name) { (*static_cast<std::remove_reference_t<Fn>*>(ctx))(name); }) {}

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

}  // namespace detail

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
  [[nodiscard]] std::size_t commands_succeeded() const noexcept { return commands_succeeded_; }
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
  int execute(std::string_view line, io::OutputStream out) {
    if (executing_) {
      out.write("Error: a command cannot run another line\r\n");
      return kFail;
    }
    executing_ = true;
    const auto status = execute_line(line, out);
    executing_ = false;
    return status;
  }

 protected:
  ShellBase(LineEditorBase& editor, HistoryBase& history, EnvBase& env, std::span<char> scratch,
            std::span<std::string_view> tokens) noexcept
      : editor_(editor), history_(history), env_(env), scratch_(scratch), tokens_(tokens) {
    builtins_ = {
        Node{"help", "list commands, or describe one", "[command [subcommand]]", 0u, 255u, &run_help, this},
        Node{"?", "alias for help", "[command [subcommand]]", 0u, 255u, &run_help, this},
        Node{"history", "show the commands typed so far", "", 0u, 0u, &run_history, this},
        Node{"set", "set an environment variable", "<name> [value]", 1u, 2u, &run_set, this},
        Node{"unset", "remove an environment variable", "<name>", 1u, 1u, &run_unset, this},
        Node{"printenv", "show environment variables", "[name]", 0u, 1u, &run_printenv, this},
        Node{"echo", "print the arguments", "[args...]", 0u, 255u, &run_echo, this},
    };
  }
  ~ShellBase() = default;

  [[nodiscard]] std::span<const Node> builtin_nodes() const noexcept { return builtins_; }
  void attach_tables(std::span<const std::span<const Node>> tables) noexcept { tables_ = tables; }

 private:
  int execute_line(std::string_view line, io::OutputStream out) {
    const auto parsed = tokenize(line, scratch_, tokens_, env_.resolver());
    if (!parsed.ok()) {
      out.write("Error: ");
      out.write(to_string(parsed.error));
      out.write("\r\n");
      return kFail;
    }
    if (parsed.count == 0u) {
      return kOk;
    }
    const auto words = Args{tokens_.data(), parsed.count};

    const Node* node = find_root(words[0]);
    if (node == nullptr) {
      out.write("Unknown command '");
      out.write(words[0]);
      out.write("' - try 'help'\r\n");
      return kFail;
    }
    auto used = std::size_t{1u};
    while (node->is_group()) {
      if (used == words.size()) {
        print_node_help(words.first(used), *node, out);
        return kFail;
      }
      const Node* child = find_child(*node, words[used]);
      if (child == nullptr) {
        out.write("Unknown subcommand '");
        out.write(words[used]);
        out.write("'\r\n");
        print_node_help(words.first(used), *node, out);
        return kFail;
      }
      node = child;
      ++used;
    }

    return run(*node, words.first(used), words.subspan(used), out);
  }

  // `path` is how the command was called, without its arguments.
  int run(const Node& node, Args path, Args args, io::OutputStream out) {
    if (args.size() < node.min_args || args.size() > node.max_args) {
      print_usage(path, node, out);
      return kUsage;
    }
    const auto status = node.invoke(node.ctx, args, out);
    if (status == kOk) {
      ++commands_succeeded_;
    }
    if (status == kUsage) {
      print_usage(path, node, out);
    }
    return status;
  }

  static constexpr std::size_t kBuiltinCount = 7u;
  static constexpr std::size_t kListColumnLimit = 64u;

  // ---- History --------------------------------------------------------------------------------------------------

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

  // ---- Lookup ---------------------------------------------------------------------------------------------------

  [[nodiscard]] const Node* find_root(std::string_view name) const noexcept {
    for (const auto& table : tables_) {
      for (const auto& node : table) {
        if (node.name == name) {
          return &node;
        }
      }
    }
    return nullptr;
  }

  [[nodiscard]] static const Node* find_child(const Node& group, std::string_view name) noexcept {
    for (const auto& child : group.subcommands()) {
      if (child.name == name) {
        return &child;
      }
    }
    return nullptr;
  }

  // True if an earlier table (or an earlier entry of the same table) already provides a command with this name.
  [[nodiscard]] bool is_shadowed(const Node& node) const noexcept { return find_root(node.name) != &node; }

  // Calls fn(const Node&) for every distinct root command, in registration order.
  template <typename Fn>
  void for_each_root(Fn&& fn) const {
    for (const auto& table : tables_) {
      for (const auto& node : table) {
        if (!is_shadowed(node)) {
          fn(node);
        }
      }
    }
  }

  // ---- Help -----------------------------------------------------------------------------------------------------

  static void write_path(Args words, io::OutputStream out) noexcept {
    for (auto i = std::size_t{0u}; i < words.size(); ++i) {
      if (i != 0u) {
        out.write_char(' ');
      }
      out.write(words[i]);
    }
  }

  static void print_usage(Args path, const Node& node, io::OutputStream out) noexcept {
    out.write("Usage: ");
    write_path(path, out);
    if (node.is_group()) {
      out.write(" <subcommand> [args]");
    } else if (!node.usage.empty()) {
      out.write_char(' ');
      out.write(node.usage);
    }
    out.write("\r\n");
  }

  static void print_row(const Node& node, std::size_t name_width, io::OutputStream out) noexcept {
    out.write("  ");
    out.write(node.name);
    out.write_repeated(' ', name_width - node.name.size());
    out.write(" - ");
    out.write(node.help);
    out.write("\r\n");
  }

  // Describes a command, or lists the subcommands of a group.
  void print_node_help(Args path, const Node& node, io::OutputStream out) const noexcept {
    write_path(path, out);
    out.write(" - ");
    out.write(node.help);
    out.write("\r\n");
    print_usage(path, node, out);
    if (!node.is_group()) {
      return;
    }
    out.write("Subcommands:\r\n");
    auto width = std::size_t{0u};
    for (const auto& child : node.subcommands()) {
      width = child.name.size() > width ? child.name.size() : width;
    }
    for (const auto& child : node.subcommands()) {
      print_row(child, width, out);
    }
  }

  void print_all_help(io::OutputStream out) const noexcept {
    out.write("Commands:\r\n");
    auto width = std::size_t{0u};
    for_each_root([&](const Node& node) { width = node.name.size() > width ? node.name.size() : width; });
    for_each_root([&](const Node& node) { print_row(node, width, out); });
  }

  // ---- Tab completion -----------------------------------------------------------------------------------------

  static std::size_t common_prefix_length(std::string_view a, std::string_view b) noexcept {
    auto length = std::size_t{0u};
    while (length < a.size() && length < b.size() && a[length] == b[length]) {
      ++length;
    }
    return length;
  }

  // Follows `words` (at least one) from a root command down through groups. `used` is how many it consumed; `node` is
  // the command or group reached, or nullptr if the last consumed word names nothing.
  struct Resolved {
    const Node* node;
    std::size_t used;
  };

  [[nodiscard]] Resolved resolve(Args words) const noexcept {
    const Node* node = find_root(words[0]);
    auto used = std::size_t{1u};
    while (node != nullptr && node->is_group() && used < words.size()) {
      node = find_child(*node, words[used]);
      ++used;
    }
    return {node, used};
  }

  // Passes `sink` the command names that can follow the path `words`: every root command for an empty path, else the
  // subcommands of the group it names.
  void for_each_name(Args words, detail::NameSink sink) const {
    if (words.empty()) {
      for_each_root([&](const Node& node) { sink(node.name); });
      return;
    }
    const Node* node = resolve(words).node;
    if (node == nullptr || !node->is_group()) {
      return;
    }
    for (const auto& child : node->subcommands()) {
      sink(child.name);
    }
  }

  [[nodiscard]] static bool takes_variable(const Node& node) noexcept {
    return node.invoke == &run_set || node.invoke == &run_unset || node.invoke == &run_printenv;
  }

  // Passes `sink` everything that can follow `completed` (the finished words before the cursor): command and subcommand
  // names, then a command's arguments. `help` takes command names and `set` / `unset` / `printenv` variable names; for
  // other commands the choices written in the usage synopsis are offered.
  void for_each_candidate(Args completed, detail::NameSink sink) const {
    const auto [node, used] = completed.empty() ? Resolved{nullptr, 0u} : resolve(completed);
    if (completed.empty() || (node != nullptr && node->is_group())) {
      for_each_name(completed, sink);
      return;
    }
    if (node == nullptr) {
      return;
    }

    const auto args = completed.subspan(used);
    if (node->invoke == &run_help) {
      for_each_name(args, sink);
    } else if (takes_variable(*node)) {
      if (args.empty()) {
        for (auto i = std::size_t{0u}; i < env_.size(); ++i) {
          sink(env_.key_at(i));
        }
      }
    } else {
      detail::for_each_usage_choice(node->usage, args.size(), sink);
    }
  }

  // for_each_candidate(), but only those that start with `prefix`.
  void for_each_match(Args completed, std::string_view prefix, detail::NameSink sink) const {
    for_each_candidate(completed, [&](std::string_view name) {
      if (detail::starts_with(name, prefix)) {
        sink(name);
      }
    });
  }

  // Prints them in columns, on lines of their own.
  void list_matches(Args completed, std::string_view prefix, io::OutputStream out) const {
    auto width = std::size_t{0u};
    for_each_match(completed, prefix, [&](std::string_view name) { width = std::max(width, name.size()); });
    out.write("\r\n");
    auto column = std::size_t{0u};
    for_each_match(completed, prefix, [&](std::string_view name) {
      if (column != 0u && column + width + 2u > kListColumnLimit) {
        out.write("\r\n");
        column = 0u;
      }
      out.write(name);
      out.write_repeated(' ', width + 2u - name.size());
      column += width + 2u;
    });
    out.write("\r\n");
  }

  [[nodiscard]] static std::size_t last_word_start(std::string_view text) noexcept {
    auto start = text.size();
    while (start > 0u && !detail::is_blank(text[start - 1u])) {
      --start;
    }
    return start;
  }

  void complete(io::OutputStream out) {
    const auto before = detail::slice(editor_.line(), 0u, editor_.cursor());

    // The word being typed runs from the last blank to the cursor. What comes before it is read the way execute() would
    // read it, so quoting and variables give each argument its real position. No completion inside quotes, after an
    // escaped blank or in a comment, nor while a command runs (its arguments live in the storage used here).
    const auto start = last_word_start(before);
    const auto current = detail::slice(before, start, before.size() - start);
    const auto parsed =
        executing_ ? TokenizeResult{} : tokenize(detail::slice(before, 0u, start), scratch_, tokens_, env_.resolver());
    if (executing_ || !parsed.ok() || parsed.open) {
      out.write_char('\a');
      return;
    }
    const auto completed = Args{tokens_.data(), parsed.count};

    // What the candidates that start with `current` have in common.
    auto count = std::size_t{0u};
    auto first = std::string_view{};
    auto common = std::size_t{0u};
    for_each_match(completed, current, [&](std::string_view name) {
      first = count == 0u ? name : first;
      common = count == 0u ? name.size() : std::min(common, common_prefix_length(first, name));
      ++count;
    });
    if (count == 0u) {
      out.write_char('\a');
      return;
    }

    const auto extension = detail::slice(first, current.size(), common - current.size());
    if (count == 1u) {
      editor_.insert(extension, out);
      editor_.insert(" ", out);
      return;
    }
    if (!extension.empty()) {
      editor_.insert(extension, out);
      return;
    }

    // Ambiguous and nothing more can be added: show the candidates, then redraw the prompt and line.
    list_matches(completed, current, out);
    print_prompt(out);
    editor_.redraw(out);
  }

  // ---- Built-in commands ----------------------------------------------------------------------------------------

  static int run_help(void* ctx, Args args, io::OutputStream out) {
    const auto& self = *static_cast<const ShellBase*>(ctx);
    if (args.empty()) {
      self.print_all_help(out);
      return kOk;
    }
    const auto [node, used] = self.resolve(args);
    if (node == nullptr) {
      out.write("No help for '");
      write_path(args.first(used), out);
      out.write("'\r\n");
      return kFail;
    }
    self.print_node_help(args.first(used), *node, out);
    return kOk;
  }

  static int run_history(void* ctx, Args, io::OutputStream out) {
    const auto& history = static_cast<const ShellBase*>(ctx)->history_;
    for (auto i = std::size_t{0u}; i < history.size(); ++i) {
      io::print(out, "{:>4}  ", i + 1u);
      out.write(history.at(i));
      out.write("\r\n");
    }
    return kOk;
  }

  static int run_set(void* ctx, Args args, io::OutputStream out) {
    auto& env = static_cast<ShellBase*>(ctx)->env_;
    const auto error = env.set(args[0], args.size() > 1u ? args[1] : std::string_view{});
    if (error != EnvError::None) {
      out.write("set: ");
      out.write(to_string(error));
      out.write("\r\n");
      return kFail;
    }
    return kOk;
  }

  static int run_unset(void* ctx, Args args, io::OutputStream) {
    static_cast<ShellBase*>(ctx)->env_.unset(args[0]);
    return kOk;
  }

  static int run_printenv(void* ctx, Args args, io::OutputStream out) {
    const auto& env = static_cast<const ShellBase*>(ctx)->env_;
    if (args.empty()) {
      for (auto i = std::size_t{0u}; i < env.size(); ++i) {
        out.write(env.key_at(i));
        out.write_char('=');
        out.write(env.value_at(i));
        out.write("\r\n");
      }
      return kOk;
    }
    const auto value = env.get(args[0]);
    if (!value.has_value()) {
      out.write("## Error: \"");
      out.write(args[0]);
      out.write("\" not defined\r\n");
      return kFail;
    }
    out.write(*value);
    out.write("\r\n");
    return kOk;
  }

  static int run_echo(void*, Args args, io::OutputStream out) {
    write_path(args, out);
    out.write("\r\n");
    return kOk;
  }

  LineEditorBase& editor_;
  HistoryBase& history_;
  EnvBase& env_;
  std::span<char> scratch_;
  std::span<std::string_view> tokens_;
  std::span<const std::span<const Node>> tables_;
  std::array<Node, kBuiltinCount> builtins_{};
  std::string_view prompt_ = "> ";
  bool executing_ = false;
  std::size_t commands_succeeded_ = 0u;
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
