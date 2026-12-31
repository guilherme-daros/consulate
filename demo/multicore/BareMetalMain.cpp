#include <algorithm>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/sync/RingBuffer.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/SpinLock.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 dual-core demo (zero pico-sdk, zero newlib, zero printf, zero heap).
//
//   Core 0: USB CDC console + SIO_IRQ_PROC0 handler that moves Core 1's replies into a lock-free RingBuffer.
//   Core 1: owns the onboard LED (blink period set from Core 0), does background number crunching, and answers
//           pings. Its work counters are shared with Core 0 through a hardware SpinLock<0>.
//
// Core -> core traffic uses the 8-deep SIO mailbox FIFOs; each word is `(tag << 24) | 24-bit payload`.

namespace {

enum class Tag : std::uint8_t {
  SetBlinkPeriodMs = 1,  // Core 0 -> Core 1
  Ping = 2,              // Core 0 -> Core 1
  Pong = 3,              // Core 1 -> Core 0, payload = Core 1's CPUID + 1
};

constexpr std::uint32_t pack(Tag tag, std::uint32_t payload = 0u) {
  return (static_cast<std::uint32_t>(tag) << 24u) | (payload & 0x00ffffffu);
}
constexpr Tag tag_of(std::uint32_t word) { return static_cast<Tag>(word >> 24u); }
constexpr std::uint32_t payload_of(std::uint32_t word) { return word & 0x00ffffffu; }

struct Core1Stats {
  std::uint32_t iterations{};
  std::uint32_t checksum{};
};

constexpr std::uint32_t kMinBlinkMs = 25u;
constexpr std::uint32_t kMaxBlinkMs = 2000u;

rp2040::hal::Core1Stack<512> g_core1_stack;
sync::RingBuffer<std::uint32_t, 16> g_replies;  // producer: SIO_IRQ_PROC0 ISR, consumer: Core 0 main loop
Core1Stats g_stats;                             // guarded by g_stats_lock
rp2040::hal::SpinLock<0> g_stats_lock;

// --- Core 1 ---

[[noreturn]] void core1_main() {
  rp2040::hal::Timer timer;
  rp2040::hal::SioFifo fifo;
  rp2040::hal::Multicore multicore;
  rp2040::board::pico::OnboardLed led{rp2040::hal::kUnowned};  // Core 0 owns and configured it; Core 1 only toggles it

  auto blink = time::Periodic{500ms, timer.now_us()};
  auto iterations = std::uint32_t{0u};
  auto state = std::uint32_t{0x1badb002u};

  while (true) {
    while (const auto word = fifo.try_pop()) {
      switch (tag_of(*word)) {
        case Tag::SetBlinkPeriodMs:
          blink.set_period(std::chrono::milliseconds{payload_of(*word)});
          break;
        case Tag::Ping:
          fifo.push_blocking(pack(Tag::Pong, multicore.core_num() + 1u));
          break;
        default:
          break;
      }
    }

    // A slice of background work: an LCG/xorshift mix that stands in for real number crunching.
    for (auto i = 0u; i < 20'000u; ++i) {
      state = state * 1664525u + 1013904223u;
      state ^= state >> 13u;
    }
    ++iterations;

    {
      const rp2040::hal::SpinLockGuard<0> guard{g_stats_lock};
      g_stats = Core1Stats{.iterations = iterations, .checksum = state};
    }

    if (blink.due(timer.now_us())) {
      led.toggle();
    }
  }
}

// --- Core 0 ---

void on_fifo_irq() {
  rp2040::hal::SioFifo fifo;
  while (const auto word = fifo.try_pop()) {
    (void)g_replies.try_push(*word);
  }
  fifo.clear_status();
}

[[nodiscard]] bool start_core1(const auto& multicore) {
  {
    const rp2040::hal::SpinLockGuard<0> guard{g_stats_lock};
    g_stats = Core1Stats{};
  }
  const auto result = multicore.launch_core1(core1_main, g_core1_stack);
  if (!result) {
    io::println("Core 1 launch failed (error {})", static_cast<std::uint32_t>(result.error()));
  }
  return result.has_value();
}

void print_banner(const auto& multicore) {
  io::println();
  io::println("==========================================");
  io::println(" Consulate — RP2040 Bare-Metal Dual Core");
  io::println(" Console on Core {} | worker on Core 1", multicore.core_num());
  io::println(" SIO FIFO mailbox + SpinLock<0> + RingBuffer");
  io::println("==========================================");
}

// Twice as fast for '+', half as fast for '-'.
constexpr std::uint32_t next_blink_ms(char key, std::uint32_t blink_ms) {
  const auto wanted = (key == '+') ? blink_ms / 2u : blink_ms * 2u;
  return std::clamp(wanted, kMinBlinkMs, kMaxBlinkMs);
}

void print_replies() {
  while (const auto word = g_replies.try_pop()) {
    if (tag_of(*word) == Tag::Pong) {
      io::println("pong from Core {}", payload_of(*word) - 1u);
    }
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Work on both cores, with FIFO messages and a spinlock">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/false);
  rp2040::hal::Timer timer;
  rp2040::hal::Multicore multicore;
  rp2040::hal::SioFifo fifo;
  rp2040::usb::UsbSerial usb;

  // Core 0's FIFO IRQ is core-local: install the handler (shared vector table) and enable it on this core.
  rp2040::hal::Nvic nvic;
  nvic.attach(multicore.fifo_irq(), on_fifo_irq);

  const auto core1_running = start_core1(multicore);
  auto blink_ms = std::uint32_t{500u};
  auto link = io::EdgeDetector{};

  auto commands = io::CommandTable{
      io::Command{"p", "ping Core 1",
                  [&] {
                    if (!fifo.try_push(pack(Tag::Ping))) {
                      io::println("FIFO to Core 1 is full");
                    }
                  }},
      io::Command{"+-", "blink faster/slower",
                  [&](char key) {
                    blink_ms = next_blink_ms(key, blink_ms);
                    if (fifo.try_push(pack(Tag::SetBlinkPeriodMs, blink_ms))) {
                      io::println("blink period -> {} ms", blink_ms);
                    }
                  }},
      io::Command{"s", "status",
                  [&] {
                    const rp2040::hal::SpinLockGuard<0> guard{g_stats_lock};
                    io::println("Core 1: iterations={} checksum={:#010x}", g_stats.iterations, g_stats.checksum);
                  }},
      io::Command{"r", "relaunch Core 1",
                  [&] {
                    if (start_core1(multicore)) {
                      blink_ms = 500u;
                      io::println("Core 1 relaunched");
                    }
                  }},
      io::HelpCommand{"h"},
  };

  auto error_blink = time::Periodic{100ms, timer.now_us()};

  while (true) {
    usb.poll();

    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      print_banner(multicore);
      commands.print_help();
    }

    commands.poll();

    print_replies();

    // If Core 1 never launched, nothing else owns the LED: blink it quickly as an error indicator.
    if (!core1_running && error_blink.due(timer.now_us())) {
      led.toggle();
    }
  }
}
