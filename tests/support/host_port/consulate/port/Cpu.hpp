#ifndef CONSULATE_PORT_CPU_HPP
#define CONSULATE_PORT_CPU_HPP

#include <atomic>
#include <cstdio>

// Port for testing consulate::core on its own: there are no interrupts, so masking them only stops the compiler
// reordering. It counts how deep the locks are nested, for the tests of the lock itself.

namespace consulate::port {

struct Cpu {
  using IrqState = int;
  static inline int depth = 0;

  [[nodiscard]] static IrqState mask_irqs() noexcept {
    std::atomic_signal_fence(std::memory_order_seq_cst);
    return depth++;
  }

  static void restore_irqs(IrqState state) noexcept {
    depth = state;
    std::atomic_signal_fence(std::memory_order_seq_cst);
  }

  [[noreturn]] static void halt() noexcept {
    (void)std::fputs("port::Cpu::halt\n", stderr);
    __builtin_trap();
  }
};

}  // namespace consulate::port

#endif
