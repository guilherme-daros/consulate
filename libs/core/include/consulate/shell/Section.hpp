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
// What each attribute is for:
//   - `section("consulate_cmds")` is how the linker gathers the nodes into one array.
//   - `aligned(alignof(Node))` keeps the entries exactly `sizeof(Node)` apart. The registry reads the section as an
//     array, and without an explicit alignment GCC on x86-64 rounds each object up to 32 bytes, which breaks that.
//     `SectionRegistry` usually reports an empty list if the section is not a whole number of nodes long (a heuristic:
//     a misaligned section whose size happens to be a multiple of `sizeof(Node)` is not detected).
//   - `used` stops the compiler discarding the object, which nothing refers to and which has internal linkage. It does
//     NOT make the linker keep the section: under `--gc-sections` that is done by `KEEP(*(consulate_cmds))` in the
//     RP2040 linker scripts, and on a host by GNU ld's default of keeping a section that a `__start_` symbol refers
//     to. A host link with `-Wl,-z,start-stop-gc` (and probably lld) would drop the section and leave the registry
//     empty; `gnu::retain` fixes that where the compiler supports it, but arm-none-eabi-gcc 14 does not, so it is
//     not part of the recipe.
// Declare every node `constexpr`. On firmware that places them in read-only flash; a position-independent host
// executable may still put the section in a writable segment because the nodes contain relocated pointers, which is
// harmless. Do not mix `constexpr` nodes with non-const ones in the same section, since the section flags then differ.
// `min_args <= max_args` is not checked.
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
    // A length that is not a whole number of nodes means the entries are not `sizeof(Node)` apart (typically a node
    // declared without `gnu::aligned`). Reading them as an array would yield garbage, so report none instead.
    const auto bytes =
        static_cast<std::size_t>(reinterpret_cast<const char*>(last) - reinterpret_cast<const char*>(first));
    if (bytes % sizeof(Node) != 0u) {
      return {};
    }
    return {first, bytes / sizeof(Node)};
  }
};

}  // namespace consulate::shell

#endif
