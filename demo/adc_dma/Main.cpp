// ADC free-running capture into memory by DMA. Every line ends in ok or FAIL.
//   [t] 1000 samples of the temperature sensor at 10 ksps (should take 100 ms)
//   [f] 4096 samples of GP26 at the full 500 ksps (should take 8192 us)
//   [r] round robin: GP26 and the temperature sensor interleaved, 2 x 500 samples at 10 ksps total

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Adc.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;
using namespace std::chrono_literals;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};

using Dma = rp2040::hal::DmaChannel<0>;
using HwAdc = rp2040::hal::Adc<rp2040::HwAtomicOps>;
using rp2040::hal::AdcInput;

unsigned g_failures = 0u;
std::array<std::uint16_t, 4096> g_samples;

void check_range(const char* what, std::int64_t got, std::int64_t low, std::int64_t high) {
  const auto ok = got >= low && got <= high;
  g_failures += ok ? 0u : 1u;
  io::println("  {}: {} (want {}..{}) {}", what, got, low, high, ok ? "ok" : "FAIL");
}

// Fills `out` from the ADC at `rate_hz` and returns how long it took.
std::uint64_t capture(std::span<std::uint16_t> out, std::uint32_t rate_hz, AdcInput first, std::uint8_t round_robin) {
  auto adc = rp2040::hal::Adc{};
  adc.select_input(first).set_round_robin(round_robin);
  adc.set_clkdiv(rp2040::hal::adc_divider_for_rate(rate_hz));
  adc.fifo_drain().enable_fifo();

  auto dma = Dma{};
  auto cfg = Dma::default_config();
  cfg.data_size = rp2040::hal::DmaDataSize::SizeHalfword;
  cfg.incr_read = false;
  cfg.dreq = rp2040::hal::DmaDreq::Adc;
  dma.start_transfer(adc.fifo_data_addr(), reinterpret_cast<std::uintptr_t>(out.data()),
                     static_cast<std::uint32_t>(out.size()), cfg);

  const auto timer = rp2040::hal::Timer{};
  const auto start = timer.now_us();
  adc.run_free_running(true);
  while (dma.is_busy() && timer.now_us() - start < 1'000'000u) {
  }
  const auto took = timer.now_us() - start;
  adc.run_free_running(false);
  check_range("FIFO overflows", adc.fifo_overflowed() ? 1 : 0, 0, 0);
  adc.fifo_drain().disable_fifo().set_round_robin(0u);
  return took;
}

std::uint32_t average(std::span<const std::uint16_t> samples, std::size_t first, std::size_t step) {
  auto sum = std::uint32_t{0u};
  auto count = std::uint32_t{0u};
  for (auto i = first; i < samples.size(); i += step) {
    sum += samples[i];
    ++count;
  }
  return sum / count;
}

void run_temperature() {
  g_failures = 0u;
  const auto out = std::span{g_samples}.first<1000>();
  const auto took = capture(out, 10'000u, AdcInput::TempSensor, 0u);
  check_range("time (us)", static_cast<std::int64_t>(took), 99'500, 100'500);
  const auto temp = HwAdc::raw_to_temp_c_x10(static_cast<std::uint16_t>(average(out, 0u, 1u)));
  check_range("temperature (tenths of C)", temp, 0, 600);
  io::println("temperature: {} failures", g_failures);
}

void run_full_rate() {
  g_failures = 0u;
  const auto took = capture(g_samples, rp2040::hal::kAdcMaxSampleRate, AdcInput::Ch0, 0u);
  check_range("time (us)", static_cast<std::int64_t>(took), 8150, 8250);
  const auto mv = HwAdc::raw_to_millivolts(static_cast<std::uint16_t>(average(g_samples, 0u, 1u)));
  io::println("  GP26 average: {} mV", mv);
  io::println("full rate: {} failures", g_failures);
}

void run_round_robin() {
  g_failures = 0u;
  const auto out = std::span{g_samples}.first<1000>();
  const auto took = capture(out, 10'000u, AdcInput::Ch0, 0b10001u);
  check_range("time (us)", static_cast<std::int64_t>(took), 99'500, 100'500);
  const auto mv = HwAdc::raw_to_millivolts(static_cast<std::uint16_t>(average(out, 0u, 2u)));
  io::println("  GP26 average: {} mV", mv);
  const auto temp = HwAdc::raw_to_temp_c_x10(static_cast<std::uint16_t>(average(out, 1u, 2u)));
  check_range("temperature from the odd samples (tenths of C)", temp, 0, 600);
  io::println("round robin: {} failures", g_failures);
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::hal::GpioPin<26>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Checks ADC capture by DMA">, info::Pins<"LED", rp2040::board::StatusLedPin>,
                  info::Pins<"ADC0", rp2040::hal::GpioPin<26>>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Dma>();
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Adc>();
  auto adc = rp2040::hal::Adc{};
  adc.enable().set_temp_sensor_enabled(true);
  auto adc_pin = rp2040::hal::GpioPin<26>{};
  adc.init_analog_pin(adc_pin);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto commands = io::CommandTable{
      io::Command{"t", "temperature sensor at 10 ksps",
                  [] {
                    run_temperature();
                  }},
      io::Command{"f", "GP26 at 500 ksps",
                  [] {
                    run_full_rate();
                  }},
      io::Command{"r", "round robin GP26 + temperature",
                  [] {
                    run_round_robin();
                  }},
      io::HelpCommand{"h"},
  };

  auto link = io::EdgeDetector{};
  auto heartbeat = consulate::time::Periodic{250ms, timer.now_us()};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      greet_at = timer.now_us() + kSettleUs;
    }
    if (!connected || greet_at != 0u) {
      while (usb.read_byte()) {
      }
    } else {
      commands.poll(usb);
    }
    if (connected && greet_at != 0u && timer.now_us() >= greet_at) {
      greet_at = 0u;
      io::println();
      io::println("=== Consulate ADC DMA Demo ===");
      commands.print_help();
    }
    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
