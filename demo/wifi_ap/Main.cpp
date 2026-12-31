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

}  // namespace

int main() {
  // Before USB: starting the chip blocks for longer than a host waits for a new device to answer.
  const auto password = new_password();
  const auto password_text = std::string_view{password.data(), password.size()};
  auto radio = Cyw43::start();
  if (radio) {
    radio = Cyw43::start_access_point(kSsid, password_text);
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  if (radio) {
    led.init();
  }

  auto dhcp = net::DhcpServer{};
  auto page = demo::LedPage{};
  auto network = std::expected<void, net::NetError>{};
  if (radio) {
    network = net::Net::serve(cyw43::kAccessPointLink, "consulate");
    net::Net::poll();  // sees that the link is up
    if (network) {
      network = dhcp.start();
    }
    if (network) {
      network = page.start();
    }
  }

  const auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};
  auto& uart = TwoConsoles::uart();
  auto lit = false;
  auto shown_lit = false;

  const auto print_status = [&] {
    if (!radio) {
      io::println("The network did not start: {}", wifi::name(radio.error()));
      return;
    }
    if (!network) {
      io::println("The network has no server: {}", net::name(network.error()));
      return;
    }
    const auto address = net::Net::config().value_or(net::Ipv4Config{}).address.octets;
    io::println("Join \"{}\" with the password {}", kSsid, password_text);
    io::println("and open http://{}.{}.{}.{}/", address[0], address[1], address[2], address[3]);
    if (const auto clients = Cyw43::access_point_clients()) {
      io::println("{} joined, {} with an address", *clients, dhcp.active(timer.now_us()));
    } else {
      io::println("The chip does not say who has joined: {}", wifi::name(clients.error()));
    }
  };
  auto commands = io::CommandTable{
      io::Command{"s", "status", print_status},
      io::HelpCommand{"h"},
  };
  const auto greet = [&] {
    io::println();
    io::println("=== Consulate Wi-Fi access point ===");
    commands.print_help();
    print_status();
  };
  greet();

  auto link = io::EdgeDetector{};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending
  auto known = std::size_t{0u};

  while (true) {
    usb.poll();
    const auto now = timer.now_us();
    if (radio) {
      net::Net::poll();
      dhcp.update(now);
      page.update(now, lit);
      if (lit != shown_lit) {
        shown_lit = lit;
        lit ? led.on() : led.off();
        io::println("The LED is {}", lit ? "on" : "off");
      }
      if (const auto active = dhcp.active(now); active != known) {
        io::println("Devices with an address: {}", active);
        known = active;
      }
    }

    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      greet_at = now + kSettleUs;
    }
    if (!connected || greet_at != 0u) {
      while (usb.read_byte()) {
      }
    } else if (const auto byte = usb.read_byte()) {
      static_cast<void>(commands.dispatch(static_cast<char>(*byte)));
    }
    if (connected && greet_at != 0u && now >= greet_at) {
      greet_at = 0u;
      greet();
    }
    if (uart.is_readable()) {
      static_cast<void>(commands.dispatch(static_cast<char>(uart.read_frame_blocking().data)));
    }
  }
}
