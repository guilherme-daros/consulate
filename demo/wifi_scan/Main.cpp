// Lists the Wi-Fi networks nearby, on a Pico W (scripts/build --baremetal --board pico_w). The LED, which is on the
// wireless chip too, is on while a scan runs.
//   [s] scans again

#include <cstddef>
#include <cstdint>
#include <expected>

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

[[nodiscard]] std::expected<void, wifi::Error> start_radio() {
  const auto started = cyw43::Cyw43::start();
  return started ? cyw43::Cyw43::enable_station() : started;
}

// True if a scan is under way.
[[nodiscard]] bool start_scan(const std::expected<void, wifi::Error>& radio, auto& led) {
  if (!radio) {
    io::println("The wireless chip did not start: {}", wifi::name(radio.error()));
    return false;
  }
  if (const auto started = cyw43::Cyw43::start_scan(g_results); !started) {
    io::println("Cannot scan: {}", wifi::name(started.error()));
    return false;
  }
  io::println("Scanning...");
  led.on();
  return true;
}

// True once the scan has ended, one way or the other.
[[nodiscard]] bool finish_scan(auto& led) {
  const auto finished = cyw43::Cyw43::scan_finished();
  if (finished && !*finished) {
    return false;
  }
  led.off();
  if (finished) {
    print_results();
  } else {
    io::println("The scan failed: {}", wifi::name(finished.error()));
  }
  return true;
}

void print_banner() {
  const auto mac = cyw43::Cyw43::mac_address();
  io::println();
  io::println("=== Consulate Wi-Fi scan ===");
  io::println("Address {:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

// A terminal that opens. It gets its greeting once it has settled.
class Arrival {
 public:
  void update(bool connected, std::uint64_t now_us) noexcept {
    if (link_.update(connected) == io::Edge::Rising) {
      greet_at_ = now_us + kSettleUs;
    }
  }

  [[nodiscard]] bool pending() const noexcept { return greet_at_ != 0u; }

  // True once for each.
  [[nodiscard]] bool take(std::uint64_t now_us) noexcept {
    if (greet_at_ == 0u || now_us < greet_at_) {
      return false;
    }
    greet_at_ = 0u;
    return true;
  }

 private:
  io::EdgeDetector link_{};
  std::uint64_t greet_at_{0u};  // 0 = nothing pending
};

// What arrives before the terminal has settled is not typed, and is dropped.
void read_commands(rp2040::usb::UsbSerial& usb, auto& commands, bool settled) {
  if (settled) {
    commands.poll(usb);
    return;
  }
  while (usb.read_byte()) {
  }
}

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Lists the Wi-Fi networks nearby">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

}  // namespace

int main() {
  // Before USB: starting the chip blocks for longer than a host waits for a new device to answer.
  const auto radio = start_radio();
  auto led = rp2040::board::pico_w::OnboardLed{};
  if (radio) {
    led.init();
  }

  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto scanning = false;

  // A failed one leaves a scan that is under way alone.
  const auto scan = [&] {
    scanning = start_scan(radio, led) || scanning;
  };

  auto commands = io::CommandTable{
      io::Command{"s", "scan", scan},
      io::HelpCommand{"h"},
  };
  auto arrival = Arrival{};

  while (true) {
    usb.poll();
    cyw43::Cyw43::poll();

    if (scanning && finish_scan(led)) {
      scanning = false;
    }

    const auto connected = usb.connected();
    arrival.update(connected, timer.now_us());
    read_commands(usb, commands, connected && !arrival.pending());
    if (connected && arrival.take(timer.now_us())) {
      print_banner();
      commands.print_help();
      if (!scanning) {
        scan();
      }
    }
    cyw43::Cyw43::wait(1000u);
  }
}
