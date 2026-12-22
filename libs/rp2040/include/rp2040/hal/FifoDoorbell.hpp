#ifndef CONSULATE_RP2040_HAL_FIFODOORBELL_HPP
#define CONSULATE_RP2040_HAL_FIFODOORBELL_HPP

#include <concepts>
#include <cstdint>
#include <optional>

#include "consulate/async/Signals.hpp"
#include "rp2040/hal/Multicore.hpp"

namespace rp2040::hal {

// Cross-core wake-up for consulate::async, built on the SIO mailbox FIFO.
//
// An executor only runs the tasks of its own core, and its queue is guarded by a core-local PRIMASK lock, so a task
// can never be woken directly from the other core. The doorbell is the sanctioned path: core A pushes a doorbell word
// into core B's FIFO; core B's SIO_IRQ_PROCx handler pops it and sets bits in a core-local EventFlags, which wakes the
// waiting task through the normal single-core path (and also ends B's `wfi`).
//
//   Core 0                                        Core 1
//   queue.try_push(job);                          co_await bell.wait(kJobReady);   // sleeps in wfi
//   bell.ring(kJobReady);  --- SIO FIFO --->      on_irq(): sets kJobReady, wakes the task
//
// The doorbell carries only "something happened" bits (up to 24 bell bits per word). Payload data belongs in a
// lock-free single-producer/single-consumer queue (sync::RingBuffer) or behind a hardware SpinLock, written *before*
// the ring: the FIFO write is the release, the interrupt the acquire.
//
// Each core owns one FifoDoorbell and calls on_irq() from its own SIO_IRQ_PROCx handler (the NVIC is core-local, so
// each core enables its own line). Words that are not doorbells (anything whose top byte is not kTag) are passed to the
// optional fallback handler, so other FIFO users, such as the Multicore demo's tagged words, can share the mailbox.
template <typename Fifo>
class FifoDoorbell {
 public:
  // Top byte of a doorbell word. Pick other tags for your own FIFO traffic.
  static constexpr std::uint32_t kTag = 0xdbu;
  static constexpr std::uint32_t kMaxBellMask = 0x00ffffffu;  // 24 bells per word

  static constexpr std::uint32_t bell(unsigned index) noexcept { return std::uint32_t{1} << index; }

  explicit FifoDoorbell(Fifo fifo = Fifo{}) noexcept : fifo_(fifo) {}

  FifoDoorbell(const FifoDoorbell&) = delete;
  FifoDoorbell& operator=(const FifoDoorbell&) = delete;

  // Wakes the *other* core's waiter(s) on `bells`. Returns false if its mailbox is full; the 8-deep FIFO only fills
  // when the other core stops servicing its interrupt, and nothing was sent.
  [[nodiscard]] bool try_ring(std::uint32_t bells) noexcept { return fifo_.try_push(pack(bells)); }

  // Same, but spins until there is room. Safe whenever the other core has its FIFO interrupt enabled.
  void ring(std::uint32_t bells) noexcept { fifo_.push_blocking(pack(bells)); }

  // Resumes with the subset of `bells` that rang. Returns at once if any are already pending.
  [[nodiscard]] auto wait(std::uint32_t bells) noexcept { return flags_.wait(bells & kMaxBellMask); }

  // Claims (and clears) pending bells without waiting.
  [[nodiscard]] std::uint32_t try_take(std::uint32_t bells) noexcept { return flags_.try_wait(bells & kMaxBellMask); }

  [[nodiscard]] std::uint32_t pending() const noexcept { return flags_.pending(); }

  // Takes one word that was popped from this core's mailbox: a doorbell word rings the local flags and returns true,
  // anything else is left to the caller. For code that reads the FIFO itself, e.g. CorePark::request().
  bool on_word(std::uint32_t word) noexcept {
    if ((word >> 24u) != kTag) {
      return false;
    }
    flags_.set(word & kMaxBellMask);
    return true;
  }

  // Call from this core's SIO_IRQ_PROCx handler. Drains the whole mailbox (the interrupt is level-sensitive on
  // non-empty), rings the local flags, and hands every other word to `other(word)`.
  template <typename Fn>
    requires std::invocable<Fn&, std::uint32_t>
  void on_irq(Fn&& other) noexcept {
    while (const std::optional<std::uint32_t> word = fifo_.try_pop()) {
      if (!on_word(*word)) {
        other(*word);
      }
    }
    fifo_.clear_status();
  }

  void on_irq() noexcept {
    on_irq([](std::uint32_t) {});
  }

 private:
  static constexpr std::uint32_t pack(std::uint32_t bells) noexcept { return (kTag << 24u) | (bells & kMaxBellMask); }

  Fifo fifo_;
  consulate::async::EventFlags<std::uint32_t> flags_{};
};

// The doorbell over the real SIO mailbox.
using SioDoorbell = FifoDoorbell<SioFifo<mmio::Rp2040AtomicOps>>;

}  // namespace rp2040::hal

#endif
