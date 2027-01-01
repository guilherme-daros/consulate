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
#include "rp2040/hal/I2sPins.hpp"
#include "rp2040/hal/I2sStream.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Pio.hpp"
#include "rp2040/pio/i2s.pio.hpp"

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
      : block_(pio), sm_(pio), tx_dma_(dma), rx_dma_(dma), pins_(io, pads, sio) {}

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
    pins_.attach(sm_, transmits(), receives());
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
    halves_.reset();
    sm_.configure(sm_cfg_, start_pc_);  // empties the FIFOs and goes back to the entry point

    constexpr auto ring = static_cast<unsigned>(std::bit_width(Words * 4u) - 1);
    if (transmits()) {
      tx_dma_.arm({.buffers = tx_,
                   .words = words_,
                   .ring_bits = ring,
                   .fifo = sm_.tx_fifo_addr(),
                   .dreq = StateMachine::dreq_tx(),
                   .to_fifo = true});
    }
    if (receives()) {
      rx_dma_.arm({.buffers = rx_,
                   .words = words_,
                   .ring_bits = ring,
                   .fifo = sm_.rx_fifo_addr(),
                   .dreq = StateMachine::dreq_rx(),
                   .to_fifo = false});
      rx_dma_.enable_events(cfg_.irq_line);
      rx_dma_.trigger();
    } else {
      tx_dma_.enable_events(cfg_.irq_line);
    }
    if (transmits()) {
      tx_dma_.trigger();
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
    tx_dma_.halt();
    rx_dma_.halt();
  }

  // Call from the handler of the DMA interrupt chosen in the config. True if this stream had finished a block.
  bool handle_irq() noexcept {
    const auto finished = receives() ? rx_dma_.take_finished(cfg_.irq_line) : tx_dma_.take_finished(cfg_.irq_line);
    if (!finished) {
      return false;
    }
    halves_.finish(*finished);
    return true;
  }

  // The finished half, once. Call release() when done with it: a block finishing while one is waiting or still held
  // counts as missed.
  [[nodiscard]] std::optional<I2sHalf> take() noexcept {
    const auto guard = ScopedIrqDisable{};
    const auto half = halves_.take();
    if (!half) {
      return std::nullopt;
    }
    auto view = I2sHalf{};
    if (receives()) {
      view.in = {rx_[*half], words_};
    }
    if (transmits()) {
      view.out = {tx_[*half], words_};
    }
    return view;
  }

  void release() noexcept { halves_.release(); }

  // Blocks the program did not handle in time since start().
  [[nodiscard]] std::uint32_t missed_blocks() const noexcept { return halves_.missed(); }
  [[nodiscard]] bool is_running() const noexcept { return running_; }

 private:
  [[nodiscard]] bool transmits() const noexcept { return cfg_.direction != I2sDirection::Receive; }
  [[nodiscard]] bool receives() const noexcept { return cfg_.direction != I2sDirection::Transmit; }

  Block block_{};
  StateMachine sm_{};
  i2s_detail::DmaPair<FirstDma, AtomicOps> tx_dma_{};
  i2s_detail::DmaPair<FirstDma + 2u, AtomicOps> rx_dma_{};
  i2s_detail::Pins<DoutPin, DinPin, BclkPin, AtomicOps> pins_{};

  I2sConfig cfg_{};
  PioSmConfig sm_cfg_{};
  std::uint8_t start_pc_ = 0u;
  std::array<std::uint32_t*, 2> tx_{};
  std::array<std::uint32_t*, 2> rx_{};
  std::size_t words_ = 0u;
  i2s_detail::HalfTracker halves_{};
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
