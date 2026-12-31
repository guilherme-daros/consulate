#ifndef CONSULATE_DEMO_TWO_CONSOLES_HPP
#define CONSULATE_DEMO_TWO_CONSOLES_HPP

// USB and UART0 (GP0 TX, GP1 RX, 115200 8N1) as one console.

#include <cstdint>
#include <string_view>

#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/usb/UsbSerial.hpp"

namespace demo {

// What is printed goes to both consoles. USB drops it while no terminal is there, or if one is open and does not read:
// nobody may be near this board, and its work must go on.
struct TwoConsoles {
  using Usb = rp2040::usb::UsbSerial;
  static constexpr std::string_view kLineEnding = "\r\n";

  static auto& uart() noexcept {
    static auto instance = rp2040::board::pico_w::Uart0{};
    [[maybe_unused]] static const auto baud = instance.init({.baudrate = 115200u, .rx_pull_up = true});  // once
    return instance;
  }
  static void write(std::string_view text) noexcept {
    uart().puts(text);
    write_usb(text);
  }

 private:
  static constexpr std::uint64_t kPatienceUs = 100'000u;

  static void write_usb(std::string_view text) noexcept {
    static auto stuck = false;
    const auto timer = rp2040::hal::Timer{};
    auto moved_us = timer.now_us();
    while (!text.empty() && Usb::connected()) {
      const auto written = Usb::write(text);
      text.remove_prefix(written);
      Usb::flush();
      Usb::poll();
      if (written != 0u) {
        stuck = false;
        moved_us = timer.now_us();
      } else if (stuck || timer.now_us() - moved_us > kPatienceUs) {
        stuck = true;
        return;
      }
    }
  }
};

}  // namespace demo

#endif
