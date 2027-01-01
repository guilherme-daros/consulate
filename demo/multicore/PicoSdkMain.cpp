#include <cstdint>
#include <cstdio>

#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Timer.hpp"

// pico-sdk comparison build of the dual-core demo: same protocol as BareMetalMain.cpp, but Core 1 is launched with
// pico_multicore and the mailbox/spinlock use the SDK's hardware_sync / multicore_fifo helpers.

namespace {

enum class Tag : std::uint8_t { SetBlinkPeriodMs = 1, Ping = 2, Pong = 3 };

constexpr std::uint32_t pack(Tag tag, std::uint32_t payload = 0u) {
  return (static_cast<std::uint32_t>(tag) << 24u) | (payload & 0x00ffffffu);
}
constexpr Tag tag_of(std::uint32_t word) { return static_cast<Tag>(word >> 24u); }
constexpr std::uint32_t payload_of(std::uint32_t word) { return word & 0x00ffffffu; }

struct Core1Stats {
  std::uint32_t iterations{};
  std::uint32_t checksum{};
};

Core1Stats g_stats;
spin_lock_t* g_stats_lock = nullptr;

[[noreturn]] void core1_main() {
  rp2040::hal::Timer timer;
  rp2040::board::pico::OnboardLed led{rp2040::hal::kUnowned};  // Core 0 owns it

  auto blink_period_us = std::uint64_t{500'000u};
  auto next_toggle_us = timer.now_us() + blink_period_us;
  auto iterations = std::uint32_t{0u};
  auto state = std::uint32_t{0x1badb002u};

  while (true) {
    while (multicore_fifo_rvalid()) {
      const auto word = multicore_fifo_pop_blocking();
      if (tag_of(word) == Tag::SetBlinkPeriodMs) {
        blink_period_us = std::uint64_t{payload_of(word)} * 1000u;
      } else if (tag_of(word) == Tag::Ping) {
        multicore_fifo_push_blocking(pack(Tag::Pong, get_core_num() + 1u));
      }
    }

    for (auto i = 0u; i < 20'000u; ++i) {
      state = state * 1664525u + 1013904223u;
      state ^= state >> 13u;
    }
    ++iterations;

    const auto saved = spin_lock_blocking(g_stats_lock);
    g_stats = Core1Stats{.iterations = iterations, .checksum = state};
    spin_unlock(g_stats_lock, saved);

    if (timer.now_us() >= next_toggle_us) {
      next_toggle_us += blink_period_us;
      led.toggle();
    }
  }
}

void on_fifo_irq() {
  while (multicore_fifo_rvalid()) {
    const auto word = multicore_fifo_pop_blocking();
    if (tag_of(word) == Tag::Pong) {
      std::printf("pong from Core %u\n", static_cast<unsigned>(payload_of(word) - 1u));
    }
  }
  multicore_fifo_clear_irq();
}

void run_command(int ch, std::uint32_t& blink_ms) {
  switch (ch) {
    case 'p':
      multicore_fifo_push_blocking(pack(Tag::Ping));
      break;
    case '+':
    case '-':
      blink_ms = ch == '+' ? blink_ms / 2u : blink_ms * 2u;
      blink_ms = blink_ms < 25u ? 25u : (blink_ms > 2000u ? 2000u : blink_ms);
      multicore_fifo_push_blocking(pack(Tag::SetBlinkPeriodMs, blink_ms));
      std::printf("blink period -> %u ms\n", static_cast<unsigned>(blink_ms));
      break;
    case 's': {
      const auto saved = spin_lock_blocking(g_stats_lock);
      const auto stats = g_stats;
      spin_unlock(g_stats_lock, saved);
      std::printf("Core 1: iterations=%u checksum=%#010x\n", static_cast<unsigned>(stats.iterations),
                  static_cast<unsigned>(stats.checksum));
      break;
    }
    default:
      break;
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Work on both cores, with FIFO messages and a spinlock">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  stdio_init_all();

  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);

  g_stats_lock = spin_lock_init(static_cast<std::uint32_t>(spin_lock_claim_unused(true)));

  multicore_launch_core1(core1_main);
  irq_set_exclusive_handler(SIO_FIFO_IRQ_NUM(0), on_fifo_irq);
  irq_set_enabled(SIO_FIFO_IRQ_NUM(0), true);

  auto blink_ms = std::uint32_t{500u};
  std::printf("Consulate pico-sdk dual-core demo: [p]ing, [+]/[-] blink, [s]tatus\n");

  while (true) {
    const auto ch = getchar_timeout_us(10'000);
    if (ch == PICO_ERROR_TIMEOUT) {
      continue;
    }
    run_command(ch, blink_ms);
  }
}
