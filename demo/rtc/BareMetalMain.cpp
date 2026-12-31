#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/sync/RingBuffer.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Rtc.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 Real-Time Clock (RTC) + Hardware Alarm IRQ demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

sync::RingBuffer<rp2040::hal::DateTime, 8> g_alarm_events;

constexpr const char* kDayNames[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

void on_rtc_irq() {
  rp2040::hal::Rtc rtc;
  rtc.disable_alarm();
  rtc.enable_alarm();
  if (const auto now = rtc.get_datetime()) {
    (void)g_alarm_events.try_push(*now);
  }
  rp2040::board::pico::OnboardLed led{rp2040::hal::kUnowned};  // main() owns it
  led.toggle();
}

void write_datetime(const rp2040::hal::DateTime& dt) {
  io::print("{:04}-{:02}-{:02} {} {:02}:{:02}:{:02}", dt.year, dt.month, dt.day, kDayNames[dt.dotw % 7u], dt.hour,
            dt.min, dt.sec);
}

void print_time(const auto& rtc, std::uint32_t alarm_count, bool led_on) {
  if (const auto dt = rtc.get_datetime()) {
    io::print("RTC: ");
    write_datetime(*dt);
    io::println(" | alarms={} | LED={}", alarm_count, led_on ? "ON" : "OFF");
  }
}

// Counts the alarms that went off, and says so if somebody is there to read it.
void report_alarms(std::uint32_t& alarm_count, bool connected) {
  while (const auto ev = g_alarm_events.try_pop()) {
    ++alarm_count;
    if (connected) {
      io::print("*** RTC ALARM #{} FIRED at ", alarm_count);
      write_datetime(*ev);
      io::println(" ***");
    }
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Real-time clock with an alarm interrupt">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;
  rp2040::usb::UsbSerial usb;

  // Initialize hardware RTC from live CLK_RTC (46,875 Hz by default).
  rp2040::hal::Rtc rtc;
  const std::uint32_t rtc_hz = rp2040::hal::Clocks{}.rtc_clock_hz();
  (void)rtc.init(rtc_hz != 0u ? rtc_hz : rp2040::hal::kDefaultClkRtcHz);

  // Set initial calendar time to 2026-12-10 15:20:50 (Thu) so the :00 repeating alarm fires in 10s.
  constexpr rp2040::hal::DateTime kStartTime{
      .year = 2026u,
      .month = 12u,
      .day = 10u,
      .dotw = 4u,
      .hour = 15u,
      .min = 20u,
      .sec = 50u,
  };
  (void)rtc.set_datetime(kStartTime);

  // Hook NVIC RTC_IRQ and arm a repeating alarm every minute at sec == 0.
  rp2040::hal::Nvic nvic;
  nvic.set_handler<rp2040::hal::Irq::Rtc>(on_rtc_irq);
  (void)rtc.set_alarm(rp2040::hal::RtcAlarm{.sec = 0u});
  nvic.enable<rp2040::hal::Irq::Rtc>();

  auto link = io::EdgeDetector{};
  std::uint32_t alarm_count = 0u;
  auto status = time::Periodic{1s, timer.now_us()};

  auto commands = io::CommandTable{
      io::Command{"a", "arm a repeating alarm 5 s from now",
                  [&] {
                    if (const auto cur = rtc.get_datetime()) {
                      const std::uint8_t target_sec = static_cast<std::uint8_t>((cur->sec + 5u) % 60u);
                      (void)rtc.set_alarm(rp2040::hal::RtcAlarm{.sec = target_sec});
                      io::println("Armed repeating alarm at sec=:{:02}", target_sec);
                    }
                  }},
      io::HelpCommand{"h"},
  };

  while (true) {
    usb.poll();

    const bool connected = usb.connected();

    if (link.update(connected) == io::Edge::Rising) {
      io::println();
      io::println("=== Consulate Bare-Metal RP2040 RTC + Alarm IRQ Demo ===");
      io::println("Repeating alarm armed at :00 every minute.");
      commands.print_help();
    }

    commands.poll(usb);

    report_alarms(alarm_count, connected);

    if (connected && status.due(timer.now_us())) {
      print_time(rtc, alarm_count, led.is_on());
    }
  }
}
