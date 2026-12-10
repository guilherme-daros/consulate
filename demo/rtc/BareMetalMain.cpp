#include <cstdint>

#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Rtc.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"
#include "util/RingBuffer.hpp"

// Standalone bare-metal RP2040 Real-Time Clock (RTC) + Hardware Alarm IRQ demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

util::RingBuffer<rp2040::hal::DateTime, 8> g_alarm_events;

constexpr const char* kDayNames[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

void on_rtc_irq() {
  rp2040::hal::Rtc rtc;
  rtc.disable_alarm();
  rtc.enable_alarm();
  if (const auto now = rtc.get_datetime()) {
    (void)g_alarm_events.try_push(*now);
  }
  rp2040::board::pico::OnboardLed led;
  led.toggle();
}

void write_two_digits(const rp2040::usb::UsbSerial& usb, std::uint32_t value) {
  if (value < 10u) {
    usb.write_char('0');
  }
  usb.write_uint(value);
}

void write_datetime(const rp2040::usb::UsbSerial& usb, const rp2040::hal::DateTime& dt) {
  usb.write_uint(dt.year);
  usb.write_char('-');
  write_two_digits(usb, dt.month);
  usb.write_char('-');
  write_two_digits(usb, dt.day);
  usb.write_char(' ');
  usb.write_all(kDayNames[dt.dotw % 7u]);
  usb.write_char(' ');
  write_two_digits(usb, dt.hour);
  usb.write_char(':');
  write_two_digits(usb, dt.min);
  usb.write_char(':');
  write_two_digits(usb, dt.sec);
}

}  // namespace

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

  bool was_connected = false;
  std::uint32_t alarm_count = 0u;
  std::uint64_t last_print_us = timer.now_us();

  while (true) {
    usb.poll();

    const std::uint64_t now_us = timer.now_us();
    const bool connected = usb.connected();

    if (connected && !was_connected) {
      was_connected = true;
      usb.writeln();
      usb.writeln("=== Consulate Bare-Metal RP2040 RTC + Alarm IRQ Demo ===");
      usb.writeln("Repeating alarm armed at :00 every minute. Press [a] to set an alarm +5s from now.");
    } else if (!connected && was_connected) {
      was_connected = false;
    }

    while (const auto ch = usb.read_byte()) {
      if (*ch == 'a' || *ch == 'A') {
        if (const auto cur = rtc.get_datetime()) {
          const std::uint8_t target_sec = static_cast<std::uint8_t>((cur->sec + 5u) % 60u);
          (void)rtc.set_alarm(rp2040::hal::RtcAlarm{.sec = target_sec});
          usb.write_all("Armed repeating alarm at sec=:");
          write_two_digits(usb, target_sec);
          usb.writeln();
        }
      }
    }

    while (const auto ev = g_alarm_events.try_pop()) {
      ++alarm_count;
      if (connected) {
        usb.write_all("*** RTC ALARM #");
        usb.write_uint(alarm_count);
        usb.write_all(" FIRED at ");
        write_datetime(usb, *ev);
        usb.writeln(" ***");
      }
    }

    if (connected && (now_us - last_print_us) >= 1'000'000u) {
      last_print_us = now_us;
      if (const auto dt = rtc.get_datetime()) {
        usb.write_all("RTC: ");
        write_datetime(usb, *dt);
        usb.write_all(" | alarms=");
        usb.write_uint(alarm_count);
        usb.write_all(" | LED=");
        usb.writeln(led.is_on() ? "ON" : "OFF");
      }
    }
  }
}
