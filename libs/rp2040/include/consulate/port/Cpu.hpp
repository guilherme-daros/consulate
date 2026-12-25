#ifndef CONSULATE_PORT_CPU_HPP
#define CONSULATE_PORT_CPU_HPP

#include <atomic>
#include <cstdint>

// The RP2040's answer to what consulate::async needs from a CPU (see CpuPort in consulate/async/Async.hpp). Lives at
// this path because that is where consulate::core looks for it. Cortex-M0+ (ARMv6-M): PRIMASK masks every interrupt.

namespace consulate::port {

struct Cpu {
  using IrqState = std::uint32_t;

  [[nodiscard, gnu::always_inline]] static inline IrqState mask_irqs() noexcept {
    auto state = IrqState{0u};
#if defined(__arm__) || defined(__thumb__)
    asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(state)::"memory");
#else
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
    return state;
  }

  [[gnu::always_inline]] static inline void restore_irqs([[maybe_unused]] IrqState state) noexcept {
#if defined(__arm__) || defined(__thumb__)
    asm volatile("msr primask, %0" ::"r"(state) : "memory");
#else
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
  }

  [[noreturn]] static inline void halt() noexcept {
#if defined(__arm__) || defined(__thumb__)
    while (true) {
      asm volatile("bkpt #0");
    }
#else
    __builtin_trap();
#endif
  }
};

}  // namespace consulate::port

#endif
