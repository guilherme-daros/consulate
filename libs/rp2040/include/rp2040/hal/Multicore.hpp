#ifndef CONSULATE_RP2040_HAL_MULTICORE_HPP
#define CONSULATE_RP2040_HAL_MULTICORE_HPP

#include <array>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/SpinLock.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Psm.hpp"
#include "rp2040/regs/svd/Scb.hpp"
#include "rp2040/regs/svd/Sio.hpp"

// RP2040 dual-core support: SIO inter-core FIFO + Core 1 launch (RP2040 datasheet section 2.8.2).
//
// Hardware behavior:
//   - Each core owns one 8-entry x 32-bit mailbox FIFO. `FIFO_WR` pushes into the *other* core's FIFO and
//     `FIFO_RD` pops from this core's own FIFO.
//   - `FIFO_ST`: VLD (bit 0, RX non-empty), RDY (bit 1, TX has space), WOF (bit 2, sticky TX overflow),
//     ROE (bit 3, sticky RX underflow). Writing any value to `FIFO_ST` clears WOF/ROE.
//   - The FIFO IRQ (`SIO_IRQ_PROC0` / `SIO_IRQ_PROC1`) is level-sensitive on VLD | WOF | ROE and is *core-local*:
//     the NVIC lives in each core's private PPB, so an IRQ must be enabled by the core that wants to receive it.
//   - Core 1 boots from the Bootrom into a wait loop; `launch_core1()` resets it through `PSM.FRCE_OFF.PROC1` and
//     drives the 6-word echo-verified handshake `{0, 0, 1, VTOR, SP, entry}`.
//
// Safety:
//   - `SIO` lives on the single-cycle IO bus (0xd0000000), never an APB atomic alias target; FIFO registers stay on
//     `mmio::access::{Fifo, WO, RO}`. Only `PSM` (APB) uses set/clear aliases.
//   - Everything is zero-heap and works under `-nostdlib -fno-exceptions`; host tests drive it via
//     `mmio::MemoryOps` and a scripted fake FIFO.

namespace rp2040::hal {

inline constexpr std::size_t kSioFifoDepth = 8u;
inline constexpr std::size_t kCore1HandshakeWords = 6u;
inline constexpr std::size_t kMinCore1StackWords = 64u;
inline constexpr std::uint32_t kPsmProc1Mask = std::uint32_t{1} << 16u;
inline constexpr unsigned kDefaultCore1HandshakeAttempts = 64u;

// Core 1 entry point. It must never return (loop forever or sleep in `wfi`): Core 1 starts with no return address.
using Core1Entry = void (*)();

enum class Core1LaunchError : std::uint8_t {
  NullEntry,        // entry == nullptr
  InvalidStack,     // stack is empty, smaller than kMinCore1StackWords, or its top is not 8-byte aligned (AAPCS)
  HandshakeFailed,  // Core 1 never echoed the expected sequence within the retry budget
};

namespace detail {

inline void send_event() noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("dsb\n sev" ::: "memory");  // so that the core that wakes sees what was stored before
#endif
}

inline void wait_for_event() noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("wfe" ::: "memory");
#endif
}

inline void relax() noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("nop");
#endif
}

// Minimal FIFO surface required by the Core 1 handshake, so host tests can script Core 1's replies.
template <typename FifoT>
concept CoreFifo = requires(FifoT& fifo, std::uint32_t word) {
  fifo.push_blocking(word);
  { fifo.pop_blocking() } -> std::same_as<std::uint32_t>;
  fifo.drain();
};

}  // namespace detail

// Core-to-core mailbox FIFO. Same API on both cores: push goes to the other core, pop reads this core's mailbox.
template <typename AtomicOps = rp2040::HwAtomicOps>
class SioFifo {
 public:
  using SioRegs = regs::svd::Sio<AtomicOps>;
  using Status = typename SioRegs::FifoSt;

  constexpr SioFifo() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : sio_(regs::svd::sio()) {}

  constexpr explicit SioFifo(SioRegs& sio_regs) noexcept : sio_(sio_regs) {}

  // TX FIFO (towards the other core) has at least one free slot.
  [[nodiscard]] bool can_push() const noexcept { return sio_.fifo_st.template read<typename Status::Rdy>(); }

  // RX FIFO (from the other core) holds at least one word.
  [[nodiscard]] bool can_pop() const noexcept { return sio_.fifo_st.template read<typename Status::Vld>(); }

  // Sticky: a push was attempted while the TX FIFO was full (the word was dropped).
  [[nodiscard]] bool overflowed() const noexcept { return sio_.fifo_st.template read<typename Status::Wof>(); }

  // Sticky: a pop was attempted while the RX FIFO was empty (returned garbage).
  [[nodiscard]] bool underflowed() const noexcept { return sio_.fifo_st.template read<typename Status::Roe>(); }

  // Any write clears WOF and ROE.
  void clear_status() const noexcept { sio_.fifo_st.write_raw(0u); }

  [[nodiscard]] bool try_push(std::uint32_t word) const noexcept {
    if (!can_push()) {
      return false;
    }
    sio_.fifo_wr.write_raw(word);
    detail::send_event();  // wake the other core if it sleeps in WFE waiting for data
    return true;
  }

  [[nodiscard]] std::optional<std::uint32_t> try_pop() const noexcept {
    if (!can_pop()) {
      return std::nullopt;
    }
    return sio_.fifo_rd.read();
  }

  // `on_wait` runs on every spin iteration (e.g. to feed a watchdog).
  template <typename WaitFn>
  void push_blocking(std::uint32_t word, WaitFn&& on_wait) const noexcept {
    while (!can_push()) {
      on_wait();
    }
    sio_.fifo_wr.write_raw(word);
    detail::send_event();
  }

  void push_blocking(std::uint32_t word) const noexcept {
    push_blocking(word, [] {
      detail::relax();
    });
  }

  template <typename WaitFn>
  [[nodiscard]] std::uint32_t pop_blocking(WaitFn&& on_wait) const noexcept {
    while (!can_pop()) {
      on_wait();
    }
    return sio_.fifo_rd.read();
  }

  [[nodiscard]] std::uint32_t pop_blocking() const noexcept {
    return pop_blocking([] {
      detail::wait_for_event();
    });
  }

  // Discards queued RX words. Bounded by the hardware depth so a continuously refilling peer cannot stall the caller.
  // Returns the number of words discarded.
  std::size_t drain() const noexcept {
    std::size_t drained = 0u;
    while (drained < kSioFifoDepth && can_pop()) {
      (void)sio_.fifo_rd.read();
      ++drained;
    }
    return drained;
  }

  // Core-local NVIC line that fires on this core's FIFO status.
  [[nodiscard]] static constexpr Irq irq_for_core(unsigned core) noexcept {
    return core == 0u ? Irq::SioProc0 : Irq::SioProc1;
  }

 private:
  SioRegs& sio_;
};

// Raw 6-word Core 1 handshake (datasheet 2.8.2). Any mismatching echo restarts the sequence from word 0.
// Returns false when `max_attempts` mismatches occur before the sequence completes.
template <detail::CoreFifo FifoT>
[[nodiscard]] bool core1_handshake(FifoT& fifo, std::uint32_t vector_table, std::uint32_t stack_pointer,
                                   std::uint32_t entry_address,
                                   unsigned max_attempts = kDefaultCore1HandshakeAttempts) noexcept {
  const auto sequence =
      std::array<std::uint32_t, kCore1HandshakeWords>{0u, 0u, 1u, vector_table, stack_pointer, entry_address};
  auto index = std::size_t{0u};
  auto mismatches = 0u;
  while (index < sequence.size()) {
    const auto command = sequence[index];
    if (command == 0u) {
      // Core 1 must see an empty mailbox before a 0, and may be asleep in WFE waiting for FIFO space.
      fifo.drain();
      detail::send_event();
    }
    fifo.push_blocking(command);
    const auto response = fifo.pop_blocking();
    if (response == command) {
      ++index;
    } else {
      index = 0u;
      if (++mismatches >= max_attempts) {
        return false;
      }
    }
  }
  return true;
}

// Statically allocated, 8-byte aligned Core 1 stack: `static Core1Stack<512> stack; mc.launch_core1(main1, stack);`
template <std::size_t Words>
  requires(Words >= kMinCore1StackWords)
struct alignas(8) Core1Stack {
  std::array<std::uint32_t, Words> words{};

  [[nodiscard]] constexpr std::span<std::uint32_t> span() noexcept { return words; }
  constexpr operator std::span<std::uint32_t>() noexcept { return words; }
};

template <typename AtomicOps = rp2040::HwAtomicOps>
class Multicore {
 public:
  using SioRegs = regs::svd::Sio<AtomicOps>;
  using PsmRegs = regs::svd::Psm<AtomicOps>;
  using ScbRegs = regs::svd::Scb<AtomicOps>;
  using NvicRegs = regs::svd::Nvic<AtomicOps>;

  constexpr Multicore() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : sio_(regs::svd::sio()), psm_(regs::svd::psm()), scb_(regs::svd::scb()), nvic_(regs::svd::nvic()) {}

  constexpr Multicore(SioRegs& sio, PsmRegs& psm, ScbRegs& scb, NvicRegs& nvic) noexcept
      : sio_(sio), psm_(psm), scb_(scb), nvic_(nvic) {}

  // SIO.CPUID: 0 on Core 0, 1 on Core 1.
  [[nodiscard]] unsigned core_num() const noexcept { return sio_.cpuid.read(); }

  [[nodiscard]] SioFifo<AtomicOps> fifo() const noexcept { return SioFifo<AtomicOps>{sio_}; }

  // NVIC line for the calling core's FIFO status.
  [[nodiscard]] Irq fifo_irq() const noexcept { return SioFifo<AtomicOps>::irq_for_core(core_num()); }

  // Hard-resets Core 1 via PSM.FRCE_OFF and releases it into the Bootrom wait loop. The read-back after the set
  // confirms the reset reached the PSM and fences posted APB writes. Core 1 then drains its mailbox and pushes a 0.
  // Call from Core 0. A spinlock that Core 1 held stays locked, except the one for pin claims, which is freed here:
  // this core cannot be holding it, as it is only held with interrupts off.
  void reset_core1() const noexcept {
    psm_.frce_off.set_mask(kPsmProc1Mask);
    while ((psm_.frce_off.read() & kPsmProc1Mask) == 0u) {
      detail::relax();
    }
    SpinLock<kPinClaimLockId, AtomicOps>{sio_}.unlock();
    psm_.frce_off.clear_mask(kPsmProc1Mask);
  }

  // Resets Core 1 and starts `entry` on `stack` using the calling core's current vector table (SCB.VTOR).
  // Call from Core 0. Core 1 shares RAM and the vector table, but has its own NVIC/SysTick/PRIMASK: enable any
  // interrupt Core 1 should take (e.g. SIO_IRQ_PROC1) from Core 1 itself.
  [[nodiscard]] std::expected<void, Core1LaunchError> launch_core1(Core1Entry entry,
                                                                   std::span<std::uint32_t> stack) const noexcept {
    return launch_core1(entry, stack, scb_.vtor.read());
  }

  [[nodiscard]] std::expected<void, Core1LaunchError> launch_core1(Core1Entry entry, std::span<std::uint32_t> stack,
                                                                   std::uint32_t vector_table) const noexcept {
    auto fifo_port = fifo();
    return launch_core1(entry, stack, vector_table, fifo_port);
  }

  // Same as above over a caller-supplied FIFO transport (host tests substitute a scripted Core 1).
  template <detail::CoreFifo FifoT>
  [[nodiscard]] std::expected<void, Core1LaunchError> launch_core1(Core1Entry entry, std::span<std::uint32_t> stack,
                                                                   std::uint32_t vector_table,
                                                                   FifoT& fifo_port) const noexcept {
    if (entry == nullptr) {
      return std::unexpected(Core1LaunchError::NullEntry);
    }
    if (stack.size() < kMinCore1StackWords) {
      return std::unexpected(Core1LaunchError::InvalidStack);
    }
    const auto stack_top = reinterpret_cast<std::uintptr_t>(stack.data() + stack.size());
    if ((stack_top & 0x7u) != 0u) {
      return std::unexpected(Core1LaunchError::InvalidStack);
    }

    // The handshake owns this core's FIFO: suppress its IRQ so a user ISR cannot steal handshake words.
    auto nvic = Nvic<AtomicOps>{nvic_};
    const auto irq = fifo_irq();
    const auto irq_was_enabled = nvic.is_enabled(irq);
    nvic.disable(irq);

    reset_core1();
    const auto ok = core1_handshake(fifo_port, vector_table, static_cast<std::uint32_t>(stack_top),
                                    static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(entry)));

    if (irq_was_enabled) {
      nvic.enable(irq);
    }
    if (!ok) {
      return std::unexpected(Core1LaunchError::HandshakeFailed);
    }
    return {};
  }

 private:
  SioRegs& sio_;
  PsmRegs& psm_;
  ScbRegs& scb_;
  NvicRegs& nvic_;
};

}  // namespace rp2040::hal

#endif
