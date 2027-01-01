#ifndef CONSULATE_SHELL_COMMAND_TREE_HPP
#define CONSULATE_SHELL_COMMAND_TREE_HPP

#include <cstddef>
#include <span>
#include <string_view>

#include "consulate/shell/Command.hpp"

namespace consulate::shell::detail {

// Finds commands by name in the tables of a shell, which it searches in order, and in their groups.
class CommandTree {
 public:
  // `node` is the command or group reached, or nullptr if the last consumed word names nothing. `used` is how many
  // words were consumed.
  struct Resolved {
    const Node* node;
    std::size_t used;
  };

  void set_tables(std::span<const std::span<const Node>> tables) noexcept { tables_ = tables; }

  [[nodiscard]] const Node* find_root(std::string_view name) const noexcept {
    for (const auto& table : tables_) {
      if (const Node* node = find_in(table, name); node != nullptr) {
        return node;
      }
    }
    return nullptr;
  }

  [[nodiscard]] static const Node* find_child(const Node& group, std::string_view name) noexcept {
    return find_in(group.subcommands(), name);
  }

  // Follows `words` (at least one) from a root command down through groups.
  [[nodiscard]] Resolved resolve(Args words) const noexcept {
    const Node* node = find_root(words[0]);
    auto used = std::size_t{1u};
    while (node != nullptr && node->is_group() && used < words.size()) {
      node = find_child(*node, words[used]);
      ++used;
    }
    return {node, used};
  }

  // Calls fn(const Node&) for every distinct root command, in registration order.
  template <typename Fn>
  void for_each_root(const Fn& fn) const {
    for (const auto& table : tables_) {
      for (const auto& node : table) {
        if (!is_shadowed(node)) {
          fn(node);
        }
      }
    }
  }

 private:
  [[nodiscard]] static const Node* find_in(std::span<const Node> nodes, std::string_view name) noexcept {
    for (const auto& node : nodes) {
      if (node.name == name) {
        return &node;
      }
    }
    return nullptr;
  }

  // True if an earlier table (or an earlier entry of the same table) already provides a command with this name.
  [[nodiscard]] bool is_shadowed(const Node& node) const noexcept { return find_root(node.name) != &node; }

  std::span<const std::span<const Node>> tables_;
};

}  // namespace consulate::shell::detail

#endif
