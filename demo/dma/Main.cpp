// DMA: completion interrupt, the checksum sniffer, address rings, control blocks and SPI. Every line ends in ok or
// FAIL.
//   [m] memory to memory, with the completion interrupt on DMA_IRQ_0
//   [c] sniffer: CRC-32, CRC-16/CCITT and sum, checked against the standard values for "123456789"
//   [r] address ring: a 4-word source read round and round into 16 words
//   [b] control blocks: a second channel feeds the first one a list of source addresses
//   [s] SPI0 full duplex on two channels; needs a jumper from GP19 (TX) to GP16 (RX)

#include <array>
#include <cstddef>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Dma.hpp"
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
constexpr auto kTimeoutUs = std::uint32_t{100'000u};

using Data = rp2040::hal::DmaChannel<0>;
using Control = rp2040::hal::DmaChannel<1>;
using Sniffer = rp2040::hal::DmaSniffer<rp2040::HwAtomicOps>;

unsigned g_failures = 0u;
volatile std::uint32_t g_irqs = 0u;

void on_dma_irq0() {
  auto dma = Data{};
  if (dma.irq_pending()) {
    dma.clear_irq();
    g_irqs = g_irqs + 1u;
  }
}

std::uintptr_t address_of(const volatile void* p) { return reinterpret_cast<std::uintptr_t>(p); }

void check(const char* what, std::uint32_t got, std::uint32_t want) {
  const auto ok = got == want;
  g_failures += ok ? 0u : 1u;
  io::println("  {}: {} (want {}) {}", what, got, want, ok ? "ok" : "FAIL");
}

template <typename Done>
bool wait_for(Done&& done) {
  const auto timer = rp2040::hal::Timer{};
  const auto start = timer.now_us();
  while (!done()) {
    if (timer.now_us() - start > kTimeoutUs) {
      return false;
    }
  }
  return true;
}

std::array<std::uint32_t, 256> g_source;
std::array<std::uint32_t, 256> g_dest;

void run_memory() {
  g_failures = 0u;
  for (auto i = std::size_t{0}; i < g_source.size(); ++i) {
    g_source[i] = static_cast<std::uint32_t>(i) * 0x01010101u + 7u;
    g_dest[i] = 0u;
  }
  auto dma = Data{};
  const auto before = g_irqs;
  dma.clear_irq();
  dma.set_irq_enabled(true);
  dma.start_transfer(address_of(g_source.data()), address_of(g_dest.data()), g_source.size());
  check("completion interrupt",
        wait_for([&] {
          return g_irqs != before;
        })
            ? 1u
            : 0u,
        1u);
  dma.set_irq_enabled(false);
  auto wrong = std::uint32_t{0u};
  for (auto i = std::size_t{0}; i < g_source.size(); ++i) {
    wrong += g_dest[i] == g_source[i] ? 0u : 1u;
  }
  check("words copied wrong", wrong, 0u);
  io::println("memory: {} failures", g_failures);
}

void sniff(const char* what, void (Sniffer::*enable)(unsigned) noexcept, std::uint32_t want,
           std::uint32_t mask = 0xffffffffu) {
  static constexpr char kText[] = "123456789";
  static auto sink = std::array<std::uint8_t, 9>{};
  auto dma = Data{};
  auto sniffer = Sniffer{rp2040::regs::svd::dma()};
  auto cfg = Data::default_config();
  cfg.data_size = rp2040::hal::DmaDataSize::SizeByte;
  cfg.sniff = true;
  (sniffer.*enable)(Data::kChannel);
  dma.start_transfer(address_of(kText), address_of(sink.data()), sink.size(), cfg);
  (void)wait_for([&] {
    return !dma.is_busy();
  });
  check(what, sniffer.result() & mask, want);
  sniffer.disable();
}

void run_sniffer() {
  g_failures = 0u;
  sniff("CRC-32", &Sniffer::enable_crc32, 0xcbf43926u);
  sniff("CRC-16/CCITT", &Sniffer::enable_crc16_ccitt, 0x29b1u, 0xffffu);
  sniff("sum", &Sniffer::enable_sum, 477u);
  io::println("sniffer: {} failures", g_failures);
}

void run_ring() {
  g_failures = 0u;
  alignas(16) static auto pattern = std::array<std::uint32_t, 4>{11u, 22u, 33u, 44u};
  static auto out = std::array<std::uint32_t, 16>{};
  auto dma = Data{};
  auto cfg = Data::default_config();
  cfg.ring_bits = 4u;  // 16 bytes
  dma.start_transfer(address_of(pattern.data()), address_of(out.data()), out.size(), cfg);
  (void)wait_for([&] {
    return !dma.is_busy();
  });
  auto wrong = std::uint32_t{0u};
  for (auto i = std::size_t{0}; i < out.size(); ++i) {
    wrong += out[i] == pattern[i % 4u] ? 0u : 1u;
  }
  check("words wrong", wrong, 0u);
  io::println("ring: {} failures", g_failures);
}

void run_control_blocks() {
  g_failures = 0u;
  static constexpr auto kA = std::array<std::uint32_t, 4>{1u, 2u, 3u, 4u};
  static constexpr auto kB = std::array<std::uint32_t, 4>{5u, 6u, 7u, 8u};
  static constexpr auto kC = std::array<std::uint32_t, 4>{9u, 10u, 11u, 12u};
  static auto blocks = std::array<std::uintptr_t, 4>{};
  static auto out = std::array<std::uint32_t, 12>{};
  blocks = {address_of(kC.data()), address_of(kA.data()), address_of(kB.data()), 0u};  // 0 ends the list
  out = {};

  auto data = Data{};
  auto control = Control{};

  // The data channel copies 4 words, then asks the control channel for the next source. Its write address runs on from
  // block to block, and with irq_quiet it only raises its interrupt at the end of the list.
  auto data_cfg = Data::default_config();
  data_cfg.chain_to = Control::kChannel;
  data_cfg.irq_quiet = true;
  data.set_write_addr(address_of(out.data()));
  data.set_transfer_count(4u);
  data.configure(data_cfg);
  data.clear_irq();

  auto control_cfg = Control::default_config();
  control_cfg.incr_write = false;
  control.start_transfer(address_of(blocks.data()), data.read_addr_trigger_reg(), 1u, control_cfg);

  // Line 0 is enabled in the channel's mask only while waiting, so INTS0 shows the flag; the NVIC handler clears it.
  const auto before = g_irqs;
  data.set_irq_enabled(true);
  check("end-of-list interrupt",
        wait_for([&] {
          return g_irqs != before;
        })
            ? 1u
            : 0u,
        1u);
  data.set_irq_enabled(false);
  static constexpr auto kWant = std::array<std::uint32_t, 12>{9u, 10u, 11u, 12u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
  auto wrong = std::uint32_t{0u};
  for (auto i = std::size_t{0}; i < out.size(); ++i) {
    wrong += out[i] == kWant[i] ? 0u : 1u;
  }
  check("words wrong", wrong, 0u);
  io::println("control blocks: {} failures", g_failures);
}

void run_spi() {
  g_failures = 0u;
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Spi0>();
  auto spi = rp2040::board::pico::Spi0{};
  if (!spi.init({.baudrate_hz = 1'000'000u}).has_value()) {
    io::println("  SPI init FAIL");
    return;
  }
  static auto tx = std::array<std::uint8_t, 64>{};
  static auto rx = std::array<std::uint8_t, 64>{};
  for (auto i = std::size_t{0}; i < tx.size(); ++i) {
    tx[i] = static_cast<std::uint8_t>(i * 7u + 1u);
    rx[i] = 0u;
  }
  auto send = Data{};
  auto receive = Control{};

  auto rx_cfg = Control::default_config();
  rx_cfg.data_size = rp2040::hal::DmaDataSize::SizeByte;
  rx_cfg.incr_read = false;
  rx_cfg.dreq = rp2040::hal::DmaDreq::Spi0Rx;
  receive.start_transfer(spi.data_reg_addr(), address_of(rx.data()), rx.size(), rx_cfg);

  auto tx_cfg = Data::default_config();
  tx_cfg.data_size = rp2040::hal::DmaDataSize::SizeByte;
  tx_cfg.incr_write = false;
  tx_cfg.dreq = rp2040::hal::DmaDreq::Spi0Tx;
  send.start_transfer(address_of(tx.data()), spi.data_reg_addr(), tx.size(), tx_cfg);

  check("finished",
        wait_for([&] {
          return !send.is_busy() && !receive.is_busy();
        })
            ? 1u
            : 0u,
        1u);
  auto wrong = std::uint32_t{0u};
  for (auto i = std::size_t{0}; i < tx.size(); ++i) {
    wrong += rx[i] == tx[i] ? 0u : 1u;
  }
  check("bytes wrong (jumper GP19-GP16)", wrong, 0u);
  spi.deinit();
  io::println("spi: {} failures", g_failures);
}

}  // namespace

// Not board::StatusLed: on a Pico W that is GP16, which the SPI loopback needs, so there this demo has no LED.
static_assert(rp2040::hal::pins_are_exclusive<rp2040::board::pico::LedPin, rp2040::board::pico::Spi0>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Checks DMA: memory, sniffer, rings, control blocks and SPI">,
                  info::Pins<"LED", rp2040::board::pico::LedPin>, info::Port<rp2040::board::pico::Spi0>>;

int main() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Dma>();
  rp2040::hal::Nvic{}.attach<rp2040::hal::Irq::Dma0>(on_dma_irq0);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  auto commands = io::CommandTable{
      io::Command{"m", "memory copy with completion interrupt",
                  [] {
                    run_memory();
                  }},
      io::Command{"c", "checksum sniffer",
                  [] {
                    run_sniffer();
                  }},
      io::Command{"r", "address ring",
                  [] {
                    run_ring();
                  }},
      io::Command{"b", "control blocks",
                  [] {
                    run_control_blocks();
                  }},
      io::Command{"s", "SPI loopback (jumper GP19-GP16)",
                  [] {
                    run_spi();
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
      io::println("=== Consulate DMA Demo ===");
      commands.print_help();
    }
    if (heartbeat.due(timer.now_us())) {
      led.toggle();
    }
  }
}
