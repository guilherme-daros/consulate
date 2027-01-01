// Copies flash to RAM with the DMA, in the background (hal::FlashStream) and at full speed (hal::read_flash_bulk), and
// checks the copies. pico-examples calls these xip_stream and ssi_dma. No wiring. The console is UART0, GP0 (TX) / GP1
// (RX), 115200 8N1. The checks run once a second until one fails; every line ends in ok or FAIL.

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/FlashDma.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/XipCache.hpp"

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
constexpr auto kInfo =
    info::entries<info::Description<"Copies flash to RAM with the DMA">, info::Port<rp2040::board::pico::Uart0>>;

auto g_failures = 0u;

void check(std::string_view what, bool ok) {
  g_failures += ok ? 0u : 1u;
  io::println("  {} {}", what, ok ? "ok" : "FAIL");
}

constexpr auto kWords = std::size_t{1024u};
constexpr auto kNothing = std::uint32_t{0xdeadbeefu};
using Block = std::array<std::uint32_t, kWords>;

// In flash.
alignas(8) constexpr auto kData = [] {
  auto data = Block{};
  auto value = std::uint32_t{0x1badb002u};
  for (auto& word : data) {
    value = value * 1'664'525u + 1'013'904'223u;
    word = value;
  }
  return data;
}();

auto g_copy = Block{};

[[nodiscard]] std::uint32_t data_offset() { return hal::flash_offset_of(kData.data()); }

[[nodiscard]] bool copied(std::size_t words) {
  return std::equal(g_copy.begin(), g_copy.begin() + words, kData.begin()) &&
         std::all_of(g_copy.begin() + words, g_copy.end(), [](std::uint32_t word) {
           return word == kNothing;
         });
}

void check_stream(const hal::Timer<>& timer) {
  io::println("In the background");
  auto stream = hal::FlashStream<0>{};
  g_copy.fill(kNothing);
  auto start = timer.now_us();
  auto started = stream.start(data_offset(), g_copy).has_value();
  auto turns = 0u;
  while (stream.busy()) {
    ++turns;
  }
  auto took = timer.now_us() - start;
  io::println("  {} bytes in {} us, and the program went round {} times", sizeof(g_copy), took, turns);
  check("the copy is right", started && copied(kWords));
  check("the program went on meanwhile", turns > 10u);

  // Part of the way, and then again from the start: nothing of the first may turn up in the second.
  g_copy.fill(kNothing);
  auto other = hal::FlashStream<1>{};
  auto channel = hal::DmaChannel<2>{};
  started = stream.start(data_offset() + 4u, g_copy).has_value();
  const auto second = other.start(data_offset(), g_copy);
  const auto bulk = hal::read_flash_bulk(channel, data_offset(), g_copy);
  const auto went_on = stream.busy();
  stream.stop();  // nothing is printed before this: that would take longer than the stream
  constexpr auto kBusy = std::unexpected{hal::FlashReadError::Busy};
  check("a second one is refused, and a bulk read", started && went_on && second == kBusy && bulk == kBusy);
  check("it can be stopped", !stream.busy() && g_copy.back() == kNothing);
  g_copy.fill(kNothing);
  started = stream.start(data_offset(), std::span{g_copy}.first(100u)).has_value();
  while (stream.busy()) {
  }
  check("and started again, for 100 words", started && copied(100u));
}

void check_bulk(const hal::Timer<>& timer) {
  io::println("At full speed");
  auto dma = hal::DmaChannel<0>{};
  g_copy.fill(kNothing);
  const auto start = timer.now_us();
  const auto all = hal::read_flash_bulk(dma, data_offset(), g_copy);
  const auto took = timer.now_us() - start;
  io::println("  {} bytes in {} us", sizeof(g_copy), took);
  check("the copy is right", all.has_value() && copied(kWords));
  g_copy.fill(kNothing);
  const auto one = hal::read_flash_bulk(dma, data_offset(), std::span{g_copy}.first(1u));
  check("one word too", one.has_value() && copied(1u));
  // The stream's words are others, so none of them can pass for the read's.
  auto stream = hal::FlashStream<1>{};
  const auto streaming = stream.start(data_offset() + 4u, g_copy).has_value();
  stream.stop();
  const auto after = hal::read_flash_bulk(dma, data_offset(), g_copy);
  check("and right after a stream is stopped", streaming && after.has_value() && copied(kWords));
  check("past the end is refused", hal::read_flash_bulk(dma, hal::kFlashSizeBytes - 4u, g_copy) ==
                                       std::unexpected(hal::FlashReadError::OutOfBounds));
}

// Everything between the two readings of the counters is in RAM, as code in flash would use the cache too. True if a
// word that was in the cache still is after a copy, which did not use the cache itself.
template <typename Copy>
[[nodiscard]] bool leaves_the_cache_alone(Copy&& copy) {
  const auto* word = reinterpret_cast<const volatile std::uint32_t*>(kData.data());
  const auto quiet = hal::ScopedIrqDisable{};
  const auto cache = hal::XipCache<>{};
  static_cast<void>(*word);
  cache.reset_counters();
  copy();
  static_cast<void>(*word);
  const auto counts = cache.counts();
  return counts.accesses == 1u && counts.hits == 1u;
}

[[nodiscard, gnu::noinline, gnu::flatten, gnu::section(".time_critical.flash_dma_demo.stream")]] bool stream_and_cache(
    std::uint32_t offset) {
  auto stream = hal::FlashStream<0>{};
  return leaves_the_cache_alone([&] {
    static_cast<void>(stream.start(offset, g_copy));
    while (stream.busy()) {
    }
  });
}

[[nodiscard, gnu::noinline, gnu::flatten, gnu::section(".time_critical.flash_dma_demo.bulk")]] bool bulk_and_cache(
    std::uint32_t offset) {
  auto dma = hal::DmaChannel<0>{};
  return leaves_the_cache_alone([&] {
    static_cast<void>(hal::read_flash_bulk(dma, offset, g_copy));
  });
}

void check_cache() {
  io::println("The cache");
  check("a stream leaves it alone", stream_and_cache(data_offset()));
  check("a bulk read leaves it alone", bulk_and_cache(data_offset()));
}

}  // namespace

int main() {
  const auto timer = hal::Timer<>{};
  io::println();
  io::println("=== Consulate flash DMA ===");

  auto round = consulate::time::Periodic{1s, timer.now_us()};
  for (auto count = 1u; g_failures == 0u; ++count) {
    check_stream(timer);
    check_bulk(timer);
    check_cache();
    io::println("Round {}: {} failures", count, g_failures);
    while (!round.due(timer.now_us())) {
    }
  }
  for (;;) {
  }
}
