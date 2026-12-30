#ifndef CONSULATE_RP2040_HAL_PIO_HPP
#define CONSULATE_RP2040_HAL_PIO_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/PioProgram.hpp"
#include "rp2040/regs/svd/Dma.hpp"
#include "rp2040/regs/svd/Pio.hpp"

// RP2040 PIO0 / PIO1 block + move-only RAII PioStateMachine built on regs::svd::Pio.
// Disables the state machine cleanly on destruction if still owned.

namespace rp2040::hal {

inline constexpr std::size_t kPioInstrMemSize = 32u;
inline constexpr unsigned kPioSmCount = 4u;

// Which FIFO gets both 4-word FIFOs.
enum class PioFifoJoin : std::uint8_t { None, TxOnly, RxOnly };

// Pins and wrap addresses are 0..31, `out_count` 0..32, `set_count` and `sideset_count` 0..5. A value too large for its
// register field traps (rp2040/AtomicOps.hpp); one that fits but is out of range, such as a `set_count` of 6, is not
// checked.
struct PioSmConfig {
  std::uint16_t clkdiv_int = 1u;
  std::uint8_t clkdiv_frac = 0u;
  std::uint8_t wrap_bottom = 0u;
  std::uint8_t wrap_top = 31u;
  std::uint8_t out_base = 0u;
  std::uint8_t out_count = 0u;
  std::uint8_t set_base = 0u;
  std::uint8_t set_count = 0u;
  std::uint8_t sideset_base = 0u;
  std::uint8_t sideset_count = 0u;
  std::uint8_t in_base = 0u;
  bool shift_out_right = true;
  bool shift_in_right = true;
  bool autopull = false;
  bool autopush = false;
  std::uint8_t pull_thresh = 0u;  // bits, 1..32; 0 also means 32, which is how the hardware writes it
  std::uint8_t push_thresh = 0u;
  bool sideset_optional = false;  // the top side-set bit enables side-set per instruction; counted in sideset_count
  bool sideset_pindirs = false;
  std::uint8_t jmp_pin = 0u;
  PioFifoJoin fifo_join = PioFifoJoin::None;
};

// The config a program asks for when loaded at `offset`: its wrap points and side-set shape. Fill in pins, shifting and
// clock divider on top.
[[nodiscard]] constexpr PioSmConfig pio_program_config(const PioProgram& prog, std::uint8_t offset) noexcept {
  PioSmConfig cfg{};
  cfg.wrap_bottom = static_cast<std::uint8_t>(offset + prog.wrap_target);
  cfg.wrap_top = static_cast<std::uint8_t>(offset + prog.wrap);
  cfg.sideset_count = static_cast<std::uint8_t>(prog.sideset_bits + (prog.sideset_optional ? 1u : 0u));
  cfg.sideset_optional = prog.sideset_optional;
  cfg.sideset_pindirs = prog.sideset_pindirs;
  return cfg;
}

// CLKDIV: the state machine runs at sys_hz / (integer + frac / 256). A fractional part adds up to one system clock of
// jitter.
struct PioClockDivider {
  std::uint16_t integer = 1u;
  std::uint8_t frac = 0u;
};

// The divider closest to a state machine clock of `sm_hz`, limited to what CLKDIV can hold.
[[nodiscard]] constexpr PioClockDivider pio_divider_for_hz(std::uint32_t sys_hz, std::uint32_t sm_hz) noexcept {
  const auto hz = sm_hz == 0u ? std::uint64_t{1u} : std::uint64_t{sm_hz};
  auto q8 = (std::uint64_t{sys_hz} * 256u + hz / 2u) / hz;
  q8 = q8 < 256u ? 256u : (q8 > 0xffffffu ? 0xffffffu : q8);
  return {.integer = static_cast<std::uint16_t>(q8 >> 8u), .frac = static_cast<std::uint8_t>(q8 & 0xffu)};
}

template <unsigned Index, typename AtomicOps = rp2040::HwAtomicOps>
class PioBlock {
  static_assert(Index < 2u, "RP2040 only has PIO0 and PIO1");

 public:
  using Regs = regs::svd::Pio<AtomicOps>;

  constexpr PioBlock() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::pio<Index>()) {}

  constexpr explicit PioBlock(Regs& regs) noexcept : regs_(regs) {}

  // Loads a PIO program at `offset` in the 32-word instruction memory, moving its jump targets there.
  [[nodiscard]] std::expected<std::uint8_t, drivers::BusError> load_program(const PioProgram& prog,
                                                                            std::uint8_t offset = 0u) noexcept {
    if (prog.instructions.empty() || (static_cast<std::size_t>(offset) + prog.instructions.size()) > kPioInstrMemSize ||
        (prog.origin >= 0 && prog.origin != offset)) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    auto* imem = reinterpret_cast<typename Regs::InstrMem0*>(&regs_.instr_mem0);
    for (std::size_t i = 0; i < prog.instructions.size(); ++i) {
      const auto instr = prog.instructions[i];
      const auto is_jmp = (instr & 0xe000u) == 0u;
      imem[offset + i].write_raw(is_jmp ? static_cast<std::uint32_t>(instr + offset) : instr);
    }
    return offset;
  }

  // Inputs normally pass two flip-flops, which delays them by two system clocks. A bus that is synchronous to the state
  // machine's own clock can skip them to be sampled in time.
  void set_input_sync_bypass(std::uint32_t pin_mask, bool bypass) noexcept {
    if (bypass) {
      regs_.input_sync_bypass.set_mask(pin_mask);
    } else {
      regs_.input_sync_bypass.clear_mask(pin_mask);
    }
  }

  void clear_irq(std::uint8_t irq_mask) noexcept { regs_.irq.clear_flags_mask(irq_mask); }
  [[nodiscard]] std::uint8_t irq_flags() const noexcept { return static_cast<std::uint8_t>(regs_.irq.read() & 0xffu); }

  [[nodiscard]] Regs& regs() noexcept { return regs_; }
  [[nodiscard]] const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

namespace pio_detail {
// SHIFTCTRL thresholds are 5-bit counts in which 32 is written as 0.
[[nodiscard]] constexpr std::uint32_t shift_count(std::uint8_t bits) noexcept { return bits == 32u ? 0u : bits; }
}  // namespace pio_detail

// Move-only RAII PIO state machine handle (Sm 0..3).
template <unsigned Index, unsigned Sm, typename AtomicOps = rp2040::HwAtomicOps>
class PioStateMachine {
  static_assert(Index < 2u, "RP2040 only has PIO0 and PIO1");
  static_assert(Sm < kPioSmCount, "Each RP2040 PIO block has 4 state machines (0..3)");

 public:
  using Regs = regs::svd::Pio<AtomicOps>;
  static constexpr std::uint32_t kSmBit = std::uint32_t{1} << Sm;

  constexpr PioStateMachine() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(&regs::svd::pio<Index>()) {}

  constexpr explicit PioStateMachine(Regs& regs) noexcept : regs_(&regs) {}

  ~PioStateMachine() noexcept {
    if (regs_ != nullptr) {
      set_enabled(false);
    }
  }

  PioStateMachine(const PioStateMachine&) = delete;
  PioStateMachine& operator=(const PioStateMachine&) = delete;

  PioStateMachine(PioStateMachine&& other) noexcept : regs_(other.regs_) { other.regs_ = nullptr; }

  PioStateMachine& operator=(PioStateMachine&& other) noexcept {
    if (this != &other) {
      if (regs_ != nullptr) {
        set_enabled(false);
      }
      regs_ = other.regs_;
      other.regs_ = nullptr;
    }
    return *this;
  }

  void configure(const PioSmConfig& cfg, std::uint8_t start_pc = 0u) noexcept {
    set_enabled(false);
    set_clkdiv(cfg.clkdiv_int, cfg.clkdiv_frac);

    using Exec = typename Regs::Sm0Execctrl;
    const std::uint32_t exec_val =
        Exec::WrapBottom::value(cfg.wrap_bottom).shifted() | Exec::WrapTop::value(cfg.wrap_top).shifted() |
        Exec::JmpPin::value(cfg.jmp_pin).shifted() | Exec::SideEn::value(cfg.sideset_optional).shifted() |
        Exec::SidePindir::value(cfg.sideset_pindirs).shifted();
    sm_reg(1u)->write_raw(exec_val);

    using Shift = typename Regs::Sm0Shiftctrl;
    const std::uint32_t shift_val = Shift::Autopush::value(cfg.autopush).shifted() |
                                    Shift::Autopull::value(cfg.autopull).shifted() |
                                    Shift::InShiftdir::value(cfg.shift_in_right).shifted() |
                                    Shift::OutShiftdir::value(cfg.shift_out_right).shifted() |
                                    Shift::PushThresh::value(pio_detail::shift_count(cfg.push_thresh)).shifted() |
                                    Shift::PullThresh::value(pio_detail::shift_count(cfg.pull_thresh)).shifted() |
                                    Shift::FjoinTx::value(cfg.fifo_join == PioFifoJoin::TxOnly).shifted() |
                                    Shift::FjoinRx::value(cfg.fifo_join == PioFifoJoin::RxOnly).shifted();
    sm_reg(2u)->write_raw(shift_val);
    clear_fifos();

    using Pin = typename Regs::Sm0Pinctrl;
    const std::uint32_t pin_val =
        Pin::OutBase::value(cfg.out_base).shifted() | Pin::SetBase::value(cfg.set_base).shifted() |
        Pin::SidesetBase::value(cfg.sideset_base).shifted() | Pin::InBase::value(cfg.in_base).shifted() |
        Pin::OutCount::value(cfg.out_count).shifted() | Pin::SetCount::value(cfg.set_count).shifted() |
        Pin::SidesetCount::value(cfg.sideset_count).shifted();
    sm_reg(5u)->write_raw(pin_val);

    restart();
    // Execute JMP <start_pc> (encoding 0x0000 | (start_pc & 0x1f))
    exec(static_cast<std::uint16_t>(start_pc & 0x1fu));
  }

  void set_clkdiv(std::uint16_t int_part, std::uint8_t frac_part = 0u) noexcept {
    using Clk = typename Regs::Sm0Clkdiv;
    sm_reg(0u)->write_raw(Clk::Int_::value(int_part).shifted() | Clk::Frac::value(frac_part).shifted());
  }

  void set_enabled(bool enable) noexcept {
    if (enable) {
      regs_->ctrl.set_mask(kSmBit);
    } else {
      regs_->ctrl.clear_mask(kSmBit);
    }
  }

  [[nodiscard]] bool is_enabled() const noexcept { return (regs_->ctrl.read() & kSmBit) != 0u; }

  void restart() noexcept {
    // Bits [7:4] = SM_RESTART, bits [11:8] = CLKDIV_RESTART
    regs_->ctrl.set_mask((kSmBit << 4u) | (kSmBit << 8u));
  }

  void exec(std::uint16_t instruction) noexcept { sm_reg(4u)->write_raw(instruction); }

  // An instruction given to exec() is still waiting, for example an OUT for data. Another exec() would replace it.
  [[nodiscard]] bool exec_stalled() const noexcept {
    return (sm_reg(1u)->read() & Regs::Sm0Execctrl::ExecStalled::shifted_mask) != 0u;
  }

  // Whether the state machine has waited for TX data since the flag was cleared. While it waits it sets the flag again
  // at once, so clearing it after the last word went into the FIFO and then waiting for it finds the end of the data.
  void clear_tx_stall() noexcept { regs_->fdebug.clear_flags_mask(kSmBit << 24u); }
  [[nodiscard]] bool tx_stalled() const noexcept { return (regs_->fdebug.read() & (kSmBit << 24u)) != 0u; }

  [[nodiscard]] std::uint8_t pc() const noexcept { return static_cast<std::uint8_t>(sm_reg(3u)->read() & 0x1fu); }

  [[nodiscard]] bool tx_full() const noexcept { return (regs_->fstat.read() & (kSmBit << 16u)) != 0u; }
  [[nodiscard]] bool tx_empty() const noexcept { return (regs_->fstat.read() & (kSmBit << 24u)) != 0u; }
  [[nodiscard]] bool rx_full() const noexcept { return (regs_->fstat.read() & kSmBit) != 0u; }
  [[nodiscard]] bool rx_empty() const noexcept { return (regs_->fstat.read() & (kSmBit << 8u)) != 0u; }

  [[nodiscard]] bool try_put(std::uint32_t word) noexcept {
    if (tx_full()) {
      return false;
    }
    auto* txf = reinterpret_cast<typename Regs::Txf0*>(&regs_->txf0);
    txf[Sm].write_raw(word);
    return true;
  }

  [[nodiscard]] std::optional<std::uint32_t> try_get() noexcept {
    if (rx_empty()) {
      return std::nullopt;
    }
    auto* rxf = reinterpret_cast<typename Regs::Rxf0*>(&regs_->rxf0);
    return rxf[Sm].read();
  }

  // Changing FJOIN_RX empties both FIFOs, so flip it and flip it back.
  void clear_fifos() noexcept {
    const std::uint32_t shift = sm_reg(2u)->read();
    sm_reg(2u)->write_raw(shift ^ Regs::Sm0Shiftctrl::FjoinRx::shifted_mask);
    sm_reg(2u)->write_raw(shift);
  }

  // Gives a GPIO's output to this PIO block (inputs need no muxing).
  template <unsigned PinNum>
  static void take_pin(GpioPin<PinNum, AtomicOps>& pin) noexcept {
    pin.set_function(Index == 0u ? GpioFunction::Pio0 : GpioFunction::Pio1);
  }

  // Direction and level of `count` consecutive pins from `base`, set by running SET instructions on the state machine.
  // Call these while it is stopped, after configure(), which they leave as it was.
  void set_consecutive_pindirs(unsigned base, unsigned count, bool is_out) noexcept {
    run_set(kSetPindirs, base, count, is_out);
  }
  void set_pins(unsigned base, unsigned count, bool high) noexcept { run_set(kSetPins, base, count, high); }

  // The FIFO registers and their DMA requests.
  [[nodiscard]] std::uintptr_t tx_fifo_addr() const noexcept {
    return reinterpret_cast<std::uintptr_t>(reinterpret_cast<typename Regs::Txf0*>(&regs_->txf0) + Sm);
  }
  [[nodiscard]] std::uintptr_t rx_fifo_addr() const noexcept {
    return reinterpret_cast<std::uintptr_t>(reinterpret_cast<typename Regs::Rxf0*>(&regs_->rxf0) + Sm);
  }
  [[nodiscard]] static constexpr regs::svd::DmaCh0CtrlTrigTreqSel dreq_tx() noexcept {
    return static_cast<regs::svd::DmaCh0CtrlTrigTreqSel>(Index * 8u + Sm);
  }
  [[nodiscard]] static constexpr regs::svd::DmaCh0CtrlTrigTreqSel dreq_rx() noexcept {
    return static_cast<regs::svd::DmaCh0CtrlTrigTreqSel>(Index * 8u + 4u + Sm);
  }

  [[nodiscard]] bool owns_sm() const noexcept { return regs_ != nullptr; }

 private:
  static constexpr std::uint16_t kSetPins = 0xe000u;
  static constexpr std::uint16_t kSetPindirs = 0xe080u;

  void run_set(std::uint16_t opcode, unsigned base, unsigned count, bool value) noexcept {
    using Pin = typename Regs::Sm0Pinctrl;
    const std::uint32_t saved = sm_reg(5u)->read();
    while (count != 0u) {
      const auto chunk = count < 5u ? count : 5u;  // SET reaches 5 pins
      sm_reg(5u)->write_raw(Pin::SetBase::value(base & 0x1fu).shifted() | Pin::SetCount::value(chunk).shifted());
      exec(static_cast<std::uint16_t>(opcode | (value ? (1u << chunk) - 1u : 0u)));
      base += chunk;
      count -= chunk;
    }
    sm_reg(5u)->write_raw(saved);
  }

  // Each PIO state machine occupies 6 contiguous 32-bit words (0x18 bytes) starting at sm0_clkdiv.
  [[nodiscard]] auto* sm_reg(std::size_t word_offset) const noexcept {
    auto* base = reinterpret_cast<typename Regs::Sm0Clkdiv*>(&regs_->sm0_clkdiv);
    return base + (Sm * 6u) + word_offset;
  }

  Regs* regs_{nullptr};
};

}  // namespace rp2040::hal

#endif
