#ifndef CONSULATE_RP2040_HAL_I2S_STREAM_HPP
#define CONSULATE_RP2040_HAL_I2S_STREAM_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/regs/svd/Dma.hpp"

// The DMA side of I2s.hpp: a chained pair of channels for one direction, and the bookkeeping of finished halves.

namespace rp2040::hal::i2s_detail {

// What one direction streams between: its two buffers and a PIO FIFO.
struct StreamSetup {
  std::array<std::uint32_t*, 2> buffers;
  std::size_t words;
  unsigned ring_bits;
  std::uintptr_t fifo;
  DmaDreq dreq;
  bool to_fifo;
};

struct FinishedHalf {
  unsigned half;
  bool skipped;  // a whole block went by unnoticed
};

// Channels FirstChannel and FirstChannel+1, one per buffer, each starting the other when done.
template <unsigned FirstChannel, typename AtomicOps>
class DmaPair {
 public:
  DmaPair() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  = default;

  explicit DmaPair(regs::svd::Dma<AtomicOps>& dma) noexcept : first_(dma), second_(dma) {}

  // Sets up the pair without starting it.
  void arm(const StreamSetup& setup) noexcept {
    arm_channel(first_, FirstChannel + 1u, setup.buffers[0], setup);
    arm_channel(second_, FirstChannel, setup.buffers[1], setup);
  }

  void enable_events(unsigned irq_line) noexcept {
    enable_event(first_, irq_line);
    enable_event(second_, irq_line);
  }

  void trigger() noexcept { first_.trigger(); }

  // Both channels are disabled before either is aborted, so neither can restart the other (and interrupts are masked
  // first: aborting can raise a spurious completion, RP2040-E13).
  void halt() noexcept {
    first_.template set_irq_enabled<0>(false);
    first_.template set_irq_enabled<1>(false);
    second_.template set_irq_enabled<0>(false);
    second_.template set_irq_enabled<1>(false);
    first_.disable();
    second_.disable();
    first_.abort();
    second_.abort();
    first_.template clear_irq<0>();
    first_.template clear_irq<1>();
    second_.template clear_irq<0>();
    second_.template clear_irq<1>();
  }

  // Clears the pair's interrupts on that line and says which half is usable, if any had finished.
  [[nodiscard]] std::optional<FinishedHalf> take_finished(unsigned irq_line) noexcept {
    const auto done0 = irq_pending(first_, irq_line);
    const auto done1 = irq_pending(second_, irq_line);
    if (!done0 && !done1) {
      return std::nullopt;
    }
    if (done0) {
      clear_irq(first_, irq_line);
    }
    if (done1) {
      clear_irq(second_, irq_line);
    }
    return FinishedHalf{.half = usable_half(done0, done1), .skipped = done0 && done1};
  }

 private:
  template <typename Chan>
  static void arm_channel(Chan& channel, unsigned other, std::uint32_t* buffer, const StreamSetup& setup) noexcept {
    auto cfg = DmaConfig{};
    cfg.chain_to = other;
    cfg.ring_bits = setup.ring_bits;
    cfg.ring_write = !setup.to_fifo;
    cfg.incr_read = setup.to_fifo;
    cfg.incr_write = !setup.to_fifo;
    cfg.dreq = setup.dreq;
    const auto memory = reinterpret_cast<std::uintptr_t>(buffer);
    channel.set_read_addr(setup.to_fifo ? memory : setup.fifo);
    channel.set_write_addr(setup.to_fifo ? setup.fifo : memory);
    channel.set_transfer_count(static_cast<std::uint32_t>(setup.words));
    channel.clear_dreq_counter();  // the FIFOs have just been emptied; forget requests from before
    channel.configure(cfg);
  }

  template <typename Chan>
  static void enable_event(Chan& channel, unsigned irq_line) noexcept {
    if (irq_line == 0u) {
      channel.template clear_irq<0>();
      channel.template set_irq_enabled<0>(true);
    } else {
      channel.template clear_irq<1>();
      channel.template set_irq_enabled<1>(true);
    }
  }

  template <typename Chan>
  [[nodiscard]] static bool irq_pending(const Chan& channel, unsigned irq_line) noexcept {
    return irq_line == 0u ? channel.template irq_pending<0>() : channel.template irq_pending<1>();
  }

  template <typename Chan>
  static void clear_irq(Chan& channel, unsigned irq_line) noexcept {
    irq_line == 0u ? channel.template clear_irq<0>() : channel.template clear_irq<1>();
  }

  // Both done means a whole block went by unnoticed; the usable one is the one not being transferred now.
  [[nodiscard]] unsigned usable_half(bool done0, bool done1) const noexcept {
    if (done0 && done1) {
      return first_.is_busy() ? 1u : 0u;
    }
    return done1 ? 1u : 0u;
  }

  DmaChannel<FirstChannel, AtomicOps> first_{};
  DmaChannel<FirstChannel + 1u, AtomicOps> second_{};
};

// Hands each finished half to the program once, and counts those it did not handle in time.
class HalfTracker {
 public:
  void reset() noexcept {
    held_ = false;
    pending_.reset();
    missed_ = 0u;
  }

  // From the interrupt handler.
  void finish(const FinishedHalf& finished) noexcept {
    if (finished.skipped || pending_.has_value() || held_) {
      missed_ = missed_ + 1u;
    }
    pending_ = finished.half;
  }

  // Call with interrupts disabled.
  [[nodiscard]] std::optional<unsigned> take() noexcept {
    if (!pending_) {
      return std::nullopt;
    }
    const auto half = *pending_;
    pending_.reset();
    held_ = true;
    return half;
  }

  void release() noexcept { held_ = false; }
  [[nodiscard]] std::uint32_t missed() const noexcept { return missed_; }

 private:
  std::optional<unsigned> pending_{};  // finished half not yet taken
  bool held_ = false;                  // taken and not yet released
  volatile std::uint32_t missed_ = 0u;
};

}  // namespace rp2040::hal::i2s_detail

#endif
