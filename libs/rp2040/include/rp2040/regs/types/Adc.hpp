#ifndef CONSULATE_RP2040_REGS_TYPES_ADC_HPP
#define CONSULATE_RP2040_REGS_TYPES_ADC_HPP

#include <cstddef>
#include <cstdint>

// What the ADC register values mean.

namespace rp2040::regs {

enum class AdcInput : std::uint32_t {
  Ch0 = 0,         // GP26
  Ch1 = 1,         // GP27
  Ch2 = 2,         // GP28
  Ch3 = 3,         // GP29
  TempSensor = 4,  // On-chip temperature sensor
};

}  // namespace rp2040::regs

#endif
