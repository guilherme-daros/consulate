#ifndef CONSULATE_RP2040_HAL_COREPARK_HPP
#define CONSULATE_RP2040_HAL_COREPARK_HPP

#include <atomic>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/regs/Nvic.hpp"
#include "rp2040/regs/svd/Ppb.hpp"

// Parks the other core in deep sleep on request, over the SIO FIFO, so that one core can sleep or go dormant
// (hal::LowPower) without the other one holding the clocks on or having them changed under it.
//
//   Core 1                              Core 0
//   auto park = CorePark{};             auto park = CorePark{};
//   for (;;) {                          if (park.request([&] { return timer.now_us() < deadline; })) {
//     do_some_work();                     power.run_from_xosc(); ... sleep ... power.restore_clocks();
//     park.poll();  // parks here         park.resume();
//   }                                   }
//
// Core 1 picks the safe point where it parks (never mid-transfer). Each core has its own CorePark object.
//
// poll() reads the FIFO itself: use it on a core that uses the FIFO for nothing else. A core that already drains its
// FIFO (FifoDoorbell) passes the words it does not know to on_word() and calls park_if_requested() at its safe point:
//   bell.on_irq([&](std::uint32_t word) { (void)park.on_word(word); });
// The requesting core must not be draining its own FIFO in an interrupt while it is inside request().
//
// The alternative that needs no cooperation is Multicore::reset_core1() before sleeping and launch_core1() after: core
// 1 then stops wherever it is (a held spinlock stays held) and starts again from the top.

namespace rp2040::hal {

namespace core_park_detail {
struct WaitForEvent {
  void operator()() const noexcept { detail::wait_for_event(); }
};
}  // namespace core_park_detail

template <typename Fifo = SioFifo<mmio::Rp2040AtomicOps>, typename AtomicOps = mmio::Rp2040AtomicOps>
class CorePark {
 public:
  using ScbRegs = regs::Scb<AtomicOps>;

  // Words are tag (8 bits) | kind (8) | sequence (16). The tag differs from FifoDoorbell's.
  static constexpr std::uint32_t kTag = 0xdau;
  enum class Kind : std::uint8_t { Request = 1u, Ack = 2u, Resume = 3u };
  static constexpr std::uint32_t word(Kind kind, std::uint16_t seq) noexcept {
    return (kTag << 24u) | (static_cast<std::uint32_t>(kind) << 16u) | seq;
  }

  CorePark() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : CorePark(Fifo{}, regs::scb()) {}
  CorePark(Fifo fifo, ScbRegs& scb) noexcept : fifo_(fifo), scb_(scb) {}

  CorePark(const CorePark&) = delete;
  CorePark& operator=(const CorePark&) = delete;

  // --- The core that wants to sleep ---

  // Asks the other core to park and waits for it to say it has. keep_waiting() is called while waiting; once it returns
  // false the request is withdrawn and this returns false: the other core keeps running, do not stop its clocks.
  template <typename KeepWaiting>
  [[nodiscard]] bool request(KeepWaiting&& keep_waiting) noexcept {
    const auto seq = ++seq_;
    while (!fifo_.try_push(word(Kind::Request, seq))) {
      if (!keep_waiting()) {
        return false;
      }
    }
    for (;;) {
      while (const auto received = fifo_.try_pop()) {
        if (*received == word(Kind::Ack, seq)) {
          return true;
        }
      }
      if (!keep_waiting()) {
        // It may still take the request later; the resume behind it lets it straight out again.
        fifo_.push_blocking(word(Kind::Resume, seq));
        return false;
      }
    }
  }

  void resume() noexcept { fifo_.push_blocking(word(Kind::Resume, seq_)); }

  // --- The core that gets parked ---

  // Feeds one FIFO word in. Returns false if it was not a park word (it is yours).
  bool on_word(std::uint32_t received) noexcept {
    if ((received >> 24u) != kTag) {
      return false;
    }
    const auto kind = static_cast<Kind>((received >> 16u) & 0xffu);
    if (kind == Kind::Request) {
      seq_ = static_cast<std::uint16_t>(received);
      ack_due_.store(true);
      requested_.store(true);
    } else if (kind == Kind::Resume) {
      requested_.store(false);
    }
    return true;
  }

  [[nodiscard]] bool requested() const noexcept { return requested_.load(); }

  // If a park was asked for: sets SLEEPDEEP (core-local), acknowledges, and sleeps in wfe until resumed.
  template <typename WaitFn = core_park_detail::WaitForEvent>
  void park_if_requested(WaitFn&& wait = {}) noexcept {
    if (!requested()) {
      return;
    }
    constexpr auto kSleepDeep = regs::svd::Ppb<>::Scr::Sleepdeep::shifted_mask;
    const auto saved_scr = scb_.scr.read();
    scb_.scr.write_raw(saved_scr | kSleepDeep);
    while (requested()) {
      if (ack_due_.load()) {
        ack_due_.store(false);
        fifo_.push_blocking(word(Kind::Ack, seq_));
      }
      drain();
      if (requested() && !ack_due_.load()) {
        wait();
      }
    }
    scb_.scr.write_raw(saved_scr);
  }

  // Reads the FIFO and parks if asked. Words that are not park words are dropped.
  template <typename WaitFn = core_park_detail::WaitForEvent>
  void poll(WaitFn&& wait = {}) noexcept {
    drain();
    park_if_requested(wait);
  }

 private:
  void drain() noexcept {
    while (const auto received = fifo_.try_pop()) {
      (void)on_word(*received);
    }
  }

  Fifo fifo_;
  ScbRegs& scb_;
  std::uint16_t seq_ = 0u;
  std::atomic<bool> requested_{false};
  std::atomic<bool> ack_due_{false};
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_COREPARK_HPP
