// A Wi-Fi network of the board's own, on a Pico W (scripts/build --baremetal --board pico_w): it gives addresses to the
// phones and computers that join, and serves them a page that switches the LED. No router is needed, and none is there:
// the network leads nowhere else. A phone may ask whether to stay on it, or load the page over its mobile data until
// told to.
//   [s] says the network's name and password, and who is there
//
// The console is USB and UART0 (GP0 TX, GP1 RX, 115200 8N1), both at once. The password is a new one at every start. It
// comes from the ring oscillator, whose randomness has not been measured: good enough to keep the neighbours out.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include "../common/TwoConsoles.hpp"
#include "../wifi_station/LedPage.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "cyw43/Cyw43.hpp"
#include "net/DhcpServer.hpp"
#include "net/Net.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/System.hpp"
#include "rp2040/hal/Timer.hpp"

struct consulate::io::DefaultSink {
  using type = demo::TwoConsoles;
};

namespace io = consulate::io;

namespace {

using cyw43::Cyw43;
using demo::TwoConsoles;

constexpr auto kSsid = std::string_view{"consulate"};
constexpr auto kSettleUs = std::uint64_t{500'000u};  // what arrives as a USB terminal opens is not typed

// Without those that look alike.
constexpr auto kLetters = std::string_view{"abcdefghijkmnpqrstuvwxyz23456789"};
static_assert(kLetters.size() == 32u);

std::array<char, 12> new_password() noexcept {
  const auto system = rp2040::hal::System{};
  auto password = std::array<char, 12>{};
  for (auto& letter : password) {
    letter = kLetters[system.random_u32() % kLetters.size()];
  }
  return password;
}

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"A Wi-Fi network of its own, with a page that switches the LED">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

using Radio = std::expected<void, wifi::Error>;

// The network, and what the board serves on it.
class AccessPoint {
 public:
  void start() {
    radio_ = Cyw43::start();
    if (radio_) {
      radio_ = Cyw43::start_access_point(kSsid, password());
    }
    if (radio_) {
      led_.init();
      network_ = serve();
    }
  }

  void print_status() const {
    if (!radio_) {
      io::println("The network did not start: {}", wifi::name(radio_.error()));
      return;
    }
    if (!network_) {
      io::println("The network has no server: {}", net::name(network_.error()));
      return;
    }
    const auto address = net::Net::config().value_or(net::Ipv4Config{}).address.octets;
    io::println("Join \"{}\" with the password {}", kSsid, password());
    io::println("and open http://{}.{}.{}.{}/", address[0], address[1], address[2], address[3]);
    if (const auto clients = Cyw43::access_point_clients()) {
      io::println("{} joined, {} with an address", *clients, dhcp_.active(rp2040::hal::Timer{}.now_us()));
    } else {
      io::println("The chip does not say who has joined: {}", wifi::name(clients.error()));
    }
  }

  void update(std::uint64_t now_us) {
    if (!radio_) {
      return;
    }
    net::Net::poll();
    dhcp_.update(now_us);
    page_.update(now_us, lit_);
    if (lit_ != shown_lit_) {
      shown_lit_ = lit_;
      lit_ ? led_.on() : led_.off();
      io::println("The LED is {}", lit_ ? "on" : "off");
    }
    if (const auto active = dhcp_.active(now_us); active != known_) {
      io::println("Devices with an address: {}", active);
      known_ = active;
    }
  }

 private:
  [[nodiscard]] std::string_view password() const { return {password_.data(), password_.size()}; }

  [[nodiscard]] std::expected<void, net::NetError> serve() {
    const auto network = net::Net::serve(cyw43::kAccessPointLink, "consulate");
    net::Net::poll();  // sees that the link is up
    if (!network) {
      return network;
    }
    const auto addresses = dhcp_.start();
    return addresses ? page_.start() : addresses;
  }

  std::array<char, 12> password_{new_password()};
  Radio radio_{};
  std::expected<void, net::NetError> network_{};
  rp2040::board::pico_w::OnboardLed led_{};
  net::DhcpServer dhcp_{};
  demo::LedPage page_{};
  bool lit_{false};
  bool shown_lit_{false};
  std::size_t known_{0u};  // devices with an address
};

// Commands from USB. What arrives as a terminal opens is not typed, and is dropped.
class UsbTerminal {
 public:
  // Calls `greet` once a new terminal has settled.
  void update(rp2040::usb::UsbSerial& usb, std::uint64_t now_us, auto& commands, const auto& greet) {
    const auto connected = usb.connected();
    if (link_.update(connected) == io::Edge::Rising) {
      greet_at_ = now_us + kSettleUs;
    }
    if (!connected || greet_at_ != 0u) {
      while (usb.read_byte()) {
      }
    } else if (const auto byte = usb.read_byte()) {
      static_cast<void>(commands.dispatch(static_cast<char>(*byte)));
    }
    if (connected && greet_at_ != 0u && now_us >= greet_at_) {
      greet_at_ = 0u;
      greet();
    }
  }

 private:
  io::EdgeDetector link_{};
  std::uint64_t greet_at_{0u};  // 0 = nothing pending
};

}  // namespace

int main() {
  // Before USB: starting the chip blocks for longer than a host waits for a new device to answer.
  auto access_point = AccessPoint{};
  access_point.start();

  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto& uart = TwoConsoles::uart();

  auto commands = io::CommandTable{
      io::Command{"s", "status",
                  [&] {
                    access_point.print_status();
                  }},
      io::HelpCommand{"h"},
  };
  const auto greet = [&] {
    io::println();
    io::println("=== Consulate Wi-Fi access point ===");
    commands.print_help();
    access_point.print_status();
  };
  greet();

  auto terminal = UsbTerminal{};
  while (true) {
    usb.poll();
    const auto now = timer.now_us();
    access_point.update(now);
    terminal.update(usb, now, commands, greet);
    if (uart.is_readable()) {
      static_cast<void>(commands.dispatch(static_cast<char>(uart.read_frame_blocking().data)));
    }
  }
}
