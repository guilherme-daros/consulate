#ifndef CONSULATE_SHELL_COMPLETION_HPP
#define CONSULATE_SHELL_COMPLETION_HPP

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/Builtins.hpp"
#include "consulate/shell/Command.hpp"
#include "consulate/shell/CommandTree.hpp"
#include "consulate/shell/Env.hpp"
#include "consulate/shell/LineEditor.hpp"
#include "consulate/shell/LineRunner.hpp"
#include "consulate/shell/Tokenizer.hpp"
#include "consulate/shell/UsageChoices.hpp"

// Tab completion of the shell. Nothing here is stored: the objects are made for one key press.

namespace consulate::shell::detail {

inline constexpr std::size_t kListColumnLimit = 64u;

[[nodiscard]] inline std::size_t common_prefix_length(std::string_view a, std::string_view b) noexcept {
  auto length = std::size_t{0u};
  while (length < a.size() && length < b.size() && a[length] == b[length]) {
    ++length;
  }
  return length;
}

[[nodiscard]] inline std::size_t last_word_start(std::string_view text) noexcept {
  auto start = text.size();
  while (start > 0u && !is_blank(text[start - 1u])) {
    --start;
  }
  return start;
}

// Knows what can follow the finished words of a line.
class CandidateFinder {
 public:
  CandidateFinder(const CommandTree& tree, const EnvBase& env) noexcept : tree_(tree), env_(env) {}

  // Passes `sink` everything that can follow `completed` (the finished words before the cursor) and starts with
  // `prefix`.
  void for_each_match(Args completed, std::string_view prefix, NameSink sink) const {
    for_each_candidate(completed, [&](std::string_view name) {
      if (starts_with(name, prefix)) {
        sink(name);
      }
    });
  }

 private:
  // Command and subcommand names, then a command's arguments.
  void for_each_candidate(Args completed, NameSink sink) const {
    if (completed.empty()) {
      for_each_name(completed, sink);
      return;
    }
    const auto [node, used] = tree_.resolve(completed);
    if (node == nullptr) {
      return;
    }
    if (node->is_group()) {
      for_each_name(completed, sink);
      return;
    }
    for_each_argument(*node, completed.subspan(used), sink);
  }

  // Passes `sink` the command names that can follow the path `words`: every root command for an empty path, else the
  // subcommands of the group it names.
  void for_each_name(Args words, NameSink sink) const {
    if (words.empty()) {
      tree_.for_each_root([&](const Node& root) {
        sink(root.name);
      });
      return;
    }
    const Node* node = tree_.resolve(words).node;
    if (node == nullptr || !node->is_group()) {
      return;
    }
    for (const auto& child : node->subcommands()) {
      sink(child.name);
    }
  }

  // `help` takes command names and `set` / `unset` / `printenv` variable names; for other commands the choices written
  // in the usage synopsis are offered. `args` are the finished arguments.
  void for_each_argument(const Node& node, Args args, NameSink sink) const {
    if (takes_command(node)) {
      for_each_name(args, sink);
    } else if (takes_variable(node)) {
      if (args.empty()) {
        for_each_variable(sink);
      }
    } else {
      for_each_usage_choice(node.usage, args.size(), sink);
    }
  }

  void for_each_variable(NameSink sink) const {
    for (auto i = std::size_t{0u}; i < env_.size(); ++i) {
      sink(env_.key_at(i));
    }
  }

  const CommandTree& tree_;
  const EnvBase& env_;
};

// Completes the word before the cursor of an editor.
class Completer {
 public:
  Completer(LineEditorBase& editor, LineRunner& runner, const CandidateFinder& finder) noexcept
      : editor_(editor), runner_(runner), finder_(finder) {}

  // Returns true if it listed the candidates, so the prompt and the line must be drawn again.
  [[nodiscard]] bool complete(io::OutputStream out) {
    const auto before = slice(editor_.line(), 0u, editor_.cursor());

    // The word being typed runs from the last blank to the cursor. What comes before it is read the way execute() would
    // read it, so quoting and variables give each argument its real position. No completion inside quotes, after an
    // escaped blank or in a comment, nor while a command runs (its arguments live in the storage used here).
    const auto start = last_word_start(before);
    const auto current = slice(before, start, before.size() - start);
    const auto parsed = runner_.busy() ? TokenizeResult{} : runner_.split(slice(before, 0u, start));
    if (runner_.busy() || !parsed.ok() || parsed.open) {
      out.write_char('\a');
      return false;
    }
    return complete_word(runner_.words(parsed.count), current, out);
  }

 private:
  // What the candidates that start with the typed word have in common.
  struct Summary {
    std::size_t count;
    std::string_view first;
    std::size_t common;
  };

  [[nodiscard]] Summary summarize(Args completed, std::string_view current) const {
    auto count = std::size_t{0u};
    auto first = std::string_view{};
    auto common = std::size_t{0u};
    finder_.for_each_match(completed, current, [&](std::string_view name) {
      first = count == 0u ? name : first;
      common = count == 0u ? name.size() : std::min(common, common_prefix_length(first, name));
      ++count;
    });
    return {count, first, common};
  }

  [[nodiscard]] bool complete_word(Args completed, std::string_view current, io::OutputStream out) {
    const auto found = summarize(completed, current);
    if (found.count == 0u) {
      out.write_char('\a');
      return false;
    }

    const auto extension = slice(found.first, current.size(), found.common - current.size());
    if (found.count == 1u) {
      editor_.insert(extension, out);
      editor_.insert(" ", out);
      return false;
    }
    if (!extension.empty()) {
      editor_.insert(extension, out);
      return false;
    }

    // Ambiguous and nothing more can be added.
    list_matches(completed, current, out);
    return true;
  }

  // Prints the candidates in columns, on lines of their own.
  void list_matches(Args completed, std::string_view prefix, io::OutputStream out) const {
    auto width = std::size_t{0u};
    finder_.for_each_match(completed, prefix, [&](std::string_view name) {
      width = std::max(width, name.size());
    });
    out.write("\r\n");
    auto column = std::size_t{0u};
    finder_.for_each_match(completed, prefix, [&](std::string_view name) {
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

  LineEditorBase& editor_;
  LineRunner& runner_;
  const CandidateFinder& finder_;
};

}  // namespace consulate::shell::detail

#endif
