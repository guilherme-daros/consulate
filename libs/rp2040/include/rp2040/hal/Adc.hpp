#ifndef CONSULATE_RP2040_HAL_ADC_HPP
#define CONSULATE_RP2040_HAL_ADC_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/Adc.hpp"

namespace rp2040::hal {

using regs::AdcInput;

namespace adc_detail {
struct NoOpWait {
  constexpr void operator()() const noexcept {}
};
}  // namespace adc_detail

// The ADC runs from clk_adc, 48 MHz after the standard bring-up, and one conversion takes 96 of those cycles.
inline constexpr std::uint32_t kAdcClockHz = 48'000'000u;
inline constexpr std::uint32_t kAdcCyclesPerSample = 96u;
inline constexpr std::uint32_t kAdcMaxSampleRate = kAdcClockHz / kAdcCyclesPerSample;  // 500 ksps

// DIV: in free-running mode a conversion starts every (1 + integer + frac/256) clk_adc cycles.
struct AdcClockDivider {
  std::uint16_t integer = 0u;
  std::uint8_t frac = 0u;
};

// The divider closest to `rate_hz` samples per second (across all inputs when round robin is on). Rates of 500 ksps and
// above mean back-to-back conversions; the slowest the divider reaches is about 733 samples per second.
[[nodiscard]] constexpr AdcClockDivider adc_divider_for_rate(std::uint32_t rate_hz) noexcept {
  if (rate_hz >= kAdcMaxSampleRate) {
    return {};
  }
  const auto rate = rate_hz == 0u ? std::uint64_t{1u} : std::uint64_t{rate_hz};
  const auto period_q8 = (std::uint64_t{kAdcClockHz} * 256u + rate / 2u) / rate;
  const auto div_q8 = period_q8 - 256u;
  if (div_q8 > 0xffffffu) {
    return {.integer = 0xffffu, .frac = 0xffu};
  }
  return {.integer = static_cast<std::uint16_t>(div_q8 >> 8u), .frac = static_cast<std::uint8_t>(div_q8 & 0xffu)};
}

// The four-entry sample FIFO, which DMA reads in free-running capture.
struct AdcFifoConfig {
  bool shift_8bit = false;      // drop to 8 bits, for byte-wide DMA
  bool dreq = true;             // raise DmaDreq::Adc while the FIFO holds `threshold` samples
  std::uint8_t threshold = 1u;  // 1..4, as the FIFO holds four; above 15 traps
  bool err_bit = false;         // flag a failed conversion in bit 15 of the sample
};

// RP2040 12-bit SAR ADC driver (channels 0..3 on GP26..GP29 + channel 4 temp sensor).
template <typename AtomicOps = mmio::Rp2040AtomicOps>
class Adc {
 public:
  using Regs = regs::svd::Adc<AtomicOps>;

  Adc() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : regs_(regs::svd::adc()) {}

  explicit Adc(Regs& regs) noexcept : regs_(regs) {}

  Adc(const Adc&) = delete;
  Adc& operator=(const Adc&) = delete;

  // Power on ADC and wait until internal staging completes (CS.READY == 1).
  // Caller must ensure RESET_ADC has been unreset beforehand.
  template <typename OnWait = adc_detail::NoOpWait>
  Adc& enable(OnWait&& on_wait = {}) noexcept {
    regs_.cs.write(Regs::Cs::En::enable());
    while (!regs_.cs.template read<typename Regs::Cs::Ready>()) {
      on_wait();
    }
    return *this;
  }

  Adc& set_temp_sensor_enabled(bool enabled) noexcept {
    if (enabled) {
      regs_.cs.template set<typename Regs::Cs::TsEn>();
    } else {
      regs_.cs.template clear<typename Regs::Cs::TsEn>();
    }
    return *this;
  }

  Adc& select_input(AdcInput input) noexcept {
    regs_.cs.modify(Regs::Cs::Ainsel::value(input));
    return *this;
  }

  AdcInput selected_input() const noexcept { return regs_.cs.template read<typename Regs::Cs::Ainsel>(); }

  // Configure GPIO 26..29 for analog input (disables digital IE, pulls, and funcsel).
  template <unsigned PinNum>
  static void init_analog_pin(GpioPin<PinNum, AtomicOps>& pin) noexcept {
    static_assert(pinmap::is_adc_pin(PinNum), "RP2040 ADC inputs are only on GPIO 26..29!");
    pin.set_function(GpioFunction::Null);
    pin.set_pulls(Pull::None);
    pin.set_input_enabled(false);
  }

  // Single blocking 12-bit conversion on the currently selected input.
  template <typename OnWait = adc_detail::NoOpWait>
  std::uint16_t read_raw(OnWait&& on_wait = {}) noexcept {
    regs_.cs.template set<typename Regs::Cs::StartOnce>();
    while (!regs_.cs.template read<typename Regs::Cs::Ready>()) {
      on_wait();
    }
    return static_cast<std::uint16_t>(regs_.result.template read<typename Regs::Result::Value>());
  }

  template <typename OnWait = adc_detail::NoOpWait>
  std::uint16_t read_input(AdcInput input, OnWait&& on_wait = {}) noexcept {
    select_input(input);
    return read_raw(on_wait);
  }

  // Convert raw 12-bit sample (0..4095) to millivolts (default ADC_VREF = 3300 mV).
  static constexpr std::uint32_t raw_to_millivolts(std::uint16_t raw, std::uint32_t vref_mv = 3300u) noexcept {
    return (static_cast<std::uint32_t>(raw) * vref_mv) / 4096u;
  }

  // Convert raw channel-4 sample to temperature in tenths of °C (e.g. 245 == 24.5 °C)
  // using RP2040 datasheet formula: T = 27 - (V - 0.706) / 0.001721.
  static constexpr std::int32_t raw_to_temp_c_x10(std::uint16_t raw, std::uint32_t vref_mv = 3300u) noexcept {
    const std::int64_t uv = (static_cast<std::int64_t>(raw) * static_cast<std::int64_t>(vref_mv) * 1000) / 4096;
    const std::int64_t delta_x10 = ((uv - 706'000) * 10) / 1721;
    return static_cast<std::int32_t>(270 - delta_x10);
  }

  // --- FIFO and free-running capture ---

  Adc& enable_fifo(const AdcFifoConfig& cfg = {}) noexcept {
    using Fcs = typename Regs::Fcs;
    // Writing the whole register also clears the sticky UNDER and OVER flags.
    regs_.fcs.write_raw(Fcs::En::value(true).shifted() | Fcs::Shift::value(cfg.shift_8bit).shifted() |
                        Fcs::Err::value(cfg.err_bit).shifted() | Fcs::DreqEn::value(cfg.dreq).shifted() |
                        Fcs::Thresh::value(cfg.threshold).shifted() | Fcs::Under::value(true).shifted() |
                        Fcs::Over::value(true).shifted());
    return *this;
  }

  Adc& disable_fifo() noexcept {
    regs_.fcs.write_raw(0u);
    return *this;
  }

  [[nodiscard]] unsigned fifo_level() const noexcept {
    return static_cast<unsigned>(regs_.fcs.template read<typename Regs::Fcs::Level>());
  }

  // True once a sample has been lost because the FIFO was full: capture was not being drained fast enough.
  [[nodiscard]] bool fifo_overflowed() const noexcept { return regs_.fcs.template read<typename Regs::Fcs::Over>(); }

  // Pops one sample; only meaningful when fifo_level() is not 0.
  [[nodiscard]] std::uint16_t fifo_get() noexcept { return static_cast<std::uint16_t>(regs_.fifo.read()); }

  // Waits for a conversion in progress to end, then empties the FIFO. Stop free running first.
  template <typename OnWait = adc_detail::NoOpWait>
  Adc& fifo_drain(OnWait&& on_wait = {}) noexcept {
    while (!regs_.cs.template read<typename Regs::Cs::Ready>()) {
      on_wait();
    }
    while (!regs_.fcs.template read<typename Regs::Fcs::Empty>()) {
      static_cast<void>(regs_.fifo.read());
    }
    return *this;
  }

  Adc& set_clkdiv(AdcClockDivider div) noexcept {
    regs_.div.write(Regs::Div::Int_::value(div.integer), Regs::Div::Frac::value(div.frac));
    return *this;
  }

  // Bit n enables input n; in free-running mode the ADC then takes them in turn, starting from the selected one. 0
  // turns round robin off. There are five inputs, so a mask above 0x1f traps.
  Adc& set_round_robin(std::uint8_t input_mask) noexcept {
    regs_.cs.modify(Regs::Cs::Rrobin::value(input_mask));
    return *this;
  }

  Adc& run_free_running(bool run) noexcept {
    if (run) {
      regs_.cs.template set<typename Regs::Cs::StartMany>();
    } else {
      regs_.cs.template clear<typename Regs::Cs::StartMany>();
    }
    return *this;
  }

  // The FIFO's address, the DMA source for capture.
  [[nodiscard]] std::uintptr_t fifo_data_addr() const noexcept { return reinterpret_cast<std::uintptr_t>(&regs_.fifo); }

  Regs& regs() noexcept { return regs_; }
  const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
