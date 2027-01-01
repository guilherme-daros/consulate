#ifndef CONSULATE_SHELL_HELP_HPP
#define CONSULATE_SHELL_HELP_HPP

#include <cstddef>

#include "consulate/io/Format.hpp"
#include "consulate/shell/Command.hpp"
#include "consulate/shell/CommandTree.hpp"

// Prints the generated help and usage text of the shell. A `path` is how a command was called, without its arguments.

namespace consulate::shell::detail {

inline void write_path(Args words, io::OutputStream out) noexcept {
  for (auto i = std::size_t{0u}; i < words.size(); ++i) {
    if (i != 0u) {
      out.write_char(' ');
    }
    out.write(words[i]);
  }
}

inline void print_usage(Args path, const Node& node, io::OutputStream out) noexcept {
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

inline void print_row(const Node& node, std::size_t name_width, io::OutputStream out) noexcept {
  out.write("  ");
  out.write(node.name);
  out.write_repeated(' ', name_width - node.name.size());
  out.write(" - ");
  out.write(node.help);
  out.write("\r\n");
}

// Describes a command, or lists the subcommands of a group.
inline void print_node_help(Args path, const Node& node, io::OutputStream out) noexcept {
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

inline void print_all_help(const CommandTree& tree, io::OutputStream out) noexcept {
  out.write("Commands:\r\n");
  auto width = std::size_t{0u};
  tree.for_each_root([&](const Node& node) {
    width = node.name.size() > width ? node.name.size() : width;
  });
  tree.for_each_root([&](const Node& node) {
    print_row(node, width, out);
  });
}

}  // namespace consulate::shell::detail

#endif
