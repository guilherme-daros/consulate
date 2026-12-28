#include <cstdint>
#include <cstdio>

#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::pico::LedPin, rp2040::hal::GpioPin<26>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Reads ADC0 and the temperature sensor">,
                  info::Pins<"LED", rp2040::board::pico::LedPin>, info::Pins<"ADC0", rp2040::hal::GpioPin<26>>>;

int main() {
  stdio_init_all();

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  // Release ADC from reset, power it on, and enable the internal temp sensor
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();

  rp2040::hal::Adc adc;
  adc.enable();
  adc.set_temp_sensor_enabled(true);

  // Prepare GP26 (ADC0) as an analog input (disables digital IE & pulls)
  rp2040::hal::GpioPin<26> adc0_pin;
  adc.init_analog_pin(adc0_pin);

  rp2040::hal::Timer timer;
  std::uint32_t sample = 0;
  std::uint64_t next_sample_us = timer.now_us() + 1'000'000u;
  bool banner_printed = false;

  while (true) {
    if (!banner_printed && stdio_usb_connected()) {
      banner_printed = true;
      std::printf("\r\n=== Consulate pico-sdk 12-bit ADC Demo (On-Chip Temp + GP26/ADC0) ===\r\n");
    }

    const std::uint64_t now_us = timer.now_us();
    if (now_us >= next_sample_us) {
      next_sample_us = now_us + 1'000'000u;
      led.toggle();

      const std::uint16_t temp_raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
      const std::int32_t temp_c_x10 = adc.raw_to_temp_c_x10(temp_raw);
      const std::int32_t temp_whole = temp_c_x10 / 10;
      const std::int32_t temp_frac = (temp_c_x10 < 0 ? -temp_c_x10 : temp_c_x10) % 10;

      const std::uint16_t ch0_raw = adc.read_input(rp2040::hal::AdcInput::Ch0);
      const std::uint32_t ch0_mv = adc.raw_to_millivolts(ch0_raw);

      if (stdio_usb_connected()) {
        std::printf("sample #%lu | temp=%ld.%ld C (raw=%u) | GP26/ADC0=%lu mV (raw=%u)\r\n",
                    static_cast<unsigned long>(++sample), static_cast<long>(temp_whole), static_cast<long>(temp_frac),
                    temp_raw, static_cast<unsigned long>(ch0_mv), ch0_raw);
      } else {
        ++sample;
      }
    }

    tight_loop_contents();
  }
}
