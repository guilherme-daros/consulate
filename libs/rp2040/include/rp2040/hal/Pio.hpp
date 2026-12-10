#ifndef CONSULATE_RP2040_HAL_PIO_HPP
#define CONSULATE_RP2040_HAL_PIO_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/Pio.hpp"

// RP2040 PIO0 / PIO1 block + move-only RAII PioStateMachine built on regs::svd::Pio.
// Disables the state machine cleanly on destruction if still owned.

namespace rp2040::hal {

inline constexpr std::size_t kPioInstrMemSize = 32u;
inline constexpr unsigned kPioSmCount = 4u;

struct PioProgram {
  std::span<const std::uint16_t> instructions;
  std::uint8_t wrap_target = 0u;
  std::uint8_t wrap = 0u;
};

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
  std::uint8_t pull_thresh = 0u;
  std::uint8_t push_thresh = 0u;
};

template <unsigned Index, typename AtomicOps = mmio::Rp2040AtomicOps>
class PioBlock {
  static_assert(Index < 2u, "RP2040 only has PIO0 and PIO1");

 public:
  using Regs = regs::svd::Pio<AtomicOps>;

  constexpr PioBlock() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : regs_(regs::svd::pio<Index>()) {}

  constexpr explicit PioBlock(Regs& regs) noexcept : regs_(regs) {}

  // Loads a PIO program at `offset` in the 32-word instruction memory.
  [[nodiscard]] std::expected<std::uint8_t, drivers::BusError> load_program(const PioProgram& prog,
                                                                            std::uint8_t offset = 0u) noexcept {
    if (prog.instructions.empty() || (static_cast<std::size_t>(offset) + prog.instructions.size()) > kPioInstrMemSize) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    auto* imem = reinterpret_cast<typename Regs::InstrMem0*>(&regs_.instr_mem0);
    for (std::size_t i = 0; i < prog.instructions.size(); ++i) {
      imem[offset + i].write_raw(prog.instructions[i]);
    }
    return offset;
  }

  void clear_irq(std::uint8_t irq_mask) noexcept { regs_.irq.clear_flags_mask(irq_mask); }
  [[nodiscard]] std::uint8_t irq_flags() const noexcept { return static_cast<std::uint8_t>(regs_.irq.read() & 0xffu); }

  [[nodiscard]] Regs& regs() noexcept { return regs_; }
  [[nodiscard]] const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

// Move-only RAII PIO state machine handle (Sm 0..3).
template <unsigned Index, unsigned Sm, typename AtomicOps = mmio::Rp2040AtomicOps>
class PioStateMachine {
  static_assert(Index < 2u, "RP2040 only has PIO0 and PIO1");
  static_assert(Sm < kPioSmCount, "Each RP2040 PIO block has 4 state machines (0..3)");

 public:
  using Regs = regs::svd::Pio<AtomicOps>;
  static constexpr std::uint32_t kSmBit = std::uint32_t{1} << Sm;

  constexpr PioStateMachine() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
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
        Exec::WrapBottom::value(cfg.wrap_bottom).shifted() | Exec::WrapTop::value(cfg.wrap_top).shifted();
    sm_reg(1u)->write_raw(exec_val);

    using Shift = typename Regs::Sm0Shiftctrl;
    const std::uint32_t shift_val =
        Shift::Autopush::value(cfg.autopush).shifted() | Shift::Autopull::value(cfg.autopull).shifted() |
        Shift::InShiftdir::value(cfg.shift_in_right).shifted() |
        Shift::OutShiftdir::value(cfg.shift_out_right).shifted() | Shift::PushThresh::value(cfg.push_thresh).shifted() |
        Shift::PullThresh::value(cfg.pull_thresh).shifted();
    sm_reg(2u)->write_raw(shift_val);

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

  [[nodiscard]] bool owns_sm() const noexcept { return regs_ != nullptr; }

 private:
  // Each PIO state machine occupies 6 contiguous 32-bit words (0x18 bytes) starting at sm0_clkdiv.
  [[nodiscard]] auto* sm_reg(std::size_t word_offset) const noexcept {
    auto* base = reinterpret_cast<typename Regs::Sm0Clkdiv*>(&regs_->sm0_clkdiv);
    return base + (Sm * 6u) + word_offset;
  }

  Regs* regs_{nullptr};
};

}  // namespace rp2040::hal

#endif
