// What the chip can count by itself: a signal on a pin (PWM input), clocks put on a pin, and reads of flash that the
// cache answered.
//   [p] PWM input on GP21: edges, duty cycle and overflow. The pin's own pull resistors make the signal.
//   [c] clock output on GP21: slow clocks, counted by reading the pin
//   [j] clock output on GP21 at MHz speeds, measured by the frequency counter; needs a jumper from GP20 to GP21
//   [x] flash cache: exact hits and misses, and a loop with an empty and a full cache
// Nothing else may be connected to GP20 and GP21. Every line ends in ok or FAIL, and each command finishes with the
// number of failures.

#include <array>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/ClockOutput.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Pwm.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/XipCache.hpp"
#include "rp2040/usb/UsbSerial.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;
namespace hal = rp2040::hal;
using namespace std::chrono_literals;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};  // the host may echo the banner back before it sets up the port
constexpr auto kSysHz = rp2040::board::pico::kDefaultSysClockHz;
constexpr auto kClockInPin = 20u;
constexpr auto kSignalPin = 21u;

unsigned g_failures = 0u;

void check(const char* what, std::uint32_t got, std::uint32_t want, std::uint32_t tolerance = 0u) {
  const auto ok = (got > want ? got - want : want - got) <= tolerance;
  g_failures += ok ? 0u : 1u;
  io::println("  {}: {} (want {} +-{}) {}", what, got, want, tolerance, ok ? "ok" : "FAIL");
}

void check_true(const char* what, bool ok) {
  g_failures += ok ? 0u : 1u;
  io::println("  {} {}", what, ok ? "ok" : "FAIL");
}

// --- PWM input ---

// The pin changes in under a microsecond with a pull resistor of about 50 kOhm, so hold each level for longer.
constexpr auto kLevelUs = std::uint64_t{10u};

void run_pwm_input() {
  const auto timer = hal::Timer{};
  auto input = hal::PwmInput<kSignalPin>{};
  g_failures = 0u;

  const auto pulse = [&](unsigned times) {
    for (auto i = 0u; i < times; ++i) {
      input.pin().set_pulls(hal::Pull::Up);
      timer.busy_wait_us(kLevelUs);
      input.pin().set_pulls(hal::Pull::Down);
      timer.busy_wait_us(kLevelUs);
    }
  };
  // 65536 can never be a count, so an unexpected overflow is a failure.
  const auto stop = [&] {
    const auto count = input.stop();
    return count ? std::uint32_t{*count} : 0x10000u;
  };

  input.init(hal::Pull::Down);
  timer.busy_wait_us(kLevelUs);
  input.start_rising_edges();
  pulse(1000u);
  check("rising edges in 1000 pulses", stop(), 1000u);
  input.start_falling_edges();
  pulse(500u);
  check("falling edges in 500 pulses", stop(), 500u);

  constexpr auto kDiv = std::uint8_t{100u};
  constexpr auto kWindowUs = 10'000u;
  static_assert(kWindowUs < hal::pwm_max_window_us(kDiv, kSysHz));
  const auto duty = [&](std::uint32_t high_us) {
    const auto quiet = hal::ScopedIrqDisable{};
    input.pin().set_pulls(high_us == 0u ? hal::Pull::Down : hal::Pull::Up);
    timer.busy_wait_us(kLevelUs);
    input.start_high_time(kDiv);
    timer.busy_wait_us(high_us);
    input.pin().set_pulls(high_us == kWindowUs ? hal::Pull::Up : hal::Pull::Down);
    timer.busy_wait_us(kWindowUs - high_us);
    return hal::pwm_duty_permille(stop(), kDiv, kWindowUs, kSysHz);
  };
  check("duty cycle, always low (1/1000)", duty(0u), 0u);
  check("duty cycle, high for 1/4", duty(kWindowUs / 4u), 250u, 3u);
  check("duty cycle, always high", duty(kWindowUs), 1000u, 3u);

  input.pin().set_pulls(hal::Pull::Down);
  timer.busy_wait_us(kLevelUs);
  input.start_rising_edges();
  pulse(100u);
  check("rising edges after a duty cycle", stop(), 100u);  // the divider of 100 leaves nothing behind

  input.pin().set_pulls(hal::Pull::Up);
  timer.busy_wait_us(kLevelUs);
  input.start_high_time(1u);
  timer.busy_wait_us(1000u);  // 125000 cycles do not fit in 16 bits
  check_true("a count that does not fit is reported", !input.stop().has_value());

  input.pin().set_pulls(hal::Pull::None);
  input.pin().deinit();
  io::println("PWM input: {} failures", g_failures);
}

// --- Clock outputs ---

template <typename Pin>
std::uint32_t count_rising(const Pin& pin, std::uint32_t window_us) {
  const auto timer = hal::Timer{};
  timer.busy_wait_us(2000u);  // the period that was running when the clock was changed may still have to end
  const auto quiet = hal::ScopedIrqDisable{};
  const auto start = timer.now_us_32();
  auto edges = std::uint32_t{0u};
  auto last = pin.read_in();
  while (timer.now_us_32() - start < window_us) {
    const auto now = pin.read_in();
    edges += (now && !last) ? 1u : 0u;
    last = now;
  }
  return edges;
}

void run_clock_output() {
  auto output = hal::ClockOutput<kSignalPin>{};
  g_failures = 0u;

  output.start(hal::GpoutSrc::Xosc, 12'000u);
  check("12 MHz crystal / 12000, edges in 50 ms", count_rising(output.pin(), 50'000u), 50u, 1u);
  output.start(hal::GpoutSrc::ClkSys, 62'500u);
  check("125 MHz clk_sys / 62500, edges in 50 ms", count_rising(output.pin(), 50'000u), 100u, 1u);
  output.start(hal::GpoutSrc::ClkRtc, 7u, 128u);
  check("46875 Hz clk_rtc / 7.5, edges in 40 ms", count_rising(output.pin(), 40'000u), 250u, 1u);
  output.stop();
  check("edges after stop()", count_rising(output.pin(), 10'000u), 0u);
  output.pin().deinit();
  io::println("clock output: {} failures", g_failures);
}

bool has_jumper(hal::GpioPin<kClockInPin>& clock_in) {
  const auto timer = hal::Timer{};
  auto drive = hal::GpioPin<kSignalPin>{};
  auto follows = true;
  // Pulled the other way each time, so a loose pin does not look connected.
  for (const auto high : std::array{true, false, true, false}) {
    clock_in.init_input(high ? hal::Pull::Down : hal::Pull::Up);
    drive.init_output(high);
    timer.busy_wait_us(kLevelUs);
    follows = follows && clock_in.read_in() == high;
  }
  drive.deinit();
  clock_in.init_input();
  return follows;
}

void run_fast_clocks() {
  const auto clocks = hal::Clocks{};
  auto clock_in = hal::GpioPin<kClockInPin>{};
  g_failures = 0u;

  if (!has_jumper(clock_in)) {
    io::println("no jumper from GP20 to GP21: nothing checked");
    return;
  }
  clock_in.set_function(hal::GpioFunction::Gpck);
  {
    auto output = hal::ClockOutput<kSignalPin>{};
    // 0 if there is no clock on GP20 after all. The measurement itself takes a millisecond.
    const auto measure = [&] {
      const auto timer = hal::Timer{};
      const auto start = timer.now_us_32();
      return clocks.measure_khz(hal::Fc0Src::Gpin0, hal::kDefaultXoscHz / 1000u, 10u, [&] {
        return timer.now_us_32() - start < 100'000u;
      });
    };
    output.start(hal::GpoutSrc::Xosc, 12u);
    check("crystal / 12, kHz", measure(), 1000u, 2u);
    output.start(hal::GpoutSrc::ClkSys, 5u);
    check("clk_sys / 5, kHz", measure(), 25'000u, 25u);
    output.set_divider(10u);
    check("clk_sys / 10, changed while running, kHz", measure(), 12'500u, 13u);
    output.start(hal::GpoutSrc::PllUsb, 7u, 128u);
    check("pll_usb / 7.5, kHz", measure(), 6400u, 7u);
    output.stop().pin().deinit();
  }
  clock_in.deinit();
  io::println("fast clock output: {} failures", g_failures);
}

// --- Flash cache ---

alignas(8) constexpr auto kFlashData = std::array<std::uint32_t, 2>{0x12345678u, 0x9abcdef0u};

struct CacheSteps {
  hal::XipCounts first;
  hal::XipCounts second;
  hal::XipCounts other_half;
  hal::XipCounts invalidated;
  hal::XipCounts other_half_invalidated;
};

// In RAM, with everything it calls: reading this code from flash would count too.
[[gnu::noinline, gnu::flatten, gnu::section(".time_critical.counters.cache_steps")]] void cache_steps(
    CacheSteps& steps, const volatile std::uint32_t* data) {
  const auto quiet = hal::ScopedIrqDisable{};
  const auto cache = hal::XipCache{};
  cache.flush();
  cache.reset_counters();
  static_cast<void>(data[0]);
  steps.first = cache.counts();
  static_cast<void>(data[0]);
  steps.second = cache.counts();
  static_cast<void>(data[1]);
  steps.other_half = cache.counts();
  cache.invalidate(const_cast<const std::uint32_t*>(data));
  static_cast<void>(data[0]);
  steps.invalidated = cache.counts();
  static_cast<void>(data[1]);
  steps.other_half_invalidated = cache.counts();
}

[[gnu::noinline]] std::uint32_t loop_in_flash(std::uint32_t rounds) {
  auto value = std::uint32_t{1u};
  for (auto i = 0u; i < rounds; ++i) {
    value = value * 1'664'525u + 1'013'904'223u;
    asm volatile("" : "+r"(value));  // keeps the loop
  }
  return value;
}

// Out of line, so that both runs are the same code.
[[gnu::noinline]] hal::XipCounts measure_loop(bool flush_first) {
  const auto quiet = hal::ScopedIrqDisable{};
  const auto cache = hal::XipCache{};
  if (flush_first) {
    cache.flush();
  }
  cache.reset_counters();
  loop_in_flash(1000u);
  return cache.counts();
}

void run_cache() {
  g_failures = 0u;
  auto steps = CacheSteps{};
  cache_steps(steps, kFlashData.data());
  const auto check_counts = [](const char* what, const hal::XipCounts& got, std::uint32_t hits, std::uint32_t misses) {
    const auto ok = got.hits == hits && got.misses() == misses;
    g_failures += ok ? 0u : 1u;
    io::println("  {}: {} hits, {} misses (want {}, {}) {}", what, got.hits, got.misses(), hits, misses,
                ok ? "ok" : "FAIL");
  };
  check_counts("first read after a flush", steps.first, 0u, 1u);
  check_counts("the same word again", steps.second, 1u, 1u);
  check_counts("the other half of the line", steps.other_half, 1u, 2u);
  check_counts("after invalidate()", steps.invalidated, 1u, 3u);
  check_counts("and its other half", steps.other_half_invalidated, 1u, 4u);

  const auto cold = measure_loop(true);
  const auto warm = measure_loop(false);
  io::println("  loop, empty cache: {} accesses, {} misses, {}/1000 hits", cold.accesses, cold.misses(),
              cold.hit_permille());
  io::println("  loop, full cache:  {} accesses, {} misses, {}/1000 hits", warm.accesses, warm.misses(),
              warm.hit_permille());
  check_true("a full cache misses less", warm.misses() < cold.misses());
  check_true("a loop hits at least 99% of the time", warm.hit_permille() >= 990u);
  io::println("flash cache: {} failures", g_failures);
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Checks PWM input, clock outputs and the flash cache counters">,
                                     info::Pins<"clock in: jumper to GP21 for [j]|clock out, PWM in",
                                                hal::GpioPin<kClockInPin>, hal::GpioPin<kSignalPin>>,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  auto timer = hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  // At reset GP20 is pulled down. With the jumper in place that would hold GP21 against its own pull-up.
  hal::GpioPin<kClockInPin>{}.set_pulls(hal::Pull::None);

  auto commands = io::CommandTable{
      io::Command{"p", "check PWM input (no wiring)",
                  [] {
                    run_pwm_input();
                  }},
      io::Command{"c", "check slow clock outputs (no wiring)",
                  [] {
                    run_clock_output();
                  }},
      io::Command{"j", "check fast clock outputs (jumper GP20 - GP21)",
                  [] {
                    run_fast_clocks();
                  }},
      io::Command{"x", "check the flash cache counters",
                  [] {
                    run_cache();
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
      io::println("=== Consulate Counters Demo ===");
      commands.print_help();
    }
    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
