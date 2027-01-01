#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/HidProtocol.hpp"
#include "rp2040/usb/UsbHid.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 Composite USB CDC + HID (Keyboard, Mouse, Consumer Control) demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

inline constexpr std::string_view kGreetingText = "Hello from Consulate!\n";

struct HidActionRunner {
  enum class Mode : std::uint8_t { Idle, Typing, MouseSquare, ConsumerPress, ConsumerRelease };

  Mode mode = Mode::Idle;
  std::size_t index = 0u;
  bool key_down = false;
  bool consumer_down = false;
  bool need_key_release = false;
  bool need_consumer_release = false;
  std::uint64_t next_step_us = 0u;

  void queue_pending_releases() noexcept {
    if (key_down) {
      need_key_release = true;
      key_down = false;
    }
    if (consumer_down) {
      need_consumer_release = true;
      consumer_down = false;
    }
  }

  void start_typing(std::uint64_t now_us) noexcept {
    queue_pending_releases();
    mode = Mode::Typing;
    index = 0u;
    next_step_us = now_us;
  }

  void start_mouse_square(std::uint64_t now_us) noexcept {
    queue_pending_releases();
    mode = Mode::MouseSquare;
    index = 0u;
    next_step_us = now_us;
  }

  void start_consumer_play_pause(std::uint64_t now_us) noexcept {
    queue_pending_releases();
    mode = Mode::ConsumerPress;
    index = 0u;
    next_step_us = now_us;
  }

  void press_play_pause(std::uint64_t now_us) noexcept {
    if (rp2040::usb::UsbHid::send_consumer(rp2040::usb::HidConsumerUsage::PlayPause)) {
      consumer_down = true;
      mode = Mode::ConsumerRelease;
      next_step_us = now_us + 25'000u;
    }
  }

  void release_play_pause() noexcept {
    if (rp2040::usb::UsbHid::send_consumer(rp2040::usb::HidConsumerUsage::None)) {
      consumer_down = false;
      mode = Mode::Idle;
    }
  }

  void step(std::uint64_t now_us) noexcept {
    if (!rp2040::usb::UsbHid::ready()) {
      return;
    }

    if (need_key_release || need_consumer_release) {
      release_pending(now_us);
      return;
    }

    if (now_us < next_step_us) {
      return;
    }

    switch (mode) {
      case Mode::Typing:
        type(now_us);
        break;
      case Mode::MouseSquare:
        move_mouse(now_us);
        break;
      case Mode::ConsumerPress:
        press_play_pause(now_us);
        break;
      case Mode::ConsumerRelease:
        release_play_pause();
        break;
      case Mode::Idle:
        break;
    }
  }

  // One release per call: the key's first.
  void release_pending(std::uint64_t now_us) noexcept {
    auto& needed = need_key_release ? need_key_release : need_consumer_release;
    const auto sent = need_key_release ? rp2040::usb::UsbHid::release_keys()
                                       : rp2040::usb::UsbHid::send_consumer(rp2040::usb::HidConsumerUsage::None);
    if (sent) {
      needed = false;
      next_step_us = now_us + 12'000u;
    }
  }

  // Presses the next key of the greeting, or releases the one that is down.
  void type(std::uint64_t now_us) noexcept {
    if (key_down) {
      release_key(now_us);
      return;
    }
    while (index < kGreetingText.size()) {
      if (const auto stroke = rp2040::usb::ascii_to_hid(kGreetingText[index])) {
        press(*stroke, now_us);
        return;
      }
      ++index;
    }
    mode = Mode::Idle;
  }

  void press(const rp2040::usb::HidKeystroke& stroke, std::uint64_t now_us) noexcept {
    auto report = rp2040::usb::HidKeyboardReport{};
    report.modifier = stroke.modifier;
    report.press_key(stroke.keycode);
    if (rp2040::usb::UsbHid::send_keyboard(report)) {
      key_down = true;
      next_step_us = now_us + 12'000u;
    }
  }

  void release_key(std::uint64_t now_us) noexcept {
    if (!rp2040::usb::UsbHid::release_keys()) {
      return;
    }
    key_down = false;
    ++index;
    next_step_us = now_us + 12'000u;
    if (index >= kGreetingText.size()) {
      mode = Mode::Idle;
    }
  }

  void move_mouse(std::uint64_t now_us) noexcept {
    constexpr auto kMoves = std::array<std::array<std::int8_t, 2>, 4>{{
        {24, 0},
        {0, 24},
        {-24, 0},
        {0, -24},
    }};
    if (index < kMoves.size()) {
      const auto report = rp2040::usb::HidMouseReport{
          .dx = kMoves[index][0],
          .dy = kMoves[index][1],
      };
      if (rp2040::usb::UsbHid::send_mouse(report)) {
        ++index;
        next_step_us = now_us + 40'000u;
      }
    }
    if (index >= kMoves.size()) {
      mode = Mode::Idle;
    }
  }
};

void print_banner() {
  io::println();
  io::println("==============================================");
  io::println(" Consulate — RP2040 Bare-Metal USB CDC + HID");
  io::println(" Keyboard + Mouse + Consumer Control (cafe:1005)");
  io::println(" Zero pico-sdk | Zero malloc | Zero printf");
  io::println("==============================================");
}

void print_leds() {
  const auto flags = rp2040::usb::UsbHid::led_flags();
  io::println("HID LEDs: raw={:#04x} NumLock={} CapsLock={} ScrollLock={}", flags,
              rp2040::usb::HidLedFlags::has(flags, rp2040::usb::HidLedFlags::NumLock) ? "ON" : "OFF",
              rp2040::usb::HidLedFlags::has(flags, rp2040::usb::HidLedFlags::CapsLock) ? "ON" : "OFF",
              rp2040::usb::HidLedFlags::has(flags, rp2040::usb::HidLedFlags::ScrollLock) ? "ON" : "OFF");
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"USB keyboard, mouse and media keys">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto runner = HidActionRunner{};

  auto commands = io::CommandTable{
      io::Command{"k", "type greeting via HID keyboard",
                  [&] {
                    io::println("HID keyboard: typing \"Hello from Consulate!\"");
                    runner.start_typing(timer.now_us());
                  }},
      io::Command{"m", "nudge mouse cursor in a small square",
                  [&] {
                    io::println("HID mouse: nudging cursor square");
                    runner.start_mouse_square(timer.now_us());
                  }},
      io::Command{"v", "send consumer Play/Pause",
                  [&] {
                    io::println("HID consumer: Play/Pause");
                    runner.start_consumer_play_pause(timer.now_us());
                  }},
      io::Command{"l", "show host keyboard LED state",
                  [] {
                    print_leds();
                  }},
      io::HelpCommand{"h"},
      io::Command{"\r\n", "",
                  [] {
                    io::println();
                  }},
  };

  auto link = io::EdgeDetector{};
  auto waiting_blink = time::Periodic{500ms, timer.now_us()};

  while (true) {
    usb.poll();

    const auto now = timer.now_us();
    const auto connected = usb.connected();

    if (link.update(connected) == io::Edge::Rising) {
      print_banner();
      commands.print_help();
    }

    if (!connected) {
      if (waiting_blink.due(now)) {
        led.toggle();
      }
    } else {
      const auto caps =
          rp2040::usb::HidLedFlags::has(rp2040::usb::UsbHid::led_flags(), rp2040::usb::HidLedFlags::CapsLock);
      led.set(caps);
    }

    runner.step(now);
    commands.poll();
  }
}
