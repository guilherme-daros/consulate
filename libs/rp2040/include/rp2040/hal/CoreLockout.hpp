#ifndef CONSULATE_RP2040_HAL_CORELOCKOUT_HPP
#define CONSULATE_RP2040_HAL_CORELOCKOUT_HPP

#include <cstdint>
#include <utility>

#include "rp2040/hal/Multicore.hpp"
#include "rp2040/hal/Nvic.hpp"

// Holds the other core still while this one has the flash off (hal::Flash erase, program, read_unique_id), wherever
// that core is: its FIFO interrupt takes it into a loop in RAM with interrupts masked. pico-sdk calls this
// multicore_lockout.
//
//   hal::CoreLockout<> g_lockout;                            // one object, which both cores use
//
//   Core 1, once:   nvic.attach(multicore.fifo_irq(), on_fifo_irq);
//   Its handler:    while (const auto word = fifo.try_pop()) {
//                     if (!g_lockout.on_word(*word)) { ... a word of yours ... }
//                   }
//                   fifo.clear_status();
//   Core 0:         if (const auto held = g_lockout.hold([&] { return timer.now_us() < deadline; })) {
//                     flash.erase(...);
//                   }                                        // core 1 goes on here
//
// - One core holds and the other is held, always the same way round. Two that hold each other would both stop for good.
// - The held core stops between any two instructions, but not in a stretch with interrupts masked, so a SpinLockGuard
// is
//   never cut in two. Its interrupts wait: keep the hold short (an erase takes about 45 ms per sector).
// - Its DMA channels go on. One that reads flash must be stopped first.
// - The other core cannot read its mailbox meanwhile, so do not push_blocking() to it, from an interrupt handler
// either.
// - CorePark is for sleep: there the other core chooses when it stops, and sleeps too.

namespace rp2040::hal {

namespace core_lockout_detail {

// Written by one core each, so plain loads and stores are enough. A request is an odd number, and the next even one
// ends it.
struct Shared {
  std::uint32_t request = 0u;  // by the core that holds
  std::uint32_t held = 0u;     // by the core that is held: the request it stopped for
};

// In RAM, and nothing it uses may be in flash: std::atomic's functions could be, so these are the compiler's own.
#if defined(__arm__) || defined(__thumb__)
[[gnu::noinline, gnu::section(".time_critical.core_lockout.stay_held")]]
#endif
inline void stay_held(Shared& shared) noexcept {
  for (;;) {
    const auto request = __atomic_load_n(&shared.request, __ATOMIC_ACQUIRE);
    if ((request & 1u) == 0u) {
      return;
    }
    __atomic_store_n(&shared.held, request, __ATOMIC_RELEASE);
    while (__atomic_load_n(&shared.request, __ATOMIC_ACQUIRE) == request) {
    }
  }
}

}  // namespace core_lockout_detail

template <typename Fifo = SioFifo<rp2040::HwAtomicOps>>
class CoreLockout {
 public:
  // The top byte differs from those of FifoDoorbell and CorePark.
  static constexpr std::uint32_t kWord = 0xdc000000u;

  // Lets the other core go when it ends. False in a condition if that core did not stop.
  class [[nodiscard]] Hold {
   public:
    Hold(Hold&& other) noexcept : shared_(std::exchange(other.shared_, nullptr)) {}
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
    Hold& operator=(Hold&&) = delete;
    ~Hold() { release(); }

    [[nodiscard]] explicit operator bool() const noexcept { return shared_ != nullptr; }

    void release() noexcept {
      if (shared_ != nullptr) {
        end_request(*shared_);
        shared_ = nullptr;
      }
    }

   private:
    friend CoreLockout;
    explicit Hold(core_lockout_detail::Shared* shared) noexcept : shared_(shared) {}
    core_lockout_detail::Shared* shared_;
  };

  CoreLockout() noexcept = default;
  explicit CoreLockout(Fifo fifo) noexcept : fifo_(fifo) {}

  CoreLockout(const CoreLockout&) = delete;
  CoreLockout& operator=(const CoreLockout&) = delete;

  // Stops the other core. keep_waiting() is called while it has not answered; once that returns false nothing is held:
  // the other core is not running, does not take its FIFO interrupt, or has interrupts masked. Do not nest holds.
  template <typename KeepWaiting>
  Hold hold(KeepWaiting&& keep_waiting) noexcept {
    const auto request = __atomic_load_n(&shared_.request, __ATOMIC_RELAXED) + 1u;
    __atomic_store_n(&shared_.request, request, __ATOMIC_RELEASE);
    auto sent = false;
    while (__atomic_load_n(&shared_.held, __ATOMIC_ACQUIRE) != request) {
      sent = sent || fifo_.try_push(kWord);
      if (!keep_waiting()) {
        // A word that is taken later finds the request over, and does nothing.
        end_request(shared_);
        return Hold{nullptr};
      }
    }
    return Hold{&shared_};
  }

  // For the core that gets held, from its FIFO interrupt handler. Returns once it may go on; false for a word that is
  // not the lockout's (it is yours).
  bool on_word(std::uint32_t word) noexcept {
    if (word != kWord) {
      return false;
    }
    const auto quiet = ScopedIrqDisable{};  // a handler of higher priority may be in flash
    core_lockout_detail::stay_held(shared_);
    return true;
  }

 private:
  static void end_request(core_lockout_detail::Shared& shared) noexcept {
    __atomic_store_n(&shared.request, __atomic_load_n(&shared.request, __ATOMIC_RELAXED) + 1u, __ATOMIC_RELEASE);
  }

  Fifo fifo_{};
  core_lockout_detail::Shared shared_{};
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_CORELOCKOUT_HPP
