#ifndef CONSULATE_RP2040_HAL_COREPARK_HPP
#define CONSULATE_RP2040_HAL_COREPARK_HPP

#include <atomic>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Ppb.hpp"
#include "rp2040/regs/svd/Scb.hpp"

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
// Parked core: poll() reads the FIFO itself and drops words that are not park words, so use it only on a core that uses
// the FIFO for nothing else. A core that drains its FIFO in an interrupt (FifoDoorbell) must not call poll(): it passes
// the words it does not know to on_word() there, and calls park_if_requested(), which never touches the FIFO, at its
// safe point (in thread mode, with that interrupt enabled):
//   bell.on_irq([&](std::uint32_t word) { (void)park.on_word(word); });
//   park.park_if_requested();
// Requesting core: it must not be draining its own FIFO in an interrupt while inside request(), or the handler can take
// the acknowledgement and request() gives up. Words that arrive meanwhile are handed to request()'s second argument;
// with a FifoDoorbell:
//   nvic.disable(multicore.fifo_irq());
//   const bool parked = park.request(keep_waiting, [&](std::uint32_t word) { (void)bell.on_word(word); });
//   nvic.enable(multicore.fifo_irq());  // before sleeping, so a ring from the parked core's interrupts gets through
//   ... if parked: sleep, then park.resume() ...
// A ring caught this way only marks its task ready: the task runs at the executor's next poll, which is after the sleep
// if you sleep straight away. Poll first, or check the executor's ready_tasks() and bell.pending() (a ring nobody is
// waiting for yet), if it must not wait.
//
// The alternative that needs no cooperation is Multicore::reset_core1() before sleeping and launch_core1() after: core
// 1 then stops wherever it is (a held spinlock stays held) and starts again from the top.

namespace rp2040::hal {

namespace core_park_detail {
struct WaitForEvent {
  void operator()() const noexcept { detail::wait_for_event(); }
};
struct DropWord {
  void operator()(std::uint32_t) const noexcept {}
};
}  // namespace core_park_detail

template <typename Fifo = SioFifo<rp2040::HwAtomicOps>, typename AtomicOps = rp2040::HwAtomicOps>
class CorePark {
 public:
  using ScbRegs = regs::svd::Scb<AtomicOps>;

  // Words are tag (8 bits) | kind (8) | sequence (16). The tag differs from FifoDoorbell's.
  static constexpr std::uint32_t kTag = 0xdau;
  enum class Kind : std::uint8_t { Request = 1u, Ack = 2u, Resume = 3u };
  static constexpr std::uint32_t word(Kind kind, std::uint16_t seq) noexcept {
    return (kTag << 24u) | (static_cast<std::uint32_t>(kind) << 16u) | seq;
  }

  CorePark() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : CorePark(Fifo{}, regs::svd::scb()) {}
  CorePark(Fifo fifo, ScbRegs& scb) noexcept : fifo_(fifo), scb_(scb) {}

  CorePark(const CorePark&) = delete;
  CorePark& operator=(const CorePark&) = delete;

  // --- The core that wants to sleep ---

  // Asks the other core to park and waits for it to say it has. keep_waiting() is called while waiting; once it returns
  // false the request is withdrawn and this returns false: the other core keeps running, do not stop its clocks. Every
  // other word popped meanwhile goes to other(word); without it they are lost.
  template <typename KeepWaiting, typename Other = core_park_detail::DropWord>
  [[nodiscard]] bool request(KeepWaiting&& keep_waiting, Other&& other = {}) noexcept {
    while (!flush_withdrawal()) {
      if (!keep_waiting()) {
        return false;
      }
    }
    const auto seq = static_cast<std::uint16_t>(seq_.load() + 1u);
    seq_.store(seq);
    while (!fifo_.try_push(word(Kind::Request, seq))) {
      if (!keep_waiting()) {
        return false;
      }
    }
    for (;;) {
      if (pop_until_ack(seq, other)) {
        return true;
      }
      if (!keep_waiting()) {
        // It may still take the request later; the resume behind it lets it straight out again.
        withdrawal_ = word(Kind::Resume, seq);
        (void)flush_withdrawal();
        return false;
      }
    }
  }

  // Never blocks. False while a withdrawal is still waiting for room: that happens only if the other core stopped
  // reading a full mailbox. request() sends it first; call this yourself if no further request is coming, or that core
  // stays parked when it gets round to the old one.
  bool flush_withdrawal() noexcept {
    if (withdrawal_ != 0u && fifo_.try_push(withdrawal_)) {
      withdrawal_ = 0u;
    }
    return withdrawal_ == 0u;
  }

  void resume() noexcept { fifo_.push_blocking(word(Kind::Resume, seq_.load())); }

  // --- The core that gets parked ---

  // Feeds one FIFO word in. Returns false if it was not a park word (it is yours).
  bool on_word(std::uint32_t received) noexcept {
    if ((received >> 24u) != kTag) {
      return false;
    }
    const auto kind = static_cast<Kind>((received >> 16u) & 0xffu);
    if (kind == Kind::Request) {
      seq_.store(static_cast<std::uint16_t>(received));
      ack_due_.store(true);
      requested_.store(true);
    } else if (kind == Kind::Resume) {
      requested_.store(false);
    }
    return true;
  }

  [[nodiscard]] bool requested() const noexcept { return requested_.load(); }

  // If a park was asked for: sets SLEEPDEEP (core-local), acknowledges, and sleeps in wfe until resumed. Does not read
  // the FIFO: the Resume has to reach on_word() from an interrupt handler. Without one, use poll().
  template <typename WaitFn = core_park_detail::WaitForEvent>
  void park_if_requested(WaitFn&& wait = {}) noexcept {
    park([] {}, wait);
  }

  // Reads the FIFO and parks if asked, reading it while parked too. Words that are not park words are dropped.
  template <typename WaitFn = core_park_detail::WaitForEvent>
  void poll(WaitFn&& wait = {}) noexcept {
    drain();
    park(
        [this] {
          drain();
        },
        wait);
  }

 private:
  // Empties the mailbox, or stops at the answer to request `seq` and returns true.
  template <typename Other>
  [[nodiscard]] bool pop_until_ack(std::uint16_t seq, Other& other) noexcept {
    while (const auto received = fifo_.try_pop()) {
      if (*received == word(Kind::Ack, seq)) {
        return true;
      }
      if ((*received >> 24u) != kTag) {
        other(*received);
      }
    }
    return false;
  }

  template <typename FeedFn, typename WaitFn>
  void park(FeedFn&& feed, WaitFn& wait) noexcept {
    if (!requested()) {
      return;
    }
    constexpr auto kSleepDeep = regs::svd::Ppb<AtomicOps>::Scr::Sleepdeep::shifted_mask;
    const auto saved_scr = scb_.scr.read();
    scb_.scr.write_raw(saved_scr | kSleepDeep);
    while (requested()) {
      if (ack_due_.load()) {
        ack_due_.store(false);
        fifo_.push_blocking(word(Kind::Ack, seq_.load()));
      }
      feed();
      if (requested() && !ack_due_.load()) {
        wait();
      }
    }
    scb_.scr.write_raw(saved_scr);
  }

  void drain() noexcept {
    while (const auto received = fifo_.try_pop()) {
      (void)on_word(*received);
    }
  }

  Fifo fifo_;
  ScbRegs& scb_;
  std::atomic<std::uint16_t> seq_{0u};
  std::uint32_t withdrawal_ = 0u;
  std::atomic<bool> requested_{false};
  std::atomic<bool> ack_due_{false};
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_COREPARK_HPP
