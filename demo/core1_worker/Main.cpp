// Core 1 as a worker, checked by itself: it runs the functions that core 0 hands it (hal::CoreRunner), and is held
// still while core 0 has the flash off (hal::CoreLockout). No wiring. The console is UART0, GP0 (TX) / GP1 (RX), 115200
// 8N1. The checks run once a second; every line ends in ok or FAIL. The LED changes with each round, and stops after a
// failure.
//
// Core 1 runs from flash all the time, so without the hold it would crash as soon as the flash goes off.

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/CoreLockout.hpp"
#include "rp2040/hal/CoreRunner.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"

namespace {

struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static void write(std::string_view text) noexcept {
    static auto uart = rp2040::board::pico::Uart0{};
    [[maybe_unused]] static const auto baud = uart.init({.baudrate = 115200u});  // once
    uart.puts(text);
  }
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
constexpr auto kInfo = info::entries<info::Description<"Hands work to core 1, and holds it while the flash is off">,
                                     info::Port<rp2040::board::pico::Uart0>>;

constexpr auto kJobs = std::size_t{4u};
constexpr auto kHoldUs = std::uint64_t{10'000u};  // core 1 answers in microseconds
constexpr auto kFlashReads = 200u;

struct Range {
  std::uint32_t first;
  std::uint32_t last;
};

hal::CoreRunner<std::uint32_t(Range), kJobs> g_runner;
hal::CoreLockout<> g_lockout;
hal::Core1Stack<512> g_core1_stack;
std::uint32_t volatile g_steps = 0u;  // counted by core 1 while it works

// --- Core 1 ---

void on_core1_fifo() {
  const auto fifo = hal::SioFifo<>{};
  while (const auto word = fifo.try_pop()) {
    static_cast<void>(g_lockout.on_word(*word));
  }
  fifo.clear_status();
}

[[noreturn]] void core1_main() {
  hal::Nvic<>{}.attach(hal::Multicore<>{}.fifo_irq(), on_core1_fifo);
  g_runner.run();
}

std::uint32_t sum(Range range) {
  auto total = std::uint32_t{0u};
  for (auto i = range.first; i <= range.last; ++i) {
    total += i;
    g_steps = g_steps + 1u;
  }
  return total;
}

std::uint32_t core_of(Range) { return hal::Multicore<>{}.core_num(); }

// --- Core 0 ---

auto g_failures = 0u;

void check(std::string_view what, bool ok) {
  g_failures += ok ? 0u : 1u;
  io::println("  {} {}", what, ok ? "ok" : "FAIL");
}

[[nodiscard]] auto hold_core1(const hal::Timer<>& timer) {
  return g_lockout.hold([&timer, until = timer.now_us() + kHoldUs] { return timer.now_us() < until; });
}

void check_runner() {
  auto submitted = g_runner.try_submit(core_of, Range{});
  for (auto i = 1u; i < kJobs; ++i) {
    submitted = g_runner.try_submit(sum, Range{1u, i * 1000u}) && submitted;
  }
  check("four jobs are taken on", submitted);
  check("a fifth is refused", !g_runner.try_submit(sum, Range{}));
  check("they run on core 1", g_runner.take() == 1u);
  auto right = true;
  for (auto i = 1u; i < kJobs; ++i) {
    const auto n = i * 1000u;
    right = g_runner.take() == n * (n + 1u) / 2u && right;
  }
  check("the results are right and in order", right);
  check("nothing is left over", !g_runner.take().has_value());
}

void check_lockout(const hal::Timer<>& timer) {
  constexpr auto kLast = std::uint32_t{2'000'000u};  // longer than all the flash reads
  check("a long job is taken on", g_runner.try_submit(sum, Range{1u, kLast}));
  const auto begin = g_steps;
  while (g_steps == begin) {
  }

  auto held = 0u;
  auto moved = 0u;
  auto read = 0u;
  auto longest_us = std::uint64_t{0u};
  auto id = hal::FlashUniqueId{};
  auto same_id = true;
  for (auto i = 0u; i < kFlashReads; ++i) {
    const auto asked = timer.now_us();
    if (const auto hold = hold_core1(timer)) {
      const auto took = timer.now_us() - asked;
      longest_us = took > longest_us ? took : longest_us;
      ++held;
      const auto before = g_steps;
      const auto flash_id = hal::Flash{}.read_unique_id();  // turns the flash off and on
      read += flash_id.has_value() ? 1u : 0u;
      if (flash_id.has_value()) {
        same_id = same_id && (i == 0u || *flash_id == id);
        id = *flash_id;
      }
      timer.busy_wait_us(20u);
      moved += g_steps == before ? 0u : 1u;
    }
    timer.busy_wait_us(50u);
  }
  io::println("  core 1 held {} times, stopped within {} us", held, longest_us);
  check("it was held every time", held == kFlashReads);
  check("it stood still every time", moved == 0u);
  check("the flash was off and on every time", read == kFlashReads && same_id);
  check("the job was still running after that", !g_runner.try_take().has_value());
  check("and its result is right",
        g_runner.take() == static_cast<std::uint32_t>(std::uint64_t{kLast} * (kLast + 1u) / 2u));
}

// Core 1 with its FIFO interrupt off cannot be held, and must be able to go on.
void check_no_answer(const hal::Timer<>& timer, const hal::Multicore<>& multicore) {
  multicore.reset_core1();
  check("a core that does not answer is not held", !hold_core1(timer));
  check("core 1 starts again", multicore.launch_core1(core1_main, g_core1_stack).has_value());
  check("and works", g_runner.try_submit(core_of, Range{}) && g_runner.take() == 1u);
  check("and can be held", static_cast<bool>(hold_core1(timer)));
}

}  // namespace

int main() {
  const auto timer = hal::Timer{};
  const auto multicore = hal::Multicore<>{};
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  io::println();
  io::println("=== Consulate core 1 worker ===");
  check("core 1 starts", multicore.launch_core1(core1_main, g_core1_stack).has_value());

  auto round = consulate::time::Periodic{1s, timer.now_us()};
  for (auto count = 1u; g_failures == 0u; ++count) {
    io::println("Round {}", count);
    check_runner();
    check_lockout(timer);
    check_no_answer(timer, multicore);
    io::println("Round {}: {} failures", count, g_failures);
    led.toggle();
    while (!round.due(timer.now_us())) {
    }
  }
  for (;;) {
  }
}
