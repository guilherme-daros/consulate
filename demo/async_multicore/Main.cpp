#include <cstdint>
#include <utility>

#include "consulate/async/Async.hpp"
#include "consulate/async/TimerQueue.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/sync/RingBuffer.hpp"
#include "consulate/time/Chrono.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/FifoDoorbell.hpp"
#include "rp2040/hal/Multicore.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/TimerAlarm.hpp"
#include "rp2040/usb/AsyncUsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal async dual-core demo: one executor per core, zero pico-sdk, zero newlib, zero heap.
//
//   Core 0: USB console. Its tasks sleep until a key arrives, a terminal attaches, or Core 1 reports a result.
//   Core 1: a worker task that sleeps until Core 0 rings the job bell, and a blink task on Core 1's own timer alarm.
//
// A task can only be woken from its own core, so cores talk through a FifoDoorbell: Core 0 pushes a job into a
// lock-free single-producer/single-consumer RingBuffer, then rings; Core 1's FIFO interrupt turns the ring into a
// local wake-up (and ends its `wfi`). The reply travels the same way in the other direction.

namespace {

using Doorbell = rp2040::hal::SioDoorbell;

constexpr std::uint32_t kJobBell = Doorbell::bell(0);     // Core 0 -> Core 1: a job is waiting in g_jobs
constexpr std::uint32_t kResultBell = Doorbell::bell(1);  // Core 1 -> Core 0: a result is waiting in g_results

struct Job {
  std::uint32_t id{};
  std::uint32_t rounds{};
};

struct Result {
  std::uint32_t id{};
  std::uint32_t checksum{};
  std::uint32_t micros{};
  std::uint32_t core{};
};

// When a terminal attaches, the host's tty can still have ECHO on for a moment and bounce everything we print straight
// back at us. Ignore input for this long after a connect, and print the banner only once it is over.
constexpr auto kSettleTime = 300ms;

enum class PoolId { Core0, Core1 };

using Runtime0 = async::Runtime<4, 128, PoolId::Core0>;
// Slot sizes come from the real coroutine frames: Core 0 tasks need up to about 104 bytes; the worker needs more than
// 128 (it keeps a Job, a Result and two awaiters alive across suspension points) and fits in 144. A frame that does not
// fit makes spawn() fail, which this demo shows as a fast LED blink.
using Runtime1 = async::Runtime<3, 160, PoolId::Core1>;

rp2040::hal::Core1Stack<512> g_core1_stack;
sync::RingBuffer<Job, 8> g_jobs;        // producer: Core 0 console, consumer: Core 1 worker
sync::RingBuffer<Result, 8> g_results;  // producer: Core 1 worker, consumer: Core 0 results task

// Each core owns one doorbell and calls on_irq() from its own FIFO interrupt.
Doorbell g_bell0;
Doorbell g_bell1;

auto g_led = rp2040::board::StatusLed{};
auto g_timer = rp2040::hal::Timer{};
auto g_alarm0 = rp2040::hal::TimerAlarm<0>{g_timer};  // Core 0's sleep timer
auto g_sleeper0 = async::TimerQueue{g_alarm0};
auto g_alarm1 = rp2040::hal::TimerAlarm<1>{g_timer};  // Core 1's private sleep timer
auto g_sleeper1 = async::TimerQueue{g_alarm1};

std::uint32_t g_next_job_id = 1u;                  // Core 0 only
std::uint32_t g_jobs_sent = 0u;                    // Core 0 only
std::uint32_t g_jobs_done = 0u;                    // Core 0 only
auto g_ignore_input_until_us = std::uint64_t{0u};  // Core 0 only

// --- Core 1 ---

std::uint32_t crunch(std::uint32_t rounds) {
  auto state = std::uint32_t{0x1badb002u};
  for (auto i = 0u; i < rounds; ++i) {
    state = state * 1664525u + 1013904223u;
    state ^= state >> 13u;
  }
  return state;
}

// Sleeps until Core 0 rings the job bell. Between jobs Core 1 sits in wfi.
Runtime1::Task worker_task() {
  const auto core = rp2040::hal::Multicore{}.core_num();
  while (true) {
    (void)co_await g_bell1.wait(kJobBell);
    while (const auto job = g_jobs.try_pop()) {
      const auto start_us = g_timer.now_us();
      const auto checksum = crunch(job->rounds);
      const auto micros = static_cast<std::uint32_t>(g_timer.now_us() - start_us);
      while (!g_results.try_push(Result{job->id, checksum, micros, core})) {
        co_await g_sleeper1.sleep_for(1ms);  // Result queue full: wait for Core 0 to drain it.
      }
      g_bell1.ring(kResultBell);
    }
  }
}

Runtime1::Task blink_task() {
  auto next_us = g_sleeper1.now_us();
  while (true) {
    next_us += std::chrono::microseconds{250ms}.count();
    co_await g_sleeper1.sleep_until(next_us);
    g_led.toggle();
  }
}

void on_core1_fifo_irq() { g_bell1.on_irq(); }
void on_core1_timer_irq() {
  g_alarm1.acknowledge();
  g_sleeper1.on_alarm();
}

[[noreturn]] void core1_main() {
  // The NVIC is core-local: Core 1 enables its own interrupts. The handlers were installed in the shared vector table
  // by Core 0 before launch.
  auto nvic = rp2040::hal::Nvic{};
  g_alarm1.enable();
  nvic.enable<rp2040::hal::Irq::Timer1>().enable<rp2040::hal::Irq::SioProc1>();

  auto executor = Runtime1::Executor{};
  const auto spawned = executor.spawn(worker_task()).spawn(blink_task());
  if (!spawned) {
    while (true) {
      g_led.toggle();
      g_timer.busy_wait(50ms);
    }
  }
  executor.run_forever([] {
    asm volatile("wfi");
  });
}

// --- Core 0 ---

void on_core0_fifo_irq() { g_bell0.on_irq(); }
void on_core0_timer_irq() {
  g_alarm0.acknowledge();
  g_sleeper0.on_alarm();
}

void print_banner() {
  io::println();
  io::println("=== Consulate Bare-Metal Async Dual Core ===");
  io::println("Core 0 console | Core 1 worker, each core sleeps in wfi until woken");
}

bool submit_job(std::uint32_t rounds) {
  if (!g_jobs.try_push(Job{g_next_job_id, rounds})) {
    return false;
  }
  ++g_next_job_id;
  ++g_jobs_sent;
  g_bell0.ring(kJobBell);  // The job is in the queue before the bell: the FIFO write publishes it.
  return true;
}

auto g_commands = io::CommandTable{
    io::Command{"j", "run a short job on Core 1",
                [] {
                  if (!submit_job(50'000u)) {
                    io::println("job queue is full");
                  }
                }},
    io::Command{"l", "run a long job on Core 1",
                [] {
                  if (!submit_job(2'000'000u)) {
                    io::println("job queue is full");
                  }
                }},
    io::Command{"s", "status",
                [] {
                  io::println("jobs sent {}, results received {}", g_jobs_sent, g_jobs_done);
                }},
    io::HelpCommand{"h"},
    io::Command{"\r\n", "",
                [] {
                  io::println();
                }},
};

Runtime0::Task console_task() {
  auto& usb = rp2040::usb::usb_stream();
  while (true) {
    const auto key = static_cast<char>(co_await usb.read_byte());
    if (g_sleeper0.now_us() < g_ignore_input_until_us) {
      continue;  // Probably our own output echoed back by the host.
    }
    if (!g_commands.dispatch(key)) {
      io::println("unknown key '{}' (press h for help)", key);
    }
  }
}

Runtime0::Task link_task() {
  auto& usb = rp2040::usb::usb_stream();
  auto connected = usb.backend().connected();
  auto greeted = false;  // The port may close and reopen while we settle (stty, then tio): one banner is enough.
  while (true) {
    if (connected) {
      g_ignore_input_until_us = g_sleeper0.now_us() + std::chrono::microseconds{kSettleTime}.count();
      co_await g_sleeper0.sleep_for(kSettleTime);
      if (usb.backend().connected() && !greeted) {
        print_banner();
        g_commands.print_help();
        greeted = true;
      }
    } else {
      greeted = false;
    }
    connected = co_await usb.connection_changed();
  }
}

// Woken by Core 1's ring, not by polling.
Runtime0::Task results_task() {
  while (true) {
    (void)co_await g_bell0.wait(kResultBell);
    while (const auto result = g_results.try_pop()) {
      ++g_jobs_done;
      io::println("job #{} done on Core {}: checksum {} in {} us", result->id, result->core, result->checksum,
                  result->micros);
    }
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Coroutines on both cores that wake each other">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>>;

int main() {
  auto usb = rp2040::usb::UsbSerial{};
  auto multicore = rp2040::hal::Multicore{};
  g_led.init(/*initial_on=*/false);

  // Handlers go into the shared vector table now; each core enables its own line.
  auto nvic = rp2040::hal::Nvic{};
  g_alarm0.enable();
  nvic.set_handler<rp2040::hal::Irq::SioProc1>(on_core1_fifo_irq)
      .set_handler<rp2040::hal::Irq::Timer1>(on_core1_timer_irq)
      .attach<rp2040::hal::Irq::SioProc0>(on_core0_fifo_irq)
      .attach<rp2040::hal::Irq::Timer0>(on_core0_timer_irq);

  const auto launched = multicore.launch_core1(core1_main, g_core1_stack);

  auto executor = Runtime0::Executor{};
  const auto spawned = executor.spawn(rp2040::usb::usb_service_task<Runtime0::Task>())
                           .spawn(console_task())
                           .spawn(link_task())
                           .spawn(results_task());
  if (!launched.has_value() || !spawned) {
    while (true) {  // Core 1 failed to start, or a task does not fit its slot.
      g_led.toggle();
      g_timer.busy_wait(50ms);
    }
  }
  executor.run_forever([] {
    asm volatile("wfi");
  });
}
