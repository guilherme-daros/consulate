// I2S audio, 48 kHz. BCLK GP2, LRCLK GP3, data out GP20, data in GP21, master clock GP22.
// No codec is needed for the self-checks, which end in ok or FAIL:
//   [r] frame rate, 16 and 24 bits, timed against the microsecond timer (nothing to wire)
//   [l] loopback, 16 bits: a counting pattern out, checked on the way back in (jumper GP20-GP21)
//   [L] the same with 24 bits
// With a codec:
//   [t] a 440 Hz tone on both channels     [p] input passed through to output     [x] stop

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Chrono.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/board/StatusLed.hpp"
#include "rp2040/hal/I2s.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;
using namespace std::chrono_literals;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};
constexpr auto kRate = std::uint32_t{48'000u};
constexpr auto kWords = std::size_t{256u};

using Audio = rp2040::board::pico::I2s0;
using MasterClock = rp2040::board::pico::I2s0MasterClock;
using rp2040::hal::I2sDirection;

enum class Mode : std::uint8_t { Off, Tone, Through };

Audio* g_audio = nullptr;
rp2040::hal::I2sBuffers<kWords> g_buffers;
Mode g_mode = Mode::Off;
std::uint32_t g_phase = 0u;

void on_dma_irq0() { (void)g_audio->handle_irq(); }

// A triangle wave: 16-bit, quarter scale.
std::int16_t tone_sample() {
  g_phase += static_cast<std::uint32_t>((std::uint64_t{440u} << 32u) / kRate);
  const auto saw = static_cast<std::int32_t>(g_phase >> 16u) - 32768;
  const auto triangle = (saw < 0 ? -saw : saw) - 16384;
  return static_cast<std::int16_t>(triangle / 2);
}

bool start(Audio& audio, std::uint8_t bits, I2sDirection direction) {
  if (!audio.init({.sample_rate = kRate, .bits = bits, .direction = direction}).has_value()) {
    io::println("  I2S init FAIL");
    return false;
  }
  audio.start(g_buffers);
  return true;
}

void measure_rate(Audio& audio, std::uint8_t bits) {
  const auto rate = audio.init({.sample_rate = kRate, .bits = bits, .direction = I2sDirection::Transmit});
  if (!rate.has_value()) {
    io::println("  I2S init FAIL");
    return;
  }
  audio.start(g_buffers);
  const auto timer = rp2040::hal::Timer{};
  auto blocks = std::uint32_t{0u};
  auto first = std::uint64_t{0u};
  auto last = std::uint64_t{0u};
  const auto begin = timer.now_us();
  while (timer.now_us() - begin < 1'000'000u) {
    if (audio.take()) {
      audio.release();
      last = timer.now_us();
      if (blocks++ == 0u) {
        first = last;
      }
    }
  }
  audio.stop();
  const auto frames_per_block = kWords / (bits == 16u ? 1u : 2u);
  const auto measured = blocks > 1u ? std::uint64_t{blocks - 1u} * frames_per_block * 1'000'000u / (last - first) : 0u;
  const auto low = *rate - *rate / 500u;
  const auto high = *rate + *rate / 500u;
  const auto ok = measured >= low && measured <= high && audio.missed_blocks() == 0u;
  io::println("  {} bits: {} frames/s (divider gives {}), {} missed {}", bits, measured, *rate, audio.missed_blocks(),
              ok ? "ok" : "FAIL");
}

// Checks that 1, 2, 3, ... comes in without a gap.
struct PatternCheck {
  std::uint32_t expected = 1u;
  bool synced = false;  // silence comes back until the pattern arrives
  std::uint32_t received = 0u;
  std::uint32_t wrong = 0u;

  void take(std::span<const std::uint32_t> words) {
    for (const auto word : words) {
      synced = synced || word != 0u;
      if (synced) {
        wrong += word == expected ? 0u : 1u;
        expected = word + 1u;
        ++received;
      }
    }
  }
};

// Sends 1, 2, 3, ... and checks that what comes back counts on without a gap.
void loopback(Audio& audio, std::uint8_t bits) {
  if (!start(audio, bits, I2sDirection::Duplex)) {
    return;
  }
  const auto timer = rp2040::hal::Timer{};
  auto next = std::uint32_t{1u};
  auto check = PatternCheck{};
  const auto begin = timer.now_us();
  while (timer.now_us() - begin < 1'000'000u) {
    const auto half = audio.take();
    if (!half) {
      continue;
    }
    check.take(half->in);
    for (auto& word : half->out) {
      word = next++;
    }
    audio.release();
  }
  audio.stop();
  const auto ok = check.received > 40'000u && check.wrong == 0u && audio.missed_blocks() == 0u;
  io::println("  {} bits: {} words back, {} wrong, {} missed (jumper GP20-GP21) {}", bits, check.received, check.wrong,
              audio.missed_blocks(), ok ? "ok" : "FAIL");
}

void play(Audio& audio, Mode mode) {
  g_mode = mode;
  const auto direction = mode == Mode::Tone ? I2sDirection::Transmit : I2sDirection::Duplex;
  if (start(audio, 16u, direction)) {
    io::println("  {} ([x] stops)", mode == Mode::Tone ? "440 Hz tone" : "passing input through");
  }
}

void stop(Audio& audio) {
  audio.stop();
  if (g_mode != Mode::Off) {
    io::println("  stopped, {} missed blocks", audio.missed_blocks());
  }
  g_mode = Mode::Off;
}

void service(Audio& audio) {
  if (g_mode == Mode::Off) {
    return;
  }
  const auto half = audio.take();
  if (!half) {
    return;
  }
  if (g_mode == Mode::Tone) {
    for (auto& word : half->out) {
      const auto sample = static_cast<std::uint16_t>(tone_sample());
      word = (std::uint32_t{sample} << 16u) | sample;
    }
  } else {
    for (auto i = std::size_t{0}; i < half->out.size(); ++i) {
      half->out[i] = half->in[i];
    }
  }
  audio.release();
}

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::StatusLedPin, Audio, MasterClock>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"I2S audio: tone, pass-through and self-checks">,
                                     info::Pins<"LED", rp2040::board::StatusLedPin>,
                                     info::Pins<"BCLK|LRCLK|DOUT|DIN", Audio>, info::Pins<"MCLK", MasterClock>>;

int main() {
  auto led = rp2040::board::StatusLed{};
  led.init(/*initial_on=*/false);
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Pio0>();
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Dma>();

  auto audio = Audio{};
  auto mclk = MasterClock{};
  g_audio = &audio;
  rp2040::hal::Nvic{}.attach<rp2040::hal::Irq::Dma0>(on_dma_irq0);
  (void)mclk.start({.sample_rate = kRate});

  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto commands = io::CommandTable{
      io::Command{"r", "check the frame rate",
                  [&] {
                    stop(audio);
                    measure_rate(audio, 16u);
                    measure_rate(audio, 24u);
                  }},
      io::Command{"l", "loopback, 16 bits",
                  [&] {
                    stop(audio);
                    loopback(audio, 16u);
                  }},
      io::Command{"L", "loopback, 24 bits",
                  [&] {
                    stop(audio);
                    loopback(audio, 24u);
                  }},
      io::Command{"t", "440 Hz tone",
                  [&] {
                    play(audio, Mode::Tone);
                  }},
      io::Command{"p", "pass input through",
                  [&] {
                    play(audio, Mode::Through);
                  }},
      io::Command{"x", "stop",
                  [&] {
                    stop(audio);
                  }},
      io::HelpCommand{"h"},
  };

  auto link = io::EdgeDetector{};
  auto heartbeat = consulate::time::Periodic{250ms, timer.now_us()};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    service(audio);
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
      io::println("=== Consulate I2S Demo (BCLK GP2, LRCLK GP3, DOUT GP20, DIN GP21, MCLK GP22) ===");
      commands.print_help();
    }
    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
