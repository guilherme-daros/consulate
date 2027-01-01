// The SIO hardware divider and interpolators. Ordinary divisions are checked against the same sum done in software, the
// rest against fixed values: the datasheet's interpolator behaviour, and what hal/Divider.hpp says about division by
// zero and INT32_MIN / -1 (confirmed on a Pico).
//   [d] unsigned and signed division, including by zero and INT32_MIN / -1
//   [i] interpolators: accumulate, shift and mask, sign extension, blend (INTERP0) and clamp (INTERP1)
// Every line ends in ok or FAIL, and each command finishes with the number of failures.

#include <cstdint>
#include <limits>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Divider.hpp"
#include "rp2040/hal/Interp.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;
using namespace std::chrono_literals;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};  // the host may echo the banner back before it sets up the port

unsigned g_failures = 0u;

void check(const char* what, std::uint32_t got, std::uint32_t want) {
  const auto ok = got == want;
  g_failures += ok ? 0u : 1u;
  io::println("  {}: {} (want {}) {}", what, got, want, ok ? "ok" : "FAIL");
}

void check_signed(const char* what, std::int32_t got, std::int32_t want) {
  const auto ok = got == want;
  g_failures += ok ? 0u : 1u;
  io::println("  {}: {} (want {}) {}", what, got, want, ok ? "ok" : "FAIL");
}

void run_divider() {
  const auto divider = rp2040::hal::Divider{};
  g_failures = 0u;

  // volatile: the software answer must be worked out at run time, not folded by the compiler.
  volatile std::uint32_t a = 4'000'000'000u;
  volatile std::uint32_t b = 1234u;
  const auto u = divider.divide(a, b);
  check("4000000000 / 1234", u.quotient, a / b);
  check("4000000000 % 1234", u.remainder, a % b);

  volatile std::int32_t c = -1'000'000;
  volatile std::int32_t d = 77;
  const auto s = divider.divide_signed(c, d);
  check_signed("-1000000 / 77", s.quotient, c / d);
  check_signed("-1000000 % 77", s.remainder, c % d);

  // Division by zero: no fault, and the answers the header documents.
  check("5 / 0 (unsigned)", divider.divide(5u, 0u).quotient, 0xffffffffu);
  check("5 % 0 (unsigned)", divider.divide(5u, 0u).remainder, 5u);
  check_signed("5 / 0", divider.divide_signed(5, 0).quotient, -1);
  check_signed("5 % 0", divider.divide_signed(5, 0).remainder, 5);
  check_signed("-5 / 0", divider.divide_signed(-5, 0).quotient, 1);
  check_signed("-5 % 0", divider.divide_signed(-5, 0).remainder, -5);
  check("0 / 0 (unsigned)", divider.divide(0u, 0u).quotient, 0xffffffffu);
  check("0 % 0 (unsigned)", divider.divide(0u, 0u).remainder, 0u);
  check_signed("0 / 0", divider.divide_signed(0, 0).quotient, -1);
  check_signed("0 % 0", divider.divide_signed(0, 0).remainder, 0);

  // The one signed division whose true answer does not fit.
  constexpr auto kMin = std::numeric_limits<std::int32_t>::min();
  check_signed("INT32_MIN / -1", divider.divide_signed(kMin, -1).quotient, kMin);
  check_signed("INT32_MIN % -1", divider.divide_signed(kMin, -1).remainder, 0);
  io::println("divider: {} failures", g_failures);
}

void run_interp() {
  auto interp0 = rp2040::hal::Interp<0u>{};
  auto interp1 = rp2040::hal::Interp<1u>{};
  g_failures = 0u;

  // Pop adds BASE0 to the accumulator each time.
  interp0.reset();
  interp0.set_base<0>(3u);
  check("accumulate 1", interp0.pop<0>(), 3u);
  check("accumulate 2", interp0.pop<0>(), 6u);
  check("accumulate 3", interp0.pop<0>(), 9u);

  interp0.reset();
  interp0.configure<0>({.shift = 4u, .mask_msb = 3u});
  interp0.set_accum<0>(0xabcdu);
  check("bits 4..7 of 0xabcd", interp0.peek<0>(), 0xcu);

  interp0.reset();
  interp0.set_accum<0>(10u);
  interp0.set_accum<1>(20u);
  interp0.set_base<2>(1000u);
  check("base2 + both lanes", interp0.peek_full(), 1030u);
  interp0.add_accum<0>(5u);
  check("after adding 5 to lane 0", interp0.peek_full(), 1035u);

  interp0.reset();
  interp0.configure<0>({.mask_msb = 7u, .is_signed = true});
  interp0.set_accum<0>(0x80u);
  check_signed("0x80 sign-extended", static_cast<std::int32_t>(interp0.peek<0>()), -128);

  interp0.reset();
  interp0.enable_blend();
  interp0.set_base<0>(500u);
  interp0.set_base<1>(1000u);
  interp0.set_accum<1>(64u);
  check("blend 500..1000 at 64/256", interp0.peek<1>(), 625u);
  interp0.set_accum<1>(128u);
  check("blend 500..1000 at 128/256", interp0.peek<1>(), 750u);

  interp1.reset();
  interp1.configure<0>({.is_signed = true});
  interp1.enable_clamp();
  interp1.set_base<0>(0u);
  interp1.set_base<1>(255u);
  interp1.set_accum<0>(static_cast<std::uint32_t>(-100));
  check("clamp -100 to 0..255", interp1.peek<0>(), 0u);
  interp1.set_accum<0>(100u);
  check("clamp 100 to 0..255", interp1.peek<0>(), 100u);
  interp1.set_accum<0>(1000u);
  check("clamp 1000 to 0..255", interp1.peek<0>(), 255u);
  io::println("interpolators: {} failures", g_failures);
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Checks the hardware divider and interpolators">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto commands = io::CommandTable{
      io::Command{"d", "check the hardware divider",
                  [] {
                    run_divider();
                  }},
      io::Command{"i", "check the interpolators",
                  [] {
                    run_interp();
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
      io::println("=== Consulate Divider and Interpolator Demo ===");
      commands.print_help();
    }
    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
