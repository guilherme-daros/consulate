// What happens when the CPU's clock stops, checked by itself: the chip puts clk_sys on the crystal, and an interrupt
// lets the program repair it (hal::Clocks::enable_rescue; pico-examples calls this hello_resus). No wiring. The console
// is UART0, GP0 (TX) / GP1 (RX), 115200 8N1. The checks run once a second until one fails; every line ends in ok or
// FAIL.

#include <cstdint>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"

namespace {

struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static auto& uart() noexcept {
    static auto instance = rp2040::board::pico::Uart0{};
    [[maybe_unused]] static const auto baud = instance.init({.baudrate = 115200u});  // once
    return instance;
  }
  static void write(std::string_view text) noexcept { uart().puts(text); }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = Console;
};

namespace io = consulate::io;
namespace hal = rp2040::hal;
using namespace std::chrono_literals;

namespace {

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Turns off the CPU's clock and recovers from it">,
                                     info::Port<rp2040::board::pico::Uart0>>;

auto g_failures = 0u;

void check(std::string_view what, bool ok) {
  g_failures += ok ? 0u : 1u;
  io::println("  {} {}", what, ok ? "ok" : "FAIL");
}

volatile std::uint32_t g_rescues = 0u;

void on_clocks_irq() {
  if (hal::Clocks<>{}.recover_from_rescue()) {
    g_rescues = g_rescues + 1u;
  }
}

[[nodiscard]] bool about(std::uint32_t khz, std::uint32_t want) {
  return khz >= want - want / 100u && khz <= want + want / 100u;
}

// `stop` makes clk_sys stop, or says that it did.
template <typename Stop>
void check_rescue(std::string_view how, const hal::Clocks<>& clocks, const hal::Timer<>& timer, Stop&& stop) {
  io::println("{}", how);
  Console::uart().tx_wait_blocking();  // its clock changes too
  const auto before = g_rescues;
  clocks.enable_rescue();
  stop();
  const auto start = timer.now_us();
  while (g_rescues == before && timer.now_us() - start < 100'000u) {
  }
  const auto rescues = g_rescues - before;
  const auto slow_khz = clocks.measure_khz(hal::Fc0Src::ClkSys);
  const auto still_rescued = clocks.rescued();
  clocks.init_default_125mhz();
  const auto fast_khz = clocks.measure_khz(hal::Fc0Src::ClkSys);

  check("one interrupt", rescues == 1u);
  check("which ended the rescue", !still_rescued);
  io::println("  clk_sys: {} kHz after it, {} kHz after the repair", slow_khz, fast_khz);
  check("from the crystal, then from the PLL", about(slow_khz, 12'000u) && about(fast_khz, 125'000u));
}

}  // namespace

int main() {
  const auto timer = hal::Timer<>{};
  const auto clocks = hal::Clocks<>{};
  hal::Nvic<>{}.attach<hal::Irq::Clocks>(on_clocks_irq);
  io::println();
  io::println("=== Consulate clock rescue ===");

  auto round = consulate::time::Periodic{1s, timer.now_us()};
  for (auto count = 1u; g_failures == 0u; ++count) {
    check_rescue("The PLL of clk_sys is turned off", clocks, timer, [&] {
      clocks.deinit_pll_sys();
    });
    check_rescue("The rescue is forced", clocks, timer, [&] {
      clocks.force_rescue();
    });
    io::println("Round {}: {} failures", count, g_failures);
    while (!round.due(timer.now_us())) {
    }
  }
  for (;;) {
  }
}
