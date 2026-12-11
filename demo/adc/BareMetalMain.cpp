#include <cstdint>

#include "consulate/io/Format.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal 12-bit SAR ADC (On-Chip Temp + GP26/ADC0) + USB CDC demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

int main() {
  rp2040::usb::UsbSerial usb;

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  // Release ADC from reset, power it on, and enable the internal temp sensor.
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();

  rp2040::hal::Adc adc;
  adc.enable();
  adc.set_temp_sensor_enabled(true);

  // Prepare GP26 (ADC0) as an analog input (disables digital IE & pulls).
  rp2040::hal::GpioPin<26> adc0_pin;
  adc.init_analog_pin(adc0_pin);

  rp2040::hal::Timer timer;
  std::uint32_t sample = 0u;
  std::uint64_t next_sample_us = timer.now_us() + 1'000'000u;
  bool was_connected = false;

  while (true) {
    usb.poll();

    const bool connected = usb.connected();
    if (connected && !was_connected) {
      was_connected = true;
      io::println();
      io::println("=== Consulate Bare-Metal 12-bit ADC Demo (On-Chip Temp + GP26/ADC0) ===");
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    const std::uint64_t now_us = timer.now_us();
    if (now_us >= next_sample_us) {
      next_sample_us = now_us + 1'000'000u;
      led.toggle();

      const std::uint16_t temp_raw = adc.read_input(rp2040::hal::AdcInput::TempSensor);
      const std::int32_t temp_c_x10 = adc.raw_to_temp_c_x10(temp_raw);

      const std::uint16_t ch0_raw = adc.read_input(rp2040::hal::AdcInput::Ch0);
      const std::uint32_t ch0_mv = adc.raw_to_millivolts(ch0_raw);
      ++sample;

      if (connected) {
        io::println("sample #{} | temp={} C (raw={}) | GP26/ADC0={} mV (raw={})", sample, io::Fixed<1>{temp_c_x10},
                    temp_raw, ch0_mv, ch0_raw);
      }
    }
  }
}
