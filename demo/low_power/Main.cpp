#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/CorePark.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/LowPower.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Pwm.hpp"
#include "rp2040/hal/Rtc.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Low power demo. USB serial commands:
//   [s] sleep 5 s, woken by an RTC alarm
//   [g] sleep until GP14 is pulled low (button to GND), woken by the pin interrupt
//   [d] dormant (crystal stopped) until GP14 is pulled low
//   [t] does sleep really stop the clocks? Two 5 s naps with the LED blinked by PWM hardware, no CPU involved:
//       first with the PWM clock kept on (LED keeps blinking), then gated (LED freezes, on or off). If it still blinks
//       in the second nap something kept the clocks running: core 1 awake, or DMA busy.
// The next three start core 1 on busy work and then take one gated nap (PWM clock off), so the LED tells the result:
//   [b] nothing done about core 1: the LED should KEEP BLINKING (a busy core holds the clocks on)
//   [p] core 1 asked over the FIFO to park (hal::CorePark): the LED should FREEZE, and core 1 carries on afterwards
//   [r] core 1 reset before the nap and launched again after: the LED should FREEZE
// Every mode unplugs USB, drops to the 12 MHz crystal with both PLLs off, and replugs after waking: reopen the serial
// terminal to read what happened. The LED blinks while awake and is off while asleep.

namespace {

constexpr unsigned kWakePin = 14u;
// A host tty can echo what we print back to us until the terminal program has put it in raw mode, and our own text
// contains command letters ("Demo" would start dormant). So say nothing, and ignore input, until the port has settled.
constexpr auto kSettleUs = std::uint64_t{500'000u};

volatile bool g_woke = false;

void on_rtc_irq() {
  auto rtc = rp2040::hal::Rtc{};
  rtc.disable_alarm();  // the alarm interrupt is level-triggered
  g_woke = true;
}

void on_pin_irq() {
  auto port = rp2040::hal::GpioPort{};
  port.dispatch_irqs([](rp2040::hal::GpioIrqEvent) {
    g_woke = true;
  });
}

// PWM at 2 Hz from the 12 MHz crystal: 12 MHz / 255 / 23529.
constexpr auto kBlinkWrap = std::uint16_t{23528u};

// Core 1's busy work: counts, and offers to park between steps.
volatile std::uint32_t g_core1_ticks = 0u;
rp2040::hal::Core1Stack<512> g_core1_stack;

void core1_main() {
  auto park = rp2040::hal::CorePark{};
  for (;;) {
    g_core1_ticks = g_core1_ticks + 1u;
    park.poll();
  }
}

enum class Mode : std::uint8_t { None, SleepRtc, SleepPin, Dormant, ClockCheck, Core1Busy, Core1Park, Core1Reset };

const char* name(Mode mode) {
  switch (mode) {
    case Mode::SleepRtc:
      return "sleep (RTC alarm)";
    case Mode::SleepPin:
      return "sleep (GP14)";
    case Mode::Dormant:
      return "dormant (GP14)";
    case Mode::ClockCheck:
      return "clock check (two naps)";
    case Mode::Core1Busy:
      return "sleep with core 1 busy (LED should have kept blinking)";
    case Mode::Core1Park:
      return "sleep with core 1 parked (LED should have frozen)";
    case Mode::Core1Reset:
      return "sleep with core 1 reset (LED should have frozen)";
    case Mode::None:
      break;
  }
  return "nothing yet";
}

using Led = rp2040::board::StatusLed<rp2040::HwAtomicOps>;
using Button = rp2040::hal::GpioPin<kWakePin>;

void discard_input(rp2040::usb::UsbSerial& usb) {
  while (usb.read_byte()) {
  }
}

// Gives the last of the output 100 ms to get out.
void flush(rp2040::usb::UsbSerial& usb) {
  const auto timer = rp2040::hal::Timer{};
  usb.flush();
  const auto drain_until = timer.now_us() + 100'000u;
  while (timer.now_us() < drain_until) {
    usb.poll();
  }
}

void busy_wait(std::uint64_t us) {
  const auto timer = rp2040::hal::Timer{};
  const auto until = timer.now_us() + us;
  while (timer.now_us() < until) {
  }
}

// Is core 1 getting through its loop right now?
[[nodiscard]] bool core1_is_running() {
  const auto before = g_core1_ticks;
  busy_wait(10'000u);
  return g_core1_ticks != before;
}

// Seconds within the current hour: good enough for a demo nap, and meaningless after dormant (the RTC stops).
[[nodiscard]] std::uint32_t seconds_between(const auto& before, const auto& after) {
  if (!before || !after) {
    return 0u;
  }
  return static_cast<std::uint32_t>((after->min * 60 + after->sec + 3600 - (before->min * 60 + before->sec)) % 3600);
}

// The LED blinked by PWM hardware, no CPU involved.
class Blinker {
 public:
  void start() {
    pwm_.init({.wrap = kBlinkWrap, .div_int = 255u});
    pwm_.set_level(kBlinkWrap / 2u);
  }
  void stop() { pwm_.set_enabled(false); }

 private:
  rp2040::hal::PwmOutput<rp2040::board::kStatusLedPin> pwm_{rp2040::hal::kUnowned};  // main()'s `led` owns it
};

// Takes the naps. The clocks have to be down to the crystal already.
class Sleeper {
 public:
  Sleeper(Led& led, Button& button) : led_{led}, button_{button} {}

  // What became of core 1 in the last nap that had it running; nullptr if none did.
  [[nodiscard]] const char* core1_report() const { return core1_report_; }

  void run_from_xosc() { power_.run_from_xosc(); }
  void restore_clocks() { power_.restore_clocks(); }

  void nap(Mode mode) {
    switch (mode) {
      case Mode::SleepRtc:
        nap_until_alarm(rp2040::hal::kWakeOnRtc);
        break;
      case Mode::ClockCheck:
        check_clocks();
        break;
      case Mode::Core1Busy:
      case Mode::Core1Park:
      case Mode::Core1Reset:
        nap_with_core1(mode);
        break;
      case Mode::SleepPin:
        nap_until_pin();
        break;
      case Mode::Dormant:
        power_.dormant_until(button_, rp2040::hal::IrqEvent::EdgeFall);
        break;
      case Mode::None:
        break;
    }
  }

 private:
  void nap_until_alarm(rp2040::hal::SleepClocks keep) {
    g_woke = false;
    auto rtc = rp2040::hal::Rtc{};
    const auto nvic = rp2040::hal::Nvic{};
    const auto now = rtc.get_datetime();
    const auto target = static_cast<std::uint8_t>(((now ? now->sec : 0u) + 5u) % 60u);
    (void)rtc.set_alarm(rp2040::hal::RtcAlarm{.sec = target});
    nvic.enable<rp2040::hal::Irq::Rtc>();
    power_.sleep_until(keep, [] {
      return g_woke;
    });
    nvic.disable<rp2040::hal::Irq::Rtc>();
  }

  void nap_until_pin() {
    const auto nvic = rp2040::hal::Nvic{};
    button_.set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, true);
    nvic.enable<rp2040::hal::Irq::IoBank0>();
    // The RTC clock stays on too, so the time asleep can be reported.
    power_.sleep_until(rp2040::hal::kWakeOnGpio | rp2040::hal::kWakeOnRtc, [] {
      return g_woke;
    });
    nvic.disable<rp2040::hal::Irq::IoBank0>();
    button_.set_irq_enabled(rp2040::hal::IrqEvent::EdgeFall, false);
  }

  void check_clocks() {
    auto blinker = Blinker{};
    blinker.start();
    nap_until_alarm(rp2040::hal::kWakeOnRtc | rp2040::hal::kKeepPwm);  // control: should keep blinking

    led_.init(/*initial_on=*/false);  // 2 s dark between the two naps
    busy_wait(2'000'000u);

    blinker.start();
    nap_until_alarm(rp2040::hal::kWakeOnRtc);  // gated: should freeze
    blinker.stop();
    led_.init(/*initial_on=*/false);
  }

  // One nap with the PWM clock gated while core 1 is busy, handled the way `mode` says. Leaves core 1 in the bootrom.
  void nap_with_core1(Mode mode) {
    core1_report_ = nullptr;
    if (!multicore_.launch_core1(core1_main, g_core1_stack.span()).has_value() || !core1_is_running()) {
      core1_report_ = "core 1 did not start";
      multicore_.reset_core1();
      return;
    }
    if (mode == Mode::Core1Park && !park_core1()) {
      core1_report_ = "core 1 did not answer the park request";
      multicore_.reset_core1();
      return;
    }
    if (mode == Mode::Core1Reset) {
      multicore_.reset_core1();
    }

    auto blinker = Blinker{};
    blinker.start();
    nap_until_alarm(rp2040::hal::kWakeOnRtc);
    blinker.stop();
    led_.init(/*initial_on=*/false);

    if (mode == Mode::Core1Park) {
      park_.resume();
    } else if (mode == Mode::Core1Reset) {
      (void)multicore_.launch_core1(core1_main, g_core1_stack.span());
    }
    core1_report_ = core1_is_running() ? "core 1 is running again" : "core 1 did NOT come back";
    multicore_.reset_core1();  // back to the bootrom, so the other naps are not affected
  }

  [[nodiscard]] bool park_core1() {
    const auto timer = rp2040::hal::Timer{};
    const auto deadline = timer.now_us() + 100'000u;
    return park_.request([&] {
      return timer.now_us() < deadline;
    });
  }

  Led& led_;
  Button& button_;
  rp2040::hal::LowPower<rp2040::HwAtomicOps> power_{};
  rp2040::hal::Multicore<rp2040::HwAtomicOps> multicore_{};
  rp2040::hal::CorePark<rp2040::hal::SioFifo<rp2040::HwAtomicOps>> park_{};
  const char* core1_report_ = nullptr;
};

[[nodiscard]] constexpr bool uses_core1(Mode mode) {
  return mode == Mode::Core1Busy || mode == Mode::Core1Park || mode == Mode::Core1Reset;
}

void print_last_nap(Mode last, std::uint32_t slept_seconds, const char* core1_report) {
  if (last == Mode::Dormant) {
    io::println("Woke from {}.", name(last));
  } else if (last != Mode::None) {
    io::println("Woke from {} after about {} s.", name(last), slept_seconds);
  }
  if (core1_report != nullptr && uses_core1(last)) {
    io::println("{}.", core1_report);
  }
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::hal::GpioPin<kWakePin>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Sleep and dormant modes, woken by the RTC or a pin">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>,
                                     info::Pins<"GND: wake up", rp2040::hal::GpioPin<kWakePin>>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto button = Button{};
  button.init_input(rp2040::hal::Pull::Up).set_hysteresis(true);

  auto rtc = rp2040::hal::Rtc{};
  (void)rtc.init();
  (void)rtc.set_datetime({.year = 2026u, .month = 1u, .day = 1u, .dotw = 4u, .hour = 0u, .min = 0u, .sec = 0u});

  const auto nvic = rp2040::hal::Nvic{};
  nvic.set_handler<rp2040::hal::Irq::Rtc>(on_rtc_irq);
  nvic.set_handler<rp2040::hal::Irq::IoBank0>(on_pin_irq);

  auto sleeper = Sleeper{led, button};
  auto last = Mode::None;
  auto slept_seconds = std::uint32_t{0u};
  auto link = io::EdgeDetector{};
  auto heartbeat = time::Periodic{250ms, timer.now_us()};

  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  const auto run = [&](Mode mode) {
    io::println("Entering {}. USB unplugs now; reopen the terminal after waking.", name(mode));
    if (mode == Mode::ClockCheck) {
      io::println("Watch the LED: 5 s blinking (control), 2 s off, then 5 s that should be frozen.");
    }
    flush(usb);
    usb.disconnect();
    led.off();
    const auto before = rtc.get_datetime();
    sleeper.run_from_xosc();
    g_woke = false;
    sleeper.nap(mode);
    sleeper.restore_clocks();
    slept_seconds = seconds_between(before, rtc.get_datetime());
    last = mode;
    discard_input(usb);  // whatever was queued before the nap must not start another one
    usb.reconnect();
  };

  auto commands = io::CommandTable{
      io::Command{"s", "sleep 5 s (RTC alarm)",
                  [&] {
                    run(Mode::SleepRtc);
                  }},
      io::Command{"g", "sleep until GP14 goes low",
                  [&] {
                    run(Mode::SleepPin);
                  }},
      io::Command{"d", "dormant until GP14 goes low",
                  [&] {
                    run(Mode::Dormant);
                  }},
      io::Command{"t", "check that sleep stops the clocks (watch the LED)",
                  [&] {
                    run(Mode::ClockCheck);
                  }},
      io::Command{"b", "core 1 busy, nothing done (LED keeps blinking)",
                  [&] {
                    run(Mode::Core1Busy);
                  }},
      io::Command{"p", "core 1 parked over the FIFO (LED freezes)",
                  [&] {
                    run(Mode::Core1Park);
                  }},
      io::Command{"r", "core 1 reset and relaunched (LED freezes)",
                  [&] {
                    run(Mode::Core1Reset);
                  }},
      io::HelpCommand{"h"},
  };

  while (true) {
    usb.poll();

    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      greet_at = timer.now_us() + kSettleUs;
    }

    if (!connected || greet_at != 0u) {
      discard_input(usb);
    } else {
      commands.poll(usb);
    }

    if (connected && greet_at != 0u && timer.now_us() >= greet_at) {
      greet_at = 0u;
      io::println();
      io::println("=== Consulate Low Power Demo ===");
      print_last_nap(last, slept_seconds, sleeper.core1_report());
      commands.print_help();
    }

    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
