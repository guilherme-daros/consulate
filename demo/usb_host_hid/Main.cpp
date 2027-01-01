#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "consulate/io/Commands.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/hal/UsbHost.hpp"
#include "rp2040/usb/HidProtocol.hpp"
#include "rp2040/usb/UsbHost.hpp"

using namespace consulate;
using namespace std::chrono_literals;

// Standalone bare-metal RP2040 USB Host HID (Keyboard + Mouse + Hub) demo.
// Native USB port operates in Host mode (connect an OTG adapter + keyboard/mouse/hub);
// diagnostic console & commands run on hardware PL011 UART0 (GP0 TX / GP1 RX @ 115200 8N1).
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

using Uart0 = rp2040::board::pico::Uart0;

class Uart0Console {
 public:
  static constexpr std::string_view kLineEnding = "\r\n";

  static std::uint32_t init() noexcept { return uart().init({.baudrate = 115200u}); }

  static void write(std::string_view sv) noexcept { uart().puts(sv); }

  [[nodiscard]] static std::optional<std::uint8_t> read_byte() noexcept {
    if (!uart().is_readable()) {
      return std::nullopt;
    }
    const auto frame = uart().read_frame_blocking();
    if (frame.has_error()) {
      return std::nullopt;
    }
    return frame.data;
  }

 private:
  static Uart0& uart() noexcept {
    static auto instance = Uart0{};
    return instance;
  }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = Uart0Console;
};

struct consulate::io::DefaultSource {
  using type = Uart0Console;
};

namespace {

[[nodiscard]] std::string_view speed_name(rp2040::hal::UsbHostSpeed speed) noexcept {
  switch (speed) {
    case rp2040::hal::UsbHostSpeed::Low:
      return "Low-Speed (1.5 Mbps)";
    case rp2040::hal::UsbHostSpeed::Full:
      return "Full-Speed (12 Mbps)";
    default:
      return "Disconnected";
  }
}

[[nodiscard]] std::string_view protocol_name(rp2040::usb::HidHostProtocol proto) noexcept {
  switch (proto) {
    case rp2040::usb::HidHostProtocol::Keyboard:
      return "Keyboard";
    case rp2040::usb::HidHostProtocol::Mouse:
      return "Mouse";
    default:
      return "Generic";
  }
}

struct KeyLabel {
  std::uint8_t keycode;
  std::string_view text;
};

constexpr auto kSpecialKeys = std::array{
    KeyLabel{rp2040::usb::HidKey::Enter, "[ENTER]"},    KeyLabel{rp2040::usb::HidKey::Escape, "[ESC]"},
    KeyLabel{rp2040::usb::HidKey::Backspace, "[BS]"},   KeyLabel{rp2040::usb::HidKey::Tab, "[TAB]"},
    KeyLabel{rp2040::usb::HidKey::CapsLock, "[CAPS]"},  KeyLabel{rp2040::usb::HidKey::Insert, "[INS]"},
    KeyLabel{rp2040::usb::HidKey::Home, "[HOME]"},      KeyLabel{rp2040::usb::HidKey::PageUp, "[PGUP]"},
    KeyLabel{rp2040::usb::HidKey::Delete, "[DEL]"},     KeyLabel{rp2040::usb::HidKey::End, "[END]"},
    KeyLabel{rp2040::usb::HidKey::PageDown, "[PGDN]"},  KeyLabel{rp2040::usb::HidKey::ArrowRight, "[RIGHT]"},
    KeyLabel{rp2040::usb::HidKey::ArrowLeft, "[LEFT]"}, KeyLabel{rp2040::usb::HidKey::ArrowDown, "[DOWN]"},
    KeyLabel{rp2040::usb::HidKey::ArrowUp, "[UP]"},
};

// Empty for a key that has no label.
[[nodiscard]] std::string_view special_key_label(std::uint8_t keycode) noexcept {
  for (const auto& key : kSpecialKeys) {
    if (key.keycode == keycode) {
      return key.text;
    }
  }
  return {};
}

struct KeyboardTracker {
  struct Slot {
    bool used = false;
    std::uint8_t dev_addr = 0u;
    std::uint8_t instance = 0u;
    rp2040::usb::HidKeyboardReport prev{};
  };

  std::array<Slot, 4u> slots{};

  rp2040::usb::HidKeyboardReport& previous_for(std::uint8_t dev_addr, std::uint8_t instance) noexcept {
    for (auto& slot : slots) {
      if (slot.used && slot.dev_addr == dev_addr && slot.instance == instance) {
        return slot.prev;
      }
    }
    for (auto& slot : slots) {
      if (!slot.used) {
        slot.used = true;
        slot.dev_addr = dev_addr;
        slot.instance = instance;
        slot.prev = {};
        return slot.prev;
      }
    }
    slots[0].dev_addr = dev_addr;
    slots[0].instance = instance;
    slots[0].prev = {};
    return slots[0].prev;
  }

  void clear_device(std::uint8_t dev_addr) noexcept {
    for (auto& slot : slots) {
      if (slot.used && slot.dev_addr == dev_addr) {
        slot = {};
      }
    }
  }
};

void print_banner(std::uint32_t actual_baud) {
  io::println();
  io::println("==============================================");
  io::println(" Consulate — RP2040 Bare-Metal USB Host HID");
  io::println(" Pure C++23 HCD + TinyUSB Host (Keyboard/Mouse/Hub)");
  io::println(" Console: UART0 GP0(TX)/GP1(RX) @ {} baud", actual_baud);
  io::println(" Zero pico-sdk | Zero malloc | Zero printf");
  io::println("==============================================");
}

void print_status() {
  const auto connected = rp2040::usb::UsbHost::port_connected();
  const auto speed = rp2040::usb::UsbHost::port_speed();
  const auto hid_count = rp2040::usb::UsbHost::mounted_hid_count();
  const auto frame = rp2040::usb::UsbHost::frame_number();
  const auto dropped = rp2040::usb::UsbHost::dropped_events();

  io::println("USB Host Status: link={} | speed={} | hid_interfaces={} | frame={} | dropped_events={}",
              connected ? "CONNECTED" : "DETACHED", speed_name(speed), hid_count, frame, dropped);
}

void handle_keyboard_report(KeyboardTracker& tracker, const rp2040::usb::HidHostEvent& ev) {
  auto& prev = tracker.previous_for(ev.dev_addr, ev.instance);
  for (const auto keycode : ev.keyboard.keycodes) {
    if (keycode == rp2040::usb::HidKey::None || prev.is_pressed(keycode)) {
      continue;
    }
    const auto special = special_key_label(keycode);
    if (!special.empty()) {
      io::println("[kbd dev={} idx={}] {}", ev.dev_addr, ev.instance, special);
    } else if (keycode >= rp2040::usb::HidKey::F1 && keycode <= rp2040::usb::HidKey::F12) {
      const auto f_num = static_cast<unsigned>(keycode - rp2040::usb::HidKey::F1 + 1u);
      io::println("[kbd dev={} idx={}] [F{}]", ev.dev_addr, ev.instance, f_num);
    } else {
      const auto ch = rp2040::usb::hid_keycode_to_ascii(keycode, ev.keyboard.modifier);
      if (ch >= 32 && ch < 127) {
        io::println("[kbd dev={} idx={}] '{}' (code={:#04x} mod={:#04x})", ev.dev_addr, ev.instance, ch, keycode,
                    ev.keyboard.modifier);
      } else {
        io::println("[kbd dev={} idx={}] key={:#04x} mod={:#04x}", ev.dev_addr, ev.instance, keycode,
                    ev.keyboard.modifier);
      }
    }
  }
  prev = ev.keyboard;
}

void handle_mouse_report(const rp2040::usb::HidHostEvent& ev) {
  const auto left = (ev.mouse.buttons & rp2040::usb::HidMouseButton::Left) != 0u;
  const auto right = (ev.mouse.buttons & rp2040::usb::HidMouseButton::Right) != 0u;
  const auto middle = (ev.mouse.buttons & rp2040::usb::HidMouseButton::Middle) != 0u;
  io::println("[mouse dev={} idx={}] dx={} dy={} wheel={} btn=[{}{}{}] ({:#04x})", ev.dev_addr, ev.instance,
              static_cast<int>(ev.mouse.dx), static_cast<int>(ev.mouse.dy), static_cast<int>(ev.mouse.wheel),
              left ? "L" : "-", middle ? "M" : "-", right ? "R" : "-", ev.mouse.buttons);
}

void handle_host_event(KeyboardTracker& tracker, const rp2040::usb::HidHostEvent& ev) {
  switch (ev.kind) {
    case rp2040::usb::HidHostEventKind::DeviceMounted:
      io::println("[usb] Device mounted: addr={} VID={:#06x} PID={:#06x}", ev.dev_addr, ev.vid, ev.pid);
      break;
    case rp2040::usb::HidHostEventKind::DeviceUnmounted:
      tracker.clear_device(ev.dev_addr);
      io::println("[usb] Device unmounted: addr={}", ev.dev_addr);
      break;
    case rp2040::usb::HidHostEventKind::HidMounted:
      io::println("[hid] Mounted: dev={} idx={} VID={:#06x} PID={:#06x} protocol={}", ev.dev_addr, ev.instance, ev.vid,
                  ev.pid, protocol_name(ev.protocol));
      break;
    case rp2040::usb::HidHostEventKind::HidUnmounted:
      io::println("[hid] Unmounted: dev={} idx={}", ev.dev_addr, ev.instance);
      break;
    case rp2040::usb::HidHostEventKind::KeyboardReport:
      handle_keyboard_report(tracker, ev);
      break;
    case rp2040::usb::HidHostEventKind::MouseReport:
      handle_mouse_report(ev);
      break;
    case rp2040::usb::HidHostEventKind::RawReport:
      io::println("[hid] Raw report: dev={} idx={} len={} first={:#04x}", ev.dev_addr, ev.instance, ev.raw_len,
                  ev.raw[0]);
      break;
  }
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, rp2040::board::pico::Uart0>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"USB host for a keyboard, mouse or hub">,
                  info::Pins<"LED", rp2040::board::StatusLedPin>, info::Port<rp2040::board::pico::Uart0>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);

  const auto actual_baud = Uart0Console::init();
  auto timer = rp2040::hal::Timer{};
  auto usb_host = rp2040::usb::UsbHost{};
  auto keyboard_tracker = KeyboardTracker{};

  auto commands = io::CommandTable{
      io::Command{"s", "show USB host status and SOF frame number",
                  [] {
                    print_status();
                  }},
      io::HelpCommand{"h"},
      io::Command{"\r\n", "",
                  [] {
                    io::println();
                  }},
  };

  print_banner(actual_baud);
  if (!usb_host.ok()) {
    io::println("[error] TinyUSB Host initialization failed");
  } else {
    io::println("Waiting for USB HID keyboard, mouse, or hub on native USB OTG port...");
  }
  commands.print_help();

  auto heartbeat = time::Periodic{500ms, timer.now_us()};

  while (true) {
    usb_host.poll();

    while (const auto ev = rp2040::usb::UsbHost::next_event()) {
      handle_host_event(keyboard_tracker, *ev);
    }

    commands.poll();

    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
