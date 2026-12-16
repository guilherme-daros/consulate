#ifndef CONSULATE_SHELL_SECTION_HPP
#define CONSULATE_SHELL_SECTION_HPP

#include <cstddef>
#include <span>

#include "consulate/shell/Command.hpp"
#include "consulate/shell/Registry.hpp"

// Linker-section command registration (U-Boot's `U_BOOT_CMD`): a command is declared next to the code it controls, in
// any source file, and needs no central table.
//
//   namespace {
//   int led_cmd(shell::Args args, io::OutputStream out) { ... return shell::kOk; }
//
//   [[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
//   constexpr shell::Node led_node{"led", "control the LED", "<on|off|toggle>", 1, 1,
//                                  &shell::invoke_function<led_cmd>, nullptr, nullptr, 0u};
//   }  // namespace
//
//   auto section = shell::SectionRegistry{};      // finds every command declared that way
//
// Each declaration is one `constexpr Node` placed in the `consulate_cmds` section, so the whole table lives in flash
// and costs no RAM or start-up code. The node's fields are, in order: name, help, usage, min_args, max_args, the invoke
// function, and then `nullptr, nullptr, 0u` (no context, no subcommands). `invoke_function<fn>` adapts a plain function
// taking `(Args, OutputStream)`, `(Args)` or `()` and returning `void` or `int`. It receives no context, so state
// belongs in globals or in a `TupleRegistry` command instead. Keep `min_args <= max_args`: nothing checks it.
//
// All three attributes are needed:
//   - `section("consulate_cmds")` is how the linker gathers the nodes;
//   - `used` keeps a node alive through `--gc-sections` even though nothing refers to it;
//   - `aligned(alignof(Node))` keeps the entries exactly `sizeof(Node)` apart. The registry reads the section as an
//     array, and without an explicit alignment GCC on x86-64 rounds each object up to 32 bytes, which breaks that.
// Keep the node `constexpr` (read-only): mixing read-only and writable objects in one section can make the linker
// reject the link.
//
// The registry reads the `__start_consulate_cmds` / `__stop_consulate_cmds` symbols. GNU ld and lld define them
// automatically for a section whose name is a valid C identifier; bare-metal linker scripts must provide them (see
// `libs/rp2040/boot/rp2040_app.ld`). When no command was declared the symbols are absent, and the registry is empty.
//
// Section order is link order, so do not rely on the order commands are listed in.

extern "C" {
extern const consulate::shell::Node __start_consulate_cmds[] __attribute__((weak));
extern const consulate::shell::Node __stop_consulate_cmds[] __attribute__((weak));
}

namespace consulate::shell {

class SectionRegistry {
 public:
  [[nodiscard]] std::span<const Node> nodes() const noexcept {
    const Node* const first = __start_consulate_cmds;
    const Node* const last = __stop_consulate_cmds;
    if (first == nullptr || last == nullptr || last < first) {
      return {};
    }
    return {first, static_cast<std::size_t>(last - first)};
  }
};

}  // namespace consulate::shell

#endif
