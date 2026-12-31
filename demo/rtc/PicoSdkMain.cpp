#include <cstdint>
#include <cstdio>

#include "consulate/sync/RingBuffer.hpp"
#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Rtc.hpp"
#include "rp2040/hal/Timer.hpp"

using namespace consulate;

// RP2040 RTC + Alarm IRQ demo running on top of pico-sdk USB stdio
// (side-by-side counterpart to demo/rtc/BareMetalMain.cpp).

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

void arm_alarm_in_5_s(auto& rtc) {
  if (const auto cur = rtc.get_datetime()) {
    const std::uint8_t target_sec = static_cast<std::uint8_t>((cur->sec + 5u) % 60u);
    (void)rtc.set_alarm(rp2040::hal::RtcAlarm{.sec = target_sec});
    std::printf("Armed repeating alarm at sec=:%02u\r\n", target_sec);
  }
}

void run_commands(auto& rtc) {
  for (int ch = getchar_timeout_us(0); ch != PICO_ERROR_TIMEOUT; ch = getchar_timeout_us(0)) {
    if (ch == 'a' || ch == 'A') {
      arm_alarm_in_5_s(rtc);
    }
  }
}

// Counts the alarms that went off, and says so if somebody is there to read it.
void report_alarms(std::uint32_t& alarm_count, bool connected) {
  while (const auto ev = g_alarm_events.try_pop()) {
    ++alarm_count;
    if (connected) {
      std::printf("*** RTC ALARM #%lu FIRED at %04u-%02u-%02u %s %02u:%02u:%02u ***\r\n",
                  static_cast<unsigned long>(alarm_count), ev->year, ev->month, ev->day, kDayNames[ev->dotw % 7u],
                  ev->hour, ev->min, ev->sec);
    }
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Real-time clock with an alarm interrupt">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  stdio_init_all();

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;

  rp2040::hal::Rtc rtc;
  const std::uint32_t rtc_hz = rp2040::hal::Clocks{}.rtc_clock_hz();
  (void)rtc.init(rtc_hz != 0u ? rtc_hz : rp2040::hal::kDefaultClkRtcHz);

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

  rp2040::hal::Nvic nvic;
  nvic.set_handler<rp2040::hal::Irq::Rtc>(on_rtc_irq);
  (void)rtc.set_alarm(rp2040::hal::RtcAlarm{.sec = 0u});
  nvic.enable<rp2040::hal::Irq::Rtc>();

  bool was_connected = false;
  std::uint32_t alarm_count = 0u;
  std::uint64_t last_print_us = timer.now_us();

  while (true) {
    const std::uint64_t now_us = timer.now_us();
    const bool connected = stdio_usb_connected();

    if (connected && !was_connected) {
      std::printf("\r\n=== Consulate pico-sdk RP2040 RTC + Alarm IRQ Demo ===\r\n");
      std::printf("Repeating alarm armed at :00 every minute. Press [a] to set an alarm +5s from now.\r\n");
    }
    was_connected = connected;

    run_commands(rtc);
    report_alarms(alarm_count, connected);

    if (connected && (now_us - last_print_us) >= 1'000'000u) {
      last_print_us = now_us;
      if (const auto dt = rtc.get_datetime()) {
        std::printf("RTC: %04u-%02u-%02u %s %02u:%02u:%02u | alarms=%lu | LED=%s\r\n", dt->year, dt->month, dt->day,
                    kDayNames[dt->dotw % 7u], dt->hour, dt->min, dt->sec, static_cast<unsigned long>(alarm_count),
                    led.is_on() ? "ON" : "OFF");
      }
    }

    tight_loop_contents();
  }
}
