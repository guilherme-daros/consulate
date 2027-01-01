#ifndef CONSULATE_SHELL_BUILTINS_HPP
#define CONSULATE_SHELL_BUILTINS_HPP

#include <array>
#include <cstddef>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/Command.hpp"
#include "consulate/shell/CommandTree.hpp"
#include "consulate/shell/Env.hpp"
#include "consulate/shell/Help.hpp"
#include "consulate/shell/History.hpp"

// The built-in commands of the shell. The context of each node is the one object its handler works on.

namespace consulate::shell::detail {

inline constexpr std::size_t kBuiltinCount = 7u;

// `ctx` is the CommandTree.
inline int run_help(void* ctx, Args args, io::OutputStream out) {
  const auto& tree = *static_cast<const CommandTree*>(ctx);
  if (args.empty()) {
    print_all_help(tree, out);
    return kOk;
  }
  const auto [node, used] = tree.resolve(args);
  if (node == nullptr) {
    out.write("No help for '");
    write_path(args.first(used), out);
    out.write("'\r\n");
    return kFail;
  }
  print_node_help(args.first(used), *node, out);
  return kOk;
}

// `ctx` is the HistoryBase.
inline int run_history(void* ctx, Args, io::OutputStream out) {
  const auto& history = *static_cast<const HistoryBase*>(ctx);
  for (auto i = std::size_t{0u}; i < history.size(); ++i) {
    io::print(out, "{:>4}  ", i + 1u);
    out.write(history.at(i));
    out.write("\r\n");
  }
  return kOk;
}

// `ctx` is the EnvBase, as for `unset` and `printenv`.
inline int run_set(void* ctx, Args args, io::OutputStream out) {
  auto& env = *static_cast<EnvBase*>(ctx);
  const auto error = env.set(args[0], args.size() > 1u ? args[1] : std::string_view{});
  if (error != EnvError::None) {
    out.write("set: ");
    out.write(to_string(error));
    out.write("\r\n");
    return kFail;
  }
  return kOk;
}

inline int run_unset(void* ctx, Args args, io::OutputStream) {
  static_cast<EnvBase*>(ctx)->unset(args[0]);
  return kOk;
}

inline void print_variables(const EnvBase& env, io::OutputStream out) {
  for (auto i = std::size_t{0u}; i < env.size(); ++i) {
    out.write(env.key_at(i));
    out.write_char('=');
    out.write(env.value_at(i));
    out.write("\r\n");
  }
}

inline int run_printenv(void* ctx, Args args, io::OutputStream out) {
  const auto& env = *static_cast<const EnvBase*>(ctx);
  if (args.empty()) {
    print_variables(env, out);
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

inline int run_echo(void*, Args args, io::OutputStream out) {
  write_path(args, out);
  out.write("\r\n");
  return kOk;
}

// The nodes keep pointers to all three objects, which must outlive them.
[[nodiscard]] inline std::array<Node, kBuiltinCount> make_builtins(CommandTree& tree, HistoryBase& history,
                                                                   EnvBase& env) noexcept {
  return {
      Node{"help", "list commands, or describe one", "[command [subcommand]]", 0u, 255u, &run_help, &tree},
      Node{"?", "alias for help", "[command [subcommand]]", 0u, 255u, &run_help, &tree},
      Node{"history", "show the commands typed so far", "", 0u, 0u, &run_history, &history},
      Node{"set", "set an environment variable", "<name> [value]", 1u, 2u, &run_set, &env},
      Node{"unset", "remove an environment variable", "<name>", 1u, 1u, &run_unset, &env},
      Node{"printenv", "show environment variables", "[name]", 0u, 1u, &run_printenv, &env},
      Node{"echo", "print the arguments", "[args...]", 0u, 255u, &run_echo, nullptr},
  };
}

// True if the arguments of `node` are the name of a command.
[[nodiscard]] inline bool takes_command(const Node& node) noexcept { return node.invoke == &run_help; }

// True if the first argument of `node` is the name of a variable.
[[nodiscard]] inline bool takes_variable(const Node& node) noexcept {
  return node.invoke == &run_set || node.invoke == &run_unset || node.invoke == &run_printenv;
}

}  // namespace consulate::shell::detail

#endif
