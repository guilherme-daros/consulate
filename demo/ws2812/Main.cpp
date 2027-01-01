// A strip of WS2812 LEDs on GP2, driven by PIO and fed by DMA: a slowly moving rainbow, at low brightness.
// Wire the strip's DIN to GP2, and share ground; power a few LEDs from VBUS (5 V).
//   [t] sends one frame and checks that it took the 30 us per LED the protocol needs

#include <array>
#include <cstddef>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Pio.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"
#include "ws2812.pio.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;
using namespace std::chrono_literals;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};
constexpr auto kPin = 2u;
constexpr auto kLeds = std::size_t{30u};

using Sm = rp2040::hal::PioStateMachine<0, 0>;
using Dma = rp2040::hal::DmaChannel<0>;

std::array<std::uint32_t, kLeds> g_frame;

// The strip takes green, red, blue, most significant bit first: the top 24 bits of the FIFO word.
constexpr std::uint32_t grb(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
  return (std::uint32_t{g} << 24u) | (std::uint32_t{r} << 16u) | (std::uint32_t{b} << 8u);
}

// A colour wheel of 96 steps, at most 32 of 255 bright.
constexpr std::uint32_t wheel(std::uint32_t step) {
  const auto phase = (step % 96u) / 32u;
  const auto up = static_cast<std::uint8_t>(step % 32u);
  const auto down = static_cast<std::uint8_t>(31u - up);
  if (phase == 0u) {
    return grb(down, up, 0u);
  }
  if (phase == 1u) {
    return grb(0u, down, up);
  }
  return grb(up, 0u, down);
}

void draw_rainbow(std::uint32_t step) {
  for (auto i = std::size_t{0}; i < kLeds; ++i) {
    g_frame[i] = wheel(step + static_cast<std::uint32_t>(i) * 3u);
  }
}

void send(Sm& sm, Dma& dma) {
  auto cfg = Dma::default_config();
  cfg.incr_write = false;
  cfg.dreq = Sm::dreq_tx();
  dma.start_transfer(reinterpret_cast<std::uintptr_t>(g_frame.data()), sm.tx_fifo_addr(), kLeds, cfg);
}

void time_frame(Sm& sm, Dma& dma) {
  const auto timer = rp2040::hal::Timer{};
  timer.busy_wait_us(1'000u);  // let the previous frame finish and latch
  const auto start = timer.now_us();
  send(sm, dma);
  while (dma.is_busy() || !sm.tx_empty()) {
  }
  const auto took = timer.now_us() - start;
  // The DMA is done once the last words are in the FIFO; the FIFO empties one word (30 us) before the line goes quiet.
  const auto want = std::uint64_t{(kLeds - 1u) * 30u};
  const auto ok = took + 5u >= want && took <= want + 10u;
  io::println("  {} LEDs: {} us (want about {}) {}", kLeds, took, want, ok ? "ok" : "FAIL");
}

void discard_input(rp2040::usb::UsbSerial& usb) {
  while (usb.read_byte()) {
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Rainbow on a WS2812 LED strip">, info::Pins<"LED", rp2040::board::StatusLedPin>,
                  info::Pins<"WS2812 data", rp2040::hal::GpioPin<kPin>>>;

int main() {
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Pio0>();
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Dma>();

  auto block = rp2040::hal::PioBlock<0>{};
  auto sm = Sm{};
  auto dma = Dma{};
  auto pin = rp2040::hal::GpioPin<kPin>{};

  const auto offset = block.load_program(pio_programs::kWs2812).value_or(0u);
  auto cfg = rp2040::hal::pio_program_config(pio_programs::kWs2812, offset);
  cfg.sideset_base = kPin;
  cfg.shift_out_right = false;
  cfg.autopull = true;
  cfg.pull_thresh = 24u;
  cfg.fifo_join = rp2040::hal::PioFifoJoin::TxOnly;
  const auto div = rp2040::hal::pio_divider_for_hz(rp2040::board::pico::kDefaultSysClockHz, 8'000'000u);
  cfg.clkdiv_int = div.integer;
  cfg.clkdiv_frac = div.frac;
  sm.configure(cfg, offset);
  sm.set_consecutive_pindirs(kPin, 1u, true);
  Sm::take_pin(pin);
  sm.set_enabled(true);

  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto commands = io::CommandTable{
      io::Command{"t", "time one frame",
                  [&] {
                    time_frame(sm, dma);
                  }},
      io::HelpCommand{"h"},
  };

  auto link = io::EdgeDetector{};
  auto animate = consulate::time::Periodic{50ms, timer.now_us()};
  auto step = std::uint32_t{0u};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      greet_at = timer.now_us() + kSettleUs;
    }
    if (!connected || greet_at != 0u) {
      discard_input(usb);
    } else {
      commands.poll(usb);
    }
    if (connected && greet_at != 0u && timer.now_us() >= greet_at) {
      greet_at = 0u;
      io::println();
      io::println("=== Consulate WS2812 Demo (DIN on GP{}) ===", kPin);
      commands.print_help();
    }
    if (animate.due(timer.now_us()) && !dma.is_busy()) {
      draw_rainbow(step);
      send(sm, dma);
      ++step;
    }
  }
}
