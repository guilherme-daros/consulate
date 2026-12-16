#ifndef CONSULATE_SHELL_REGISTRY_HPP
#define CONSULATE_SHELL_REGISTRY_HPP

#include <array>
#include <concepts>
#include <cstddef>
#include <span>
#include <tuple>
#include <utility>

#include "consulate/shell/Command.hpp"

// Where the shell finds its commands. A registry is anything with `std::span<const Node> nodes() const`; the shell
// takes any number of them and searches them in order, so the two registration styles mix freely:
//
//   - `TupleRegistry`   a list written in one place; handlers (lambdas with captures included) are stored by value.
//   - `SectionRegistry` (Section.hpp) commands that register themselves from any source file, via the linker.
//
//   auto board = shell::TupleRegistry{
//       shell::Command{"led", "control the LED", "<on|off|toggle>", 1, 1, [&](shell::Args args) { ... }},
//       shell::Group{"i2c", "I2C tools", shell::Command{"scan", "scan a bus", "<bus>", 1, 1, scan}},
//   };

namespace consulate::shell {

template <typename Registry>
concept NodeRegistry = requires(const Registry& registry) {
  { registry.nodes() } -> std::convertible_to<std::span<const Node>>;
};

// Commands and groups held by value in one place. The registry hands out pointers into itself (each node refers to
// its handler), so it can be neither copied nor moved; create it where it will live.
template <typename... Items>
class TupleRegistry {
 public:
  explicit TupleRegistry(Items... items) : items_(std::move(items)...) {
    std::apply(
        [this](auto&... item) {
          auto index = std::size_t{0u};
          ((nodes_[index++] = make_node(item)), ...);
        },
        items_);
  }

  TupleRegistry(const TupleRegistry&) = delete;
  TupleRegistry& operator=(const TupleRegistry&) = delete;

  [[nodiscard]] std::span<const Node> nodes() const noexcept { return nodes_; }

 private:
  template <typename Handler>
  static Node make_node(Command<Handler>& command) noexcept {
    return command.node();
  }

  template <typename... Children>
  static Node make_node(Group<Children...>& group) noexcept {
    return group.build();
  }

  std::tuple<Items...> items_;
  std::array<Node, sizeof...(Items)> nodes_{};
};

template <typename... Items>
TupleRegistry(Items...) -> TupleRegistry<Items...>;

}  // namespace consulate::shell

#endif
