#ifndef CONSULATE_RP2040_HAL_GSPI_HPP
#define CONSULATE_RP2040_HAL_GSPI_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinWait.hpp"
#include "rp2040/hal/Pio.hpp"
#include "rp2040/hal/TimerAlarm.hpp"
#include "rp2040/pio/gspi.pio.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

// gSPI master: the half-duplex, three-wire SPI of Infineon's Wi-Fi chips (the CYW43439 of the Pico W), on one PIO state
// machine and two DMA channels.
//
//   auto bus = rp2040::hal::Gspi<1, 0, /*data*/ 24, /*clk*/ 29, /*cs*/ 25, /*first_dma*/ 10>{};  // PIO1, DMA out of
//   reset bus.init(); bus.read(gspi_command({.write = false, .function = 0u, .address = 0x14u, .size = 4u}), response);
//
// Every transfer starts with a 32-bit command that says how many bytes follow and which way they go. Transfers are
// whole words, sent from the byte at the lowest address up, each byte most significant bit first. All calls block.
//
// Between transfers the data line is an input, on which the device signals an interrupt (irq_line()).

namespace rp2040::hal {

struct GspiCommand {
  bool write = false;
  bool increment = true;       // the address moves on with the data
  std::uint32_t function = 0;  // 0 bus, 1 backplane, 2 WLAN
  std::uint32_t address = 0;   // 17 bits, the rest is cut off
  std::uint32_t size = 0;      // bytes, up to 2047
};

[[nodiscard]] constexpr std::uint32_t gspi_command(const GspiCommand& cmd) noexcept {
  return (std::uint32_t{cmd.write} << 31u) | (std::uint32_t{cmd.increment} << 30u) | ((cmd.function & 0x3u) << 28u) |
         ((cmd.address & 0x1ffffu) << 11u) | (cmd.size & 0x7ffu);
}

// The device powers up with 16-bit words: until it is switched to 32 bits, commands and data swap the bytes of each
// half.
[[nodiscard]] constexpr std::uint32_t gspi_swap16(std::uint32_t word) noexcept {
  return ((word & 0x00ff00ffu) << 8u) | ((word >> 8u) & 0x00ff00ffu);
}

// Uses DMA channels FirstDma (transmit) and FirstDma + 1 (receive).
template <unsigned PioIndex, unsigned Sm, unsigned DataPin, unsigned ClkPin, unsigned CsPin, unsigned FirstDma,
          typename AtomicOps = rp2040::HwAtomicOps>
class Gspi {
  static_assert(DataPin != ClkPin && DataPin != CsPin && ClkPin != CsPin, "gSPI needs three different pins");
  static_assert(FirstDma + 2u <= kDmaChannelCount, "gSPI takes two DMA channels");

 public:
  using Block = PioBlock<PioIndex, AtomicOps>;
  using StateMachine = PioStateMachine<PioIndex, Sm, AtomicOps>;
  using TxChannel = DmaChannel<FirstDma, AtomicOps>;
  using RxChannel = DmaChannel<FirstDma + 1u, AtomicOps>;

  static constexpr auto kPins = std::array{DataPin, ClkPin, CsPin};  // for PinPlan.hpp

  Gspi() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  = default;

  Gspi(typename Block::Regs& pio, regs::svd::Dma<AtomicOps>& dma, regs::svd::IoBank0<AtomicOps>& io,
       regs::svd::PadsBank0<AtomicOps>& pads, regs::svd::Sio<AtomicOps>& sio) noexcept
      : block_(pio), sm_(pio), tx_(dma), rx_(dma), data_(io, pads, sio), clk_(io, pads, sio), cs_(io, pads, sio) {}

  Gspi(const Gspi&) = delete;
  Gspi& operator=(const Gspi&) = delete;

  // Loads the program at `offset` and sets up the pins, with the device not selected. The bus runs at half the state
  // machine's clock: a divider of 2 gives 31.25 MHz from 125 MHz. The device allows 50 MHz.
  [[nodiscard]] std::expected<void, drivers::BusError> init(PioClockDivider divider = {.integer = 2u},
                                                            std::uint8_t offset = 0u) noexcept {
    const auto loaded = block_.load_program(pio_programs::kGspi, offset);
    if (!loaded) {
      return std::unexpected(loaded.error());
    }
    offset_ = offset;
    cfg_ = pio_program_config(pio_programs::kGspi, offset);
    cfg_.clkdiv_int = divider.integer;
    cfg_.clkdiv_frac = divider.frac;
    cfg_.out_base = DataPin;
    cfg_.out_count = 1u;
    cfg_.set_base = DataPin;
    cfg_.set_count = 1u;
    cfg_.in_base = DataPin;
    cfg_.sideset_base = ClkPin;
    cfg_.shift_out_right = false;  // most significant bit first
    cfg_.shift_in_right = false;
    cfg_.autopull = true;  // thresholds of 0 mean 32 bits
    cfg_.autopush = true;

    cs_.init_output(true);
    block_.set_input_sync_bypass(std::uint32_t{1u} << DataPin, true);
    sm_.configure(cfg_, offset_);
    sm_.set_pins(ClkPin, 1u, false);
    sm_.set_consecutive_pindirs(ClkPin, 1u, true);
    sm_.set_consecutive_pindirs(DataPin, 1u, false);
    clk_.set_pulls(Pull::Down).set_drive_strength(DriveStrength::Ma12).set_slew_rate(SlewRate::Fast);
    data_.set_pulls(Pull::Down).set_hysteresis(true);
    StateMachine::take_pin(clk_);
    StateMachine::take_pin(data_);
    return {};
  }

  // The device reads the data line as it powers up: low selects gSPI. Hold it before switching the power on, and let go
  // once the device has started.
  void hold_data_low() noexcept { data_.init_output(false); }
  void release_data() noexcept { data_.init_input(Pull::Down); }

  // Sends `words`, the first of which is the command.
  void write(std::span<const std::uint32_t> words) noexcept {
    if (words.empty()) {
      return;
    }
    begin(static_cast<std::uint32_t>(words.size()), 1u, offset_ + pio_programs::gspi::kWriteEnd - 1u);
    start_tx(words.data(), static_cast<std::uint32_t>(words.size()));
    sm_.set_enabled(true);
    tx_.wait_blocking();
    sm_.clear_tx_stall();
    while (!sm_.tx_stalled()) {
    }
    sm_.set_enabled(false);
    sm_.set_consecutive_pindirs(DataPin, 1u, false);
    end();
  }

  // Sends `command` and receives `response`, which includes any padding the device puts before the data.
  void read(std::uint32_t command, std::span<std::uint32_t> response) noexcept {
    if (response.empty()) {
      return;
    }
    const auto count = static_cast<std::uint32_t>(response.size());
    begin(1u, count, cfg_.wrap_top);
    start_tx(&command, 1u);
    auto cfg = RxChannel::default_config();
    cfg.byte_swap = true;
    cfg.incr_read = false;
    cfg.dreq = StateMachine::dreq_rx();
    rx_.clear_dreq_counter();
    rx_.start_transfer(sm_.rx_fifo_addr(), reinterpret_cast<std::uintptr_t>(response.data()), count, cfg);
    sm_.set_enabled(true);
    tx_.wait_blocking();
    rx_.wait_blocking();
    sm_.set_enabled(false);
    end();
  }

  // The device's interrupt request, active high. Means something only between transfers.
  [[nodiscard]] bool irq_line() const noexcept { return data_.read_in(); }

  // Sleeps until it comes, or as PinWait.hpp says. Transfers use the same line, so nothing may start one meanwhile.
  template <unsigned AlarmNum, typename WfiFn = low_power_detail::WaitForInterrupt>
  void wait_irq(TimerAlarm<AlarmNum, AtomicOps>& alarm, const Nvic<AtomicOps>& nvic, std::uint32_t max_us,
                WfiFn&& wfi = {}) noexcept {
    wait_for_high(data_, alarm, nvic, max_us, wfi);
  }

 private:
  // Selects the device and leaves the state machine stopped at the first bit, with the bit counts loaded.
  void begin(std::uint32_t tx_words, std::uint32_t rx_words, unsigned wrap_top) noexcept {
    auto cfg = cfg_;
    cfg.wrap_top = static_cast<std::uint8_t>(wrap_top);
    sm_.configure(cfg, offset_);    // empties the FIFOs and shift registers
    cs_.set_low();                  // first: until now the device may be driving the data line
    StateMachine::take_pin(data_);  // release_data() may have taken it
    sm_.set_pins(DataPin, 1u, false);
    sm_.set_consecutive_pindirs(DataPin, 1u, true);
    load_counter(kOutX32, tx_words * 32u - 1u);
    load_counter(kOutY32, rx_words * 32u - 1u);
  }

  void end() noexcept {
    // From here on the line is the device's interrupt request, which takes a moment (100 ns) to become valid.
    cs_.set_high();
    for (auto i = 0u; i < kIrqSettleLoops; ++i) {
      asm volatile("nop");
    }
  }

  void load_counter(std::uint16_t instruction, std::uint32_t value) noexcept {
    static_cast<void>(sm_.try_put(value));  // the FIFO is empty
    sm_.exec(instruction);
    while (sm_.exec_stalled()) {
    }
  }

  void start_tx(const std::uint32_t* words, std::uint32_t count) noexcept {
    auto cfg = TxChannel::default_config();
    cfg.byte_swap = true;
    cfg.incr_write = false;
    cfg.dreq = StateMachine::dreq_tx();
    tx_.clear_dreq_counter();
    tx_.start_transfer(reinterpret_cast<std::uintptr_t>(words), sm_.tx_fifo_addr(), count, cfg);
  }

  static constexpr std::uint16_t kOutX32 = 0x6020u;  // out x, 32
  static constexpr std::uint16_t kOutY32 = 0x6040u;  // out y, 32
  static constexpr unsigned kIrqSettleLoops = 16u;   // at least 3 cycles each: over 100 ns up to 480 MHz

  Block block_{};
  StateMachine sm_{};
  TxChannel tx_{};
  RxChannel rx_{};
  GpioPin<DataPin, AtomicOps> data_{};
  GpioPin<ClkPin, AtomicOps> clk_{};
  GpioPin<CsPin, AtomicOps> cs_{};
  PioSmConfig cfg_{};
  std::uint8_t offset_{0u};
};

}  // namespace rp2040::hal

#endif
