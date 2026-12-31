// Lists the Wi-Fi networks nearby, on a Pico W (scripts/build --baremetal --board pico_w). The LED, which is on the
// wireless chip too, is on while a scan runs.
//   [s] scans again

#include <cstddef>
#include <cstdint>

#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "cyw43/Cyw43.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/UsbSerial.hpp"

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

namespace io = consulate::io;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};

wifi::ScanResults g_results;

void print_results() {
  io::println("{:<32}  {:>4}  {:>2}  {:<8}  {}", "SSID", "dBm", "Ch", "Security", "BSSID");
  for (const auto& network : g_results.networks()) {
    const auto ssid = wifi::printable_ssid(network.ssid());
    const auto& b = network.bssid;
    io::println("{:<32}  {:>4}  {:>2}  {:<8}  {:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}",
                network.ssid_length == 0u ? "(hidden)" : ssid.view(), network.rssi, network.channel,
                wifi::name(network.security), b[0], b[1], b[2], b[3], b[4], b[5]);
  }
  io::println("{} access points{}", g_results.networks().size(),
              g_results.truncated() ? ", the strongest of more" : "");
}

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Lists the Wi-Fi networks nearby">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

}  // namespace

int main() {
  // Before USB: starting the chip blocks for longer than a host waits for a new device to answer.
  auto radio = cyw43::Cyw43::start();
  if (radio) {
    radio = cyw43::Cyw43::enable_station();
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  if (radio) {
    led.init();
  }

  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto scanning = false;

  const auto scan = [&] {
    if (!radio) {
      io::println("The wireless chip did not start: {}", wifi::name(radio.error()));
      return;
    }
    if (const auto started = cyw43::Cyw43::start_scan(g_results); !started) {
      io::println("Cannot scan: {}", wifi::name(started.error()));
      return;
    }
    io::println("Scanning...");
    scanning = true;
    led.on();
  };

  auto commands = io::CommandTable{
      io::Command{"s", "scan", scan},
      io::HelpCommand{"h"},
  };
  auto link = io::EdgeDetector{};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    cyw43::Cyw43::poll();

    if (scanning) {
      const auto finished = cyw43::Cyw43::scan_finished();
      if (!finished || *finished) {
        scanning = false;
        led.off();
        if (!finished) {
          io::println("The scan failed: {}", wifi::name(finished.error()));
        } else {
          print_results();
        }
      }
    }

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
      const auto mac = cyw43::Cyw43::mac_address();
      io::println();
      io::println("=== Consulate Wi-Fi scan ===");
      io::println("Address {:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
      commands.print_help();
      if (!scanning) {
        scan();
      }
    }
    cyw43::Cyw43::wait(1000u);
  }
}
