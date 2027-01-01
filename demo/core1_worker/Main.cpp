// Core 1 as a worker, checked by itself: it runs the functions that core 0 hands it (hal::CoreRunner), and is held
// still while core 0 has the flash off (hal::CoreLockout). No wiring. The console is UART0, GP0 (TX) / GP1 (RX),
// 115200 8N1. There is a round of checks every second, and none after a failure. Every check prints ok or FAIL, and a
// job that core 1 does not finish within a few seconds is a FAIL too. A fault on either core restarts the board. A
// Pico's LED changes with each round.
//
// Core 1 runs from flash all the time, so without the hold it would crash as soon as the flash goes off.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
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
constexpr auto kAnswerUs = std::uint64_t{5'000'000u};
constexpr auto kFlashReads = 200u;

constexpr auto kLongJob = std::uint32_t{2'000'000u};  // steps: longer than all the flash reads
constexpr auto kLongJobSum = static_cast<std::uint32_t>(std::uint64_t{kLongJob} * (kLongJob + 1u) / 2u);

struct Range {
  std::uint32_t first;
  std::uint32_t last;
};

hal::CoreRunner<std::uint32_t(Range), kJobs> g_runner;
hal::CoreLockout g_lockout;
hal::Core1Stack<512> g_core1_stack;
std::uint32_t volatile g_steps = 0u;  // counted by core 1 while it works

// --- Core 1 ---

void on_core1_fifo() {
  const auto fifo = hal::SioFifo{};
  while (const auto word = fifo.try_pop()) {
    static_cast<void>(g_lockout.on_word(*word));
  }
  fifo.clear_status();
}

[[noreturn]] void core1_main() {
  const auto irq = hal::Multicore{}.fifo_irq();
  hal::Nvic{}.attach(irq, on_core1_fifo);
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

std::uint32_t core_of(Range) { return hal::Multicore{}.core_num(); }

// Longer than a hold waits, and out of its reach.
std::uint32_t mask_interrupts(Range) {
  const auto quiet = hal::ScopedIrqDisable{};
  g_steps = g_steps + 1u;
  hal::Timer{}.busy_wait_us(static_cast<std::uint32_t>(3u * kHoldUs));
  return 7u;
}

// --- Core 0 ---

auto g_failures = 0u;

void check(std::string_view what, bool ok) {
  g_failures += ok ? 0u : 1u;
  io::println("  {} {}", what, ok ? "ok" : "FAIL");
}

[[nodiscard]] auto hold_core1(const auto& timer) {
  return g_lockout.hold([&timer, until = timer.now_us() + kHoldUs] {
    return timer.now_us() < until;
  });
}

[[nodiscard]] std::optional<std::uint32_t> take(const auto& timer) {
  const auto until = timer.now_us() + kAnswerUs;
  auto result = g_runner.try_take();
  while (!result.has_value() && timer.now_us() < until) {
    result = g_runner.try_take();
  }
  return result;
}

// False if core 1 does not get to work.
[[nodiscard]] bool wait_for_step(const auto& timer, std::uint32_t before) {
  const auto until = timer.now_us() + kAnswerUs;
  while (g_steps == before && timer.now_us() < until) {
  }
  return g_steps != before;
}

void check_runner(const auto& timer) {
  auto submitted = g_runner.try_submit(core_of, Range{});
  for (auto i = 1u; i < kJobs; ++i) {
    submitted = g_runner.try_submit(sum, Range{1u, i * 1000u}) && submitted;
  }
  check("four jobs are taken on", submitted);
  check("a fifth is refused", !g_runner.try_submit(sum, Range{}));
  check("they run on core 1", take(timer) == 1u);
  auto right = true;
  for (auto i = 1u; i < kJobs; ++i) {
    const auto n = i * 1000u;
    right = take(timer) == n * (n + 1u) / 2u && right;
  }
  check("the results are right and in order", right);
  check("nothing is left over", !g_runner.try_take().has_value() && g_runner.under_way() == 0u);
}

// What came of holding core 1 again and again.
struct Holds {
  unsigned held{0u};
  unsigned moved{0u};  // it went on all the same
  unsigned read{0u};
  std::uint64_t longest_us{0u};
  std::optional<hal::FlashUniqueId> id{};
  bool same_id{true};
};

void read_flash_in_hold(const auto& timer, Holds& holds) {
  const auto asked = timer.now_us();
  const auto hold = hold_core1(timer);
  if (!hold) {
    return;
  }
  holds.longest_us = std::max(holds.longest_us, timer.now_us() - asked);
  ++holds.held;
  const auto before = g_steps;
  if (const auto id = hal::Flash{}.read_unique_id()) {  // turns the flash off and on
    ++holds.read;
    holds.same_id = holds.same_id && (!holds.id || *holds.id == *id);
    holds.id = *id;
  }
  timer.busy_wait_us(20u);
  holds.moved += g_steps == before ? 0u : 1u;
}

void check_lockout(const auto& timer) {
  const auto begin = g_steps;
  check("a long job is started", g_runner.try_submit(sum, Range{1u, kLongJob}) && wait_for_step(timer, begin));

  auto holds = Holds{};
  for (auto i = 0u; i < kFlashReads; ++i) {
    read_flash_in_hold(timer, holds);
    timer.busy_wait_us(50u);
  }
  io::println("  core 1 held {} times, stopped within {} us", holds.held, holds.longest_us);
  check("it was held every time", holds.held == kFlashReads);
  check("it stood still every time", holds.moved == 0u);
  check("the flash was off and on every time", holds.read == kFlashReads && holds.same_id);
  check("the job was still running after that", !g_runner.try_take().has_value());
  check("and its result is right", take(timer) == kLongJobSum);
}

// A hold that is given up: core 1 finds its word later, and must not stop for it.
void check_late_answer(const auto& timer) {
  const auto begin = g_steps;
  check("a job without interrupts is started",
        g_runner.try_submit(mask_interrupts, Range{}) && wait_for_step(timer, begin));
  check("core 1 cannot be held in it", !hold_core1(timer));
  check("the job ends", take(timer) == 7u);
  check("core 1 goes on after it", g_runner.try_submit(core_of, Range{}) && take(timer) == 1u);
}

void check_second_hold(const auto& timer) {
  const auto begin = g_steps;
  check("a long job is started", g_runner.try_submit(sum, Range{1u, kLongJob}) && wait_for_step(timer, begin));
  auto held = hold_core1(timer);
  const auto stopped_at = g_steps;
  const auto asked = timer.now_us();
  const auto refused = !hold_core1(timer);
  const auto at_once = timer.now_us() - asked < kHoldUs / 10u;
  timer.busy_wait_us(100u);
  check("a second hold is refused at once", static_cast<bool>(held) && refused && at_once);
  check("and core 1 still stands", g_steps == stopped_at);
  held.release();
  check("until the first ends", take(timer) == kLongJobSum);
}

void check_restart(const auto& timer, const auto& multicore) {
  multicore.reset_core1();
  g_runner.reset();
  check("a core in reset is not held", !hold_core1(timer));
  check("core 1 starts again", multicore.launch_core1(core1_main, g_core1_stack).has_value());
  check("and works", g_runner.try_submit(core_of, Range{}) && take(timer) == 1u);
  check("and can be held", static_cast<bool>(hold_core1(timer)));
}

}  // namespace

int main() {
  const auto timer = hal::Timer{};
  const auto multicore = hal::Multicore{};
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  io::println();
  io::println("=== Consulate core 1 worker ===");
  check("core 1 starts", multicore.launch_core1(core1_main, g_core1_stack).has_value());

  auto round = consulate::time::Periodic{1s, timer.now_us()};
  for (auto count = 1u; g_failures == 0u; ++count) {
    io::println("Round {}", count);
    check_runner(timer);
    check_lockout(timer);
    check_late_answer(timer);
    check_second_hold(timer);
    check_restart(timer, multicore);
    io::println("Round {}: {} failures", count, g_failures);
    led.toggle();
    while (!round.due(timer.now_us())) {
    }
  }
  for (;;) {
  }
}
