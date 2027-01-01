#ifndef CONSULATE_RP2040_HAL_I2S_HPP
#define CONSULATE_RP2040_HAL_I2S_HPP

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Pio.hpp"
#include "rp2040/pio/i2s.pio.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

// Stereo I2S audio, this chip as the bus master, on one PIO state machine and two or four DMA channels.
//
//   using Audio = rp2040::hal::I2s<0, 0, /*dout*/ 20, /*din*/ 21, /*bclk*/ 2>;  // LRCLK is BCLK + 1
//   static auto buffers = rp2040::hal::I2sBuffers<256>{};
//   auto audio = Audio{};                  // PIO0 and DMA must be out of reset
//   audio.init({.sample_rate = 48'000});
//   audio.start(buffers);                  // and call audio.handle_irq() from the DMA_IRQ_0 handler
//   while (true) {
//     if (auto block = audio.take()) {
//       process(block->in, block->out);    // within one block time
//       audio.release();
//     }
//   }
//
// Each direction streams round two buffers by DMA alone: one channel per buffer, chained to each other, each with its
// address wrapping on its own buffer. A late interrupt therefore repeats or drops audio but never writes elsewhere.
//
// Frames: with 16 bits, one word per frame, left in the upper half and right in the lower. With 24 bits, two words per
// frame (left then right), each sample in the upper 24 bits of its 32-bit slot.

namespace rp2040::hal {

enum class I2sDirection : std::uint8_t { Duplex, Transmit, Receive };

struct I2sConfig {
  std::uint32_t sample_rate = 48'000u;
  std::uint8_t bits = 16u;  // 16 or 24
  I2sDirection direction = I2sDirection::Duplex;
  std::uint32_t sys_hz = 125'000'000u;
  unsigned irq_line = 0u;  // which DMA interrupt (0 or 1) reports finished blocks
};

// One DMA buffer. Its size is its alignment, which is what lets the DMA address wrap on it.
template <std::size_t Words>
struct alignas(Words * 4u) I2sBlock {
  static_assert(std::has_single_bit(Words) && Words >= 8u && Words * 4u <= (1u << kDmaMaxRingBits),
                "An I2S block is a power of two from 8 to 8192 words");
  std::array<std::uint32_t, Words> words{};
};

template <std::size_t Words>
struct I2sBuffers {
  std::array<I2sBlock<Words>, 2> tx{};
  std::array<I2sBlock<Words>, 2> rx{};
};

// The half of the buffers the DMA has finished with: `in` holds what arrived, `out` is to be refilled. `in` is empty
// when only transmitting, `out` when only receiving.
struct I2sHalf {
  std::span<const std::uint32_t> in;
  std::span<std::uint32_t> out;
};

// State machine dividers (CLKDIV as 24.8 fixed point). The master clock's divider is worked out first and the data's is
// a whole multiple of it, so MCLK stays exactly 256 times the sample rate.
struct I2sClocks {
  std::uint32_t data_q8 = 0u;
  std::uint32_t mclk_q8 = 0u;
  std::uint32_t actual_rate = 0u;
};

[[nodiscard]] constexpr std::optional<I2sClocks> i2s_clocks(std::uint32_t sys_hz, std::uint32_t sample_rate,
                                                            std::uint8_t bits) noexcept {
  if (sample_rate == 0u || (bits != 16u && bits != 24u)) {
    return std::nullopt;
  }
  const auto slot = bits == 16u ? 16u : 32u;
  const auto mclk_sm_hz = std::uint64_t{sample_rate} * 512u;  // two cycles per MCLK period
  const auto data_cycles = std::uint64_t{slot} * 2u * 4u;     // two slots of `slot` bits, 4 cycles per bit
  const auto ratio = 512u / data_cycles;                      // 4 with 16-bit slots, 2 with 32-bit
  const auto mclk_q8 = (std::uint64_t{sys_hz} * 256u + mclk_sm_hz / 2u) / mclk_sm_hz;
  const auto data_q8 = mclk_q8 * ratio;
  if (mclk_q8 < 256u || data_q8 > 0xffffffu) {
    return std::nullopt;
  }
  const auto rate = (std::uint64_t{sys_hz} * 256u + data_q8 * data_cycles / 2u) / (data_q8 * data_cycles);
  return I2sClocks{.data_q8 = static_cast<std::uint32_t>(data_q8),
                   .mclk_q8 = static_cast<std::uint32_t>(mclk_q8),
                   .actual_rate = static_cast<std::uint32_t>(rate)};
}

namespace i2s_detail {

// The programs are written for 16-bit slots; 32-bit slots only need another bit count in every `set x`.
template <std::size_t N>
[[nodiscard]] constexpr std::array<std::uint16_t, N> with_slot_bits(const std::array<std::uint16_t, N>& code,
                                                                    unsigned slot) noexcept {
  auto out = code;
  for (auto& word : out) {
    if ((word & 0xe0e0u) == 0xe020u) {  // SET X, whatever its side-set and value
      word = static_cast<std::uint16_t>((word & ~0x1fu) | (slot - 2u));
    }
  }
  return out;
}

struct Program {
  const PioProgram* source;  // all but its instructions
  std::uint8_t entry;
  std::array<std::uint16_t, 16> instructions{};
};

template <std::size_t N>
[[nodiscard]] constexpr Program make_program(const PioProgram& source, unsigned entry,
                                             const std::array<std::uint16_t, N>& code, unsigned slot) noexcept {
  auto program = Program{.source = &source, .entry = static_cast<std::uint8_t>(entry)};
  const auto sized = with_slot_bits(code, slot);
  for (auto i = std::size_t{0}; i < N; ++i) {
    program.instructions[i] = sized[i];
  }
  return program;
}

[[nodiscard]] constexpr Program select_program(I2sDirection direction, unsigned slot) noexcept {
  switch (direction) {
    case I2sDirection::Transmit:
      return make_program(pio_programs::kI2sTx, pio_programs::i2s_tx::kEntryPoint, pio_programs::kI2sTxInstructions,
                          slot);
    case I2sDirection::Receive:
      return make_program(pio_programs::kI2sRx, pio_programs::i2s_rx::kEntryPoint, pio_programs::kI2sRxInstructions,
                          slot);
    default:
      return make_program(pio_programs::kI2sDuplex, pio_programs::i2s_duplex::kEntryPoint,
                          pio_programs::kI2sDuplexInstructions, slot);
  }
}

}  // namespace i2s_detail

// DoutPin is data to the codec, DinPin data from it. BCLK is BclkPin and LRCLK the pin after it. Uses DMA channels
// FirstDma..FirstDma+3 (the first two transmit, the other two receive).
template <unsigned PioIndex, unsigned Sm, unsigned DoutPin, unsigned DinPin, unsigned BclkPin, unsigned FirstDma = 0u,
          typename AtomicOps = rp2040::HwAtomicOps>
class I2s {
  static_assert(BclkPin + 1u < regs::kNumBank0Gpios && DoutPin < regs::kNumBank0Gpios && DinPin < regs::kNumBank0Gpios,
                "I2S pins must be GPIO 0..29, with room for LRCLK after BCLK");
  static_assert(DoutPin != DinPin && DoutPin != BclkPin && DoutPin != BclkPin + 1u && DinPin != BclkPin &&
                    DinPin != BclkPin + 1u,
                "I2S DOUT, DIN, BCLK and LRCLK need four different pins");
  static_assert(FirstDma + 4u <= kDmaChannelCount, "I2S takes four DMA channels");

 public:
  using Block = PioBlock<PioIndex, AtomicOps>;
  using StateMachine = PioStateMachine<PioIndex, Sm, AtomicOps>;
  template <unsigned Offset>
  using Channel = DmaChannel<FirstDma + Offset, AtomicOps>;

  // For PinPlan.hpp. All four, whichever direction is configured at run time.
  static constexpr auto kPins = std::array{DoutPin, DinPin, BclkPin, BclkPin + 1u};

  I2s() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  = default;

  I2s(typename Block::Regs& pio, regs::svd::Dma<AtomicOps>& dma, regs::svd::IoBank0<AtomicOps>& io,
      regs::svd::PadsBank0<AtomicOps>& pads, regs::svd::Sio<AtomicOps>& sio) noexcept
      : block_(pio),
        sm_(pio),
        tx0_(dma),
        tx1_(dma),
        rx0_(dma),
        rx1_(dma),
        dout_(io, pads, sio),
        din_(io, pads, sio),
        bclk_(io, pads, sio),
        lrclk_(io, pads, sio) {}

  ~I2s() noexcept { stop(); }
  I2s(const I2s&) = delete;
  I2s& operator=(const I2s&) = delete;

  // Loads the program at `offset` and sets up pins and clock, leaving everything stopped. Returns the sample rate the
  // divider really gives.
  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const I2sConfig& cfg = {},
                                                                     std::uint8_t offset = 0u) noexcept {
    const auto clocks = i2s_clocks(cfg.sys_hz, cfg.sample_rate, cfg.bits);
    if (!clocks || cfg.irq_line > 1u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    stop();
    initialised_ = false;
    cfg_ = cfg;

    const auto code = i2s_detail::select_program(cfg.direction, cfg.bits == 16u ? 16u : 32u);
    auto program = *code.source;
    program.instructions = std::span{code.instructions}.first(code.source->instructions.size());
    if (const auto loaded = block_.load_program(program, offset); !loaded) {
      return std::unexpected(loaded.error());
    }

    auto sm_cfg = pio_program_config(program, offset);
    sm_cfg.clkdiv_int = static_cast<std::uint16_t>(clocks->data_q8 >> 8u);
    sm_cfg.clkdiv_frac = static_cast<std::uint8_t>(clocks->data_q8 & 0xffu);
    sm_cfg.sideset_base = BclkPin;
    sm_cfg.out_base = DoutPin;
    sm_cfg.out_count = transmits() ? 1u : 0u;
    sm_cfg.in_base = DinPin;
    sm_cfg.shift_out_right = false;  // most significant bit first
    sm_cfg.shift_in_right = false;
    sm_cfg.autopull = transmits();
    sm_cfg.autopush = receives();  // thresholds of 0 mean 32 bits
    start_pc_ = static_cast<std::uint8_t>(offset + code.entry);
    sm_cfg_ = sm_cfg;

    sm_.configure(sm_cfg_, start_pc_);
    sm_.set_consecutive_pindirs(BclkPin, 2u, true);
    StateMachine::take_pin(bclk_);
    StateMachine::take_pin(lrclk_);
    if (transmits()) {
      sm_.set_consecutive_pindirs(DoutPin, 1u, true);
      StateMachine::take_pin(dout_);
    }
    if (receives()) {
      sm_.set_consecutive_pindirs(DinPin, 1u, false);
      din_.set_function(PioIndex == 0u ? GpioFunction::Pio0 : GpioFunction::Pio1);  // also enables the input buffer
    }
    initialised_ = true;
    return clocks->actual_rate;
  }

  // Starts the clocks and streaming; the first blocks played are silence. `buffers` must outlive the stream.
  template <std::size_t Words>
  void start(I2sBuffers<Words>& buffers) noexcept {
    if (!initialised_) {
      return;
    }
    stop();
    for (auto half = 0u; half < 2u; ++half) {
      buffers.tx[half].words.fill(0u);
      tx_[half] = buffers.tx[half].words.data();
      rx_[half] = buffers.rx[half].words.data();
    }
    words_ = Words;
    held_ = false;
    pending_.reset();
    missed_ = 0u;
    sm_.configure(sm_cfg_, start_pc_);  // empties the FIFOs and goes back to the entry point

    constexpr auto ring = static_cast<unsigned>(std::bit_width(Words * 4u) - 1);
    if (transmits()) {
      arm(tx0_, tx1_, ring, /*to_fifo=*/true);
    }
    if (receives()) {
      arm(rx0_, rx1_, ring, /*to_fifo=*/false);
      enable_events(rx0_, rx1_);
      rx0_.trigger();
    } else {
      enable_events(tx0_, tx1_);
    }
    if (transmits()) {
      tx0_.trigger();
    }
    running_ = true;
    sm_.set_enabled(true);
  }

  void stop() noexcept {
    if (!running_) {
      return;
    }
    running_ = false;
    sm_.set_enabled(false);
    halt(tx0_, tx1_);
    halt(rx0_, rx1_);
  }

  // Call from the handler of the DMA interrupt chosen in the config. True if this stream had finished a block.
  bool handle_irq() noexcept { return receives() ? handle(rx0_, rx1_) : handle(tx0_, tx1_); }

  // The finished half, once. Call release() when done with it: a block finishing while one is waiting or still held
  // counts as missed.
  [[nodiscard]] std::optional<I2sHalf> take() noexcept {
    const auto guard = ScopedIrqDisable{};
    if (!pending_) {
      return std::nullopt;
    }
    const auto half = *pending_;
    pending_.reset();
    held_ = true;
    auto view = I2sHalf{};
    if (receives()) {
      view.in = {rx_[half], words_};
    }
    if (transmits()) {
      view.out = {tx_[half], words_};
    }
    return view;
  }

  void release() noexcept { held_ = false; }

  // Blocks the program did not handle in time since start().
  [[nodiscard]] std::uint32_t missed_blocks() const noexcept { return missed_; }
  [[nodiscard]] bool is_running() const noexcept { return running_; }

 private:
  [[nodiscard]] bool transmits() const noexcept { return cfg_.direction != I2sDirection::Receive; }
  [[nodiscard]] bool receives() const noexcept { return cfg_.direction != I2sDirection::Transmit; }

  // Sets up the pair without starting it: each channel owns one buffer and starts the other when done.
  template <typename First, typename Second>
  void arm(First& first, Second& second, unsigned ring_bits, bool to_fifo) noexcept {
    auto setup = [&](auto& channel, unsigned other, std::uint32_t* buffer) {
      auto cfg = DmaConfig{};
      cfg.chain_to = other;
      cfg.ring_bits = ring_bits;
      cfg.ring_write = !to_fifo;
      cfg.incr_read = to_fifo;
      cfg.incr_write = !to_fifo;
      cfg.dreq = to_fifo ? StateMachine::dreq_tx() : StateMachine::dreq_rx();
      const auto memory = reinterpret_cast<std::uintptr_t>(buffer);
      channel.set_read_addr(to_fifo ? memory : sm_.rx_fifo_addr());
      channel.set_write_addr(to_fifo ? sm_.tx_fifo_addr() : memory);
      channel.set_transfer_count(static_cast<std::uint32_t>(words_));
      channel.clear_dreq_counter();  // the FIFOs have just been emptied; forget requests from before
      channel.configure(cfg);
    };
    setup(first, Second::kChannel, to_fifo ? tx_[0] : rx_[0]);
    setup(second, First::kChannel, to_fifo ? tx_[1] : rx_[1]);
  }

  template <typename First, typename Second>
  void enable_events(First& first, Second& second) noexcept {
    auto enable = [this](auto& channel) {
      if (cfg_.irq_line == 0u) {
        channel.template clear_irq<0>();
        channel.template set_irq_enabled<0>(true);
      } else {
        channel.template clear_irq<1>();
        channel.template set_irq_enabled<1>(true);
      }
    };
    enable(first);
    enable(second);
  }

  // Both channels are disabled before either is aborted, so neither can restart the other (and interrupts are masked
  // first: aborting can raise a spurious completion, RP2040-E13).
  template <typename First, typename Second>
  void halt(First& first, Second& second) noexcept {
    first.template set_irq_enabled<0>(false);
    first.template set_irq_enabled<1>(false);
    second.template set_irq_enabled<0>(false);
    second.template set_irq_enabled<1>(false);
    first.disable();
    second.disable();
    first.abort();
    second.abort();
    first.template clear_irq<0>();
    first.template clear_irq<1>();
    second.template clear_irq<0>();
    second.template clear_irq<1>();
  }

  // On the interrupt line in use.
  template <typename Chan>
  [[nodiscard]] bool irq_pending(Chan& channel) const noexcept {
    return cfg_.irq_line == 0u ? channel.template irq_pending<0>() : channel.template irq_pending<1>();
  }

  template <typename Chan>
  void clear_irq(Chan& channel) const noexcept {
    cfg_.irq_line == 0u ? channel.template clear_irq<0>() : channel.template clear_irq<1>();
  }

  // Both done means a whole block went by unnoticed; the usable one is the one not being transferred now.
  template <typename First>
  [[nodiscard]] static unsigned usable_half(First& first, bool done0, bool done1) noexcept {
    if (done0 && done1) {
      return first.is_busy() ? 1u : 0u;
    }
    return done1 ? 1u : 0u;
  }

  template <typename First, typename Second>
  bool handle(First& first, Second& second) noexcept {
    const auto done0 = irq_pending(first);
    const auto done1 = irq_pending(second);
    if (!done0 && !done1) {
      return false;
    }
    if (done0) {
      clear_irq(first);
    }
    if (done1) {
      clear_irq(second);
    }
    const auto half = usable_half(first, done0, done1);
    if ((done0 && done1) || pending_.has_value() || held_) {
      missed_ = missed_ + 1u;
    }
    pending_ = half;
    return true;
  }

  Block block_{};
  StateMachine sm_{};
  Channel<0> tx0_{};
  Channel<1> tx1_{};
  Channel<2> rx0_{};
  Channel<3> rx1_{};
  GpioPin<DoutPin, AtomicOps> dout_{};
  GpioPin<DinPin, AtomicOps> din_{};
  GpioPin<BclkPin, AtomicOps> bclk_{};
  GpioPin<BclkPin + 1u, AtomicOps> lrclk_{};

  I2sConfig cfg_{};
  PioSmConfig sm_cfg_{};
  std::uint8_t start_pc_ = 0u;
  std::array<std::uint32_t*, 2> tx_{};
  std::array<std::uint32_t*, 2> rx_{};
  std::size_t words_ = 0u;
  std::optional<unsigned> pending_{};  // finished half not yet taken
  bool held_ = false;                  // taken and not yet released
  volatile std::uint32_t missed_ = 0u;
  bool initialised_ = false;
  bool running_ = false;
};

// Optional MCLK at 256 times the sample rate on its own state machine. Use the same config as the I2s. The divider is
// usually fractional, so this clock jitters by one system clock: codecs that make their own master clock from BCLK
// (PCM5102 and the like) sound better without it.
template <unsigned PioIndex, unsigned Sm, unsigned Pin, typename AtomicOps = rp2040::HwAtomicOps>
class I2sMasterClock {
 public:
  static constexpr auto kPins = std::array{Pin};  // for PinPlan.hpp

  using Block = PioBlock<PioIndex, AtomicOps>;
  using StateMachine = PioStateMachine<PioIndex, Sm, AtomicOps>;

  I2sMasterClock() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  = default;

  I2sMasterClock(typename Block::Regs& pio, regs::svd::IoBank0<AtomicOps>& io, regs::svd::PadsBank0<AtomicOps>& pads,
                 regs::svd::Sio<AtomicOps>& sio) noexcept
      : block_(pio), sm_(pio), pin_(io, pads, sio) {}

  // `offset` must leave the two instructions clear of the I2S program (which uses up to 16 from its own offset).
  [[nodiscard]] std::expected<void, drivers::BusError> start(const I2sConfig& cfg = {},
                                                             std::uint8_t offset = 16u) noexcept {
    const auto clocks = i2s_clocks(cfg.sys_hz, cfg.sample_rate, cfg.bits);
    if (!clocks) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    if (const auto loaded = block_.load_program(pio_programs::kI2sMclk, offset); !loaded) {
      return std::unexpected(loaded.error());
    }
    auto sm_cfg = pio_program_config(pio_programs::kI2sMclk, offset);
    sm_cfg.clkdiv_int = static_cast<std::uint16_t>(clocks->mclk_q8 >> 8u);
    sm_cfg.clkdiv_frac = static_cast<std::uint8_t>(clocks->mclk_q8 & 0xffu);
    sm_cfg.set_base = Pin;
    sm_cfg.set_count = 1u;
    sm_.configure(sm_cfg, offset);
    sm_.set_consecutive_pindirs(Pin, 1u, true);
    StateMachine::take_pin(pin_);
    sm_.set_enabled(true);
    return {};
  }

  void stop() noexcept { sm_.set_enabled(false); }

 private:
  Block block_{};
  StateMachine sm_{};
  GpioPin<Pin, AtomicOps> pin_{};
};

}  // namespace rp2040::hal

#endif
