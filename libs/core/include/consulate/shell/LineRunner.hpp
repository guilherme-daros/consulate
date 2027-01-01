#ifndef CONSULATE_SHELL_LINE_RUNNER_HPP
#define CONSULATE_SHELL_LINE_RUNNER_HPP

#include <cstddef>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/Command.hpp"
#include "consulate/shell/CommandTree.hpp"
#include "consulate/shell/Env.hpp"
#include "consulate/shell/Help.hpp"
#include "consulate/shell/Tokenizer.hpp"

namespace consulate::shell::detail {

// Splits lines into words and runs the command they name. It owns the use of the word storage, so it also tells when
// that storage is taken by a running command.
class LineRunner {
 public:
  LineRunner(const CommandTree& tree, const EnvBase& env, std::span<char> scratch,
             std::span<std::string_view> tokens) noexcept
      : tree_(tree), env_(env), scratch_(scratch), tokens_(tokens) {}

  // True while a command runs: its arguments live in the storage split() would overwrite.
  [[nodiscard]] bool busy() const noexcept { return executing_; }
  [[nodiscard]] std::size_t commands_succeeded() const noexcept { return commands_succeeded_; }

  // Splits `line`; words() then gives the first `count` words. Not to be called while busy().
  [[nodiscard]] TokenizeResult split(std::string_view line) noexcept {
    return tokenize(line, scratch_, tokens_, env_.resolver());
  }
  [[nodiscard]] Args words(std::size_t count) const noexcept { return Args{tokens_.data(), count}; }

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

 private:
  int execute_line(std::string_view line, io::OutputStream out) {
    const auto parsed = split(line);
    if (!parsed.ok()) {
      out.write("Error: ");
      out.write(to_string(parsed.error));
      out.write("\r\n");
      return kFail;
    }
    if (parsed.count == 0u) {
      return kOk;
    }
    return execute_words(words(parsed.count), out);
  }

  // `line_words` holds at least the command name.
  int execute_words(Args line_words, io::OutputStream out) {
    const Node* node = tree_.find_root(line_words[0]);
    if (node == nullptr) {
      out.write("Unknown command '");
      out.write(line_words[0]);
      out.write("' - try 'help'\r\n");
      return kFail;
    }
    auto used = std::size_t{1u};
    while (node->is_group()) {
      if (used == line_words.size()) {
        print_node_help(line_words.first(used), *node, out);
        return kFail;
      }
      const Node* child = CommandTree::find_child(*node, line_words[used]);
      if (child == nullptr) {
        out.write("Unknown subcommand '");
        out.write(line_words[used]);
        out.write("'\r\n");
        print_node_help(line_words.first(used), *node, out);
        return kFail;
      }
      node = child;
      ++used;
    }
    return run(*node, line_words.first(used), line_words.subspan(used), out);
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

  const CommandTree& tree_;
  const EnvBase& env_;
  std::span<char> scratch_;
  std::span<std::string_view> tokens_;
  bool executing_ = false;
  std::size_t commands_succeeded_ = 0u;
};

}  // namespace consulate::shell::detail

#endif
