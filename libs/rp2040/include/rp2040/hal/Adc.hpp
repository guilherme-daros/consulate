#ifndef CONSULATE_RP2040_HAL_ADC_HPP
#define CONSULATE_RP2040_HAL_ADC_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/Adc.hpp"

namespace rp2040::hal {

using regs::AdcInput;

namespace adc_detail {
struct NoOpWait {
  constexpr void operator()() const noexcept {}
};
}  // namespace adc_detail

// RP2040 12-bit SAR ADC driver (channels 0..3 on GP26..GP29 + channel 4 temp sensor).
template <typename AtomicOps = mmio::Rp2040AtomicOps>
class Adc {
 public:
  using Regs = regs::Adc<AtomicOps>;

  Adc() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : regs_(regs::adc()) {}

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
    regs_.cs.modify(Regs::Cs::AinSel::value(input));
    return *this;
  }

  AdcInput selected_input() const noexcept { return regs_.cs.template read<typename Regs::Cs::AinSel>(); }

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

  Regs& regs() noexcept { return regs_; }
  const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
