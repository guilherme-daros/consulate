// Joins a Wi-Fi network, gets an address, answers pings, fetches a web page and the time, and serves a page that
// switches the LED, on a Pico W (scripts/build --baremetal --board pico_w). The network is picked from a list on the
// USB console, and its password is kept in RAM only. The LED goes on with an address and off without one.
//
// Built with CONSULATE_DEMO_BLE (WifiBleStation), it is a BLE device at the same time, with the services of
// ble_temp_sensor, and the console is UART0, GP0 (TX) / GP1 (RX), 115200 8N1. The country cannot be changed then, as
// that takes restarting the chip, which Bluetooth is running on. The devices that have paired are remembered in flash,
// and f forgets them.
//
// Built with CONSULATE_DEMO_TLS (WifiTlsStation), it also fetches a page over an encrypted connection.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "Internet.hpp"
#include "LedPage.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/shell/LineEditor.hpp"
#include "cyw43/Cyw43.hpp"
#include "net/Net.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Timer.hpp"
#include "wifi/Station.hpp"
#if CONSULATE_DEMO_TLS
#include "SecurePage.hpp"
#endif
#if CONSULATE_DEMO_BLE
#include "../ble_temp_sensor/SensorServices.hpp"
#include "consulate/time/Periodic.hpp"
#include "cyw43/Bluetooth.hpp"
#include "rp2040/hal/Uart.hpp"
#else
#include "rp2040/usb/UsbSerial.hpp"
#endif

namespace {

#if CONSULATE_DEMO_BLE
// UART0, with the calls of UsbSerial that this program makes. Nobody can tell whether a terminal is there.
struct Serial {
  static constexpr std::string_view kLineEnding = "\r\n";

  static auto& uart() noexcept {
    static auto instance = rp2040::board::pico_w::Uart0{};
    [[maybe_unused]] static const auto baud = instance.init({.baudrate = 115200u, .rx_pull_up = true});  // once
    return instance;
  }
  static void write(std::string_view text) noexcept { uart().puts(text); }
  static void write_all(std::string_view text) noexcept { uart().puts(text); }
  static void poll() noexcept {}
  [[nodiscard]] static bool connected() noexcept { return true; }
  // At least so many.
  [[nodiscard]] static std::uint32_t available() noexcept { return uart().is_readable() ? 1u : 0u; }
  [[nodiscard]] static std::optional<std::uint8_t> read_byte() noexcept {
    if (!uart().is_readable()) {
      return std::nullopt;
    }
    return uart().read_frame_blocking().data;
  }
};
#else
using Serial = rp2040::usb::UsbSerial;
#endif

}  // namespace

struct consulate::io::DefaultSink {
  using type = Serial;
};

namespace io = consulate::io;
namespace shell = consulate::shell;

namespace {

constexpr auto kSettleUs = std::uint64_t{500'000u};

void print_address(std::string_view label, const net::Ipv4Address& address) {
  const auto& o = address.octets;
  io::println("  {:<8} {}.{}.{}.{}", label, o[0], o[1], o[2], o[3]);
}

void print_config(const net::Ipv4Config& config) {
  print_address("Address", config.address);
  print_address("Netmask", config.netmask);
  print_address("Gateway", config.gateway);
  print_address("DNS", config.dns);
}

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Joins a Wi-Fi network, serves a page for the LED">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

enum class Prompt : std::uint8_t {
  None,
  Scanning,  // no input yet: the list comes first
  Choice,
  Ssid,
  Password,
  Country,
};

// What can be picked: one line for each name, as the chip is asked for a name and not for an access point.
struct Choices {
  std::array<const wifi::Network*, wifi::ScanResults::kCapacity> networks{};
  std::size_t count{0u};
};

wifi::ScanResults g_results;

[[nodiscard]] Choices list_networks() {
  auto choices = Choices{};
  for (const auto& network : g_results.networks()) {  // strongest first
    if (network.ssid_length == 0u) {
      continue;
    }
    const auto shown = std::span{choices.networks}.first(choices.count);
    const auto same = std::ranges::find_if(shown, [&](const auto* other) { return other->ssid() == network.ssid(); });
    if (same == shown.end()) {
      choices.networks[choices.count++] = &network;
    } else if (network.security == wifi::Security::Wpa3 && (*same)->security != wifi::Security::Wpa3) {
      *same = &network;  // what it will be joined with, whatever a stronger one with its name says
    }
  }
  io::println(" {:>2}  {:<32}  {:>4}  {}", "#", "Name", "dBm", "Security");
  for (auto i = std::size_t{0u}; i < choices.count; ++i) {
    const auto& network = *choices.networks[i];
    io::println(" {:>2}  {:<32}  {:>4}  {}{}", i + 1u, wifi::printable_ssid(network.ssid()).view(), network.rssi,
                wifi::name(network.security), wifi::can_join(network.security) ? "" : " (not supported)");
  }
  io::println(" {:>2}  another one, by its name", 0);
  return choices;
}

// Nothing if it is not a number of at most two digits.
[[nodiscard]] constexpr std::optional<std::size_t> parse_choice(std::string_view text) noexcept {
  if (text.empty() || text.size() > 2u) {
    return std::nullopt;
  }
  auto value = std::size_t{0u};
  for (const auto ch : text) {
    if (ch < '0' || ch > '9') {
      return std::nullopt;
    }
    value = value * 10u + static_cast<std::size_t>(ch - '0');
  }
  return value;
}

}  // namespace

int main() {
  // Before the console: starting the chip blocks for longer than a host waits for a new device to answer.
  auto radio = cyw43::Cyw43::start();
  if (radio) {
    radio = cyw43::Cyw43::enable_station();
  }
  // It fails only without a radio.
  const auto start_network = [&] { static_cast<void>(net::Net::start(cyw43::kLink, "consulate")); };
  if (radio) {
    start_network();
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  if (radio) {
    led.init();
  }

  using Station = wifi::Station<cyw43::Cyw43>;
  const auto timer = rp2040::hal::Timer{};
  auto usb = Serial{};
  auto station = Station{};
  auto shown_state = Station::State::Off;
  auto shown_config = std::optional<net::Ipv4Config>{};

  auto prompt = Prompt::None;
  auto editor = shell::LineEditor<wifi::kMaxPasswordLength>{};
  auto ssid = std::array<char, wifi::kMaxPasswordLength>{};
  auto ssid_length = std::size_t{0u};
  auto protection = wifi::Protection::Wpa2;
  auto choices = Choices{};
  auto needs_password = false;  // the list says so
  auto country = wifi::Country{};
  auto page = demo::PageFetcher<demo::PlainPage>{};
#if CONSULATE_DEMO_TLS
  auto secure_page = demo::PageFetcher<demo::SecurePage>{};
  const auto secure_busy = [&] { return secure_page.busy(); };
#else
  constexpr auto secure_busy = [] { return false; };
#endif
  auto clock = demo::TimeFetcher{};
  auto led_page = demo::LedPage{};
  auto lit = false;
  auto had_address = false;
  auto power_save = true;
  auto slept_us = std::uint64_t{0u};
  auto counted_from_us = timer.now_us();

#if CONSULATE_DEMO_BLE
  using Peripheral = ble::Peripheral;
  auto sensor = demo::SensorServices{};
  const auto bluetooth_radio = radio ? cyw43::Bluetooth::start() : radio;
  const auto bluetooth = bluetooth_radio && sensor.start(cyw43::kController);
  auto shown_bluetooth = Peripheral::State::Starting;
  auto shown_lit = false;
  auto were_kept = true;
  auto shown_passkey = std::optional<std::uint32_t>{};
  auto reading = consulate::time::Periodic{std::chrono::seconds{2}, timer.now_us()};
#endif

  const auto print_status = [&] {
    if (!radio) {
      io::println("The wireless chip did not start: {}", wifi::name(radio.error()));
      return;
    }
#if CONSULATE_DEMO_BLE
    if (!bluetooth) {
      io::println("Bluetooth did not start: {}",
                  bluetooth_radio ? "no room for the services" : wifi::name(bluetooth_radio.error()));
    }
#endif
    switch (station.state()) {
      case Station::State::Off:
        io::println("Not connected");
        break;
      case Station::State::Waiting:
        if (station.failure() == wifi::JoinStatus::Idle) {
          io::println("Connecting to {}...", wifi::printable_ssid(station.ssid()).view());
        } else {
          io::println("Could not join {}: {}. Trying again in a few seconds",
                      wifi::printable_ssid(station.ssid()).view(), wifi::name(station.failure()));
        }
        break;
      case Station::State::Joining:
        io::println("Joining {}...", wifi::printable_ssid(station.ssid()).view());
        break;
      case Station::State::Joined:
        io::println("Joined {}", wifi::printable_ssid(station.ssid()).view());
        if (const auto config = net::Net::config()) {
          print_config(*config);
        } else {
          io::println("  Waiting for an address...");
        }
        break;
    }
    const auto counters = net::Net::counters();
    io::println("  Frames: {} received, {} sent, {} dropped", counters.received, counters.sent, counters.dropped);
    const auto now = timer.now_us();
    io::println("  The processor slept {} % of the time since the last status",
                static_cast<unsigned>(slept_us * 100u / (now - counted_from_us + 1u)));
    slept_us = 0u;
    counted_from_us = now;
  };

  // All of them look a name up, and there is one lookup at a time.
  const auto may_fetch = [&] {
    if (page.busy() || clock.busy() || secure_busy()) {
      io::println("Wait for the last one to finish");
      return false;
    }
    return true;
  };

  auto commands = io::CommandTable{
      io::Command{"j", "join a network",
                  [&] {
                    if (!radio) {
                      print_status();
                      return;
                    }
                    // A join under way would get in the way of the scan. A finished one does not.
                    if (station.state() != Station::State::Joined) {
                      station.disconnect();
                    }
                    if (const auto started = cyw43::Cyw43::start_scan(g_results); !started) {
                      io::println("Cannot scan: {}", wifi::name(started.error()));
                      return;
                    }
                    io::println("Looking for networks...");
                    prompt = Prompt::Scanning;
                  }},
      io::Command{"d", "disconnect", [&] { station.disconnect(); }},
      io::Command{"s", "status", print_status},
      io::Command{"g", "get a web page",
                  [&] {
                    if (may_fetch()) {
                      page.fetch(timer.now_us());
                    }
                  }},
#if CONSULATE_DEMO_TLS
      io::Command{"e", "get a web page over an encrypted connection",
                  [&] {
                    if (may_fetch()) {
                      secure_page.fetch(timer.now_us());
                    }
                  }},
#endif
      io::Command{"t", "get the time",
                  [&] {
                    if (may_fetch()) {
                      clock.fetch(timer.now_us());
                    }
                  }},
#if !CONSULATE_DEMO_BLE
      io::Command{"c", "set the country",
                  [&] {
                    prompt = Prompt::Country;
                    editor.reset();
                    io::print("Country, two letters (now {}{}, Enter to go back): ", country.first, country.second);
                  }},
#else
      io::Command{"f", "forget the Bluetooth devices",
                  [&] { io::println("{}", Peripheral::forget_bonds() ? "Forgotten" : demo::kNotForgotten); }},
#endif
      io::Command{"p", "power saving on or off",
                  [&] {
                    if (const auto set = cyw43::Cyw43::set_power_save(!power_save); !set) {
                      io::println("Cannot change power saving: {}", wifi::name(set.error()));
                      return;
                    }
                    power_save = !power_save;
                    io::println("Power saving is {}", power_save ? "on" : "off: the radio always listens");
                  }},
      io::HelpCommand{"h"},
  };

  const auto ask_choice = [&] {
    prompt = Prompt::Choice;
    editor.reset();
    io::print("Number (Enter to go back): ");
  };

  const auto connect = [&](std::string_view password) {
    prompt = Prompt::None;
    if (!station.connect({ssid.data(), ssid_length}, password, timer.now_us(), protection)) {
      io::println("A name has 1 to {} characters, a password {} to {}", wifi::kMaxSsidLength, wifi::kMinPasswordLength,
                  wifi::kMaxPasswordLength);
    }
  };

  const auto ask_password = [&](std::string_view name) {
    protection = g_results.protection_for(name);
    std::ranges::copy(name, ssid.begin());
    ssid_length = name.size();
    prompt = Prompt::Password;
  };

  const auto choose = [&](std::string_view line) {
    const auto choice = parse_choice(line);
    if (!choice || *choice > choices.count) {
      io::println("Pick 0 to {}", choices.count);
      ask_choice();
      return;
    }
    if (*choice == 0u) {
      prompt = Prompt::Ssid;
      io::print("Network name: ");
      return;
    }
    const auto& network = *choices.networks[*choice - 1u];
    if (!wifi::can_join(network.security)) {
      io::println("Only WPA2, WPA3 and open networks can be joined");
      ask_choice();
      return;
    }
    ask_password(network.ssid());
    if (network.security == wifi::Security::Open) {
      connect({});
    } else {
      needs_password = true;
      io::print("Password (not shown, Enter to go back): ");
    }
  };

  // The chip takes the country only when its radio is turned on, so it has to start anew.
  const auto set_country = [&](std::string_view line) {
    prompt = Prompt::None;
    const auto to_upper = [](char ch) { return ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 'a' + 'A') : ch; };
    const auto is_letter = [&](char ch) { return to_upper(ch) >= 'A' && to_upper(ch) <= 'Z'; };
    if (line.size() != 2u || !is_letter(line[0]) || !is_letter(line[1])) {
      io::println("Two letters, such as BR or DE. XX is what is allowed everywhere");
      return;
    }
    country = {.first = to_upper(line[0]), .second = to_upper(line[1])};
    io::println("Restarting the wireless chip for {}{}...", country.first, country.second);
    station.disconnect();
    cyw43::Cyw43::stop();
    radio = cyw43::Cyw43::start();
    if (radio) {
      radio = cyw43::Cyw43::enable_station(country);
      power_save = true;  // as after every start
    }
    if (radio) {
      start_network();  // if it could not at first
      led.init();
    }
    print_status();
    shown_state = station.state();
  };

  const auto feed_prompt = [&](std::uint8_t byte) {
    // The password is not echoed: its editor gets an output that goes nowhere.
    const auto echo =
        prompt == Prompt::Password
            ? io::OutputStream{}
            : io::OutputStream{[](void*, std::string_view text) noexcept { Serial::write_all(text); }, nullptr};
    const auto event = editor.feed(byte, echo);
    if (event == shell::LineEvent::Cancel) {
      prompt = Prompt::None;
      io::println();
      return;
    }
    if (event != shell::LineEvent::Line) {
      return;
    }
    const auto line = editor.line();
    if (prompt == Prompt::Password) {
      io::println();
      if (line.empty() && needs_password) {
        prompt = Prompt::None;
      } else {
        connect(line);
      }
    } else if (line.empty()) {
      prompt = Prompt::None;
    } else if (prompt == Prompt::Choice) {
      choose(line);
    } else if (prompt == Prompt::Country) {
      set_country(line);
    } else {
      ask_password(line);
      needs_password = false;
      io::print("Password (not shown, empty for an open network): ");
    }
  };

  auto link = io::EdgeDetector{};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    if (prompt != Prompt::Scanning) {
      station.update(timer.now_us());
    }
    net::Net::poll();
#if CONSULATE_DEMO_BLE
    if (bluetooth) {
      Peripheral::poll(static_cast<std::uint32_t>(timer.now_us() / 1000u));
      // Shown even in the middle of a prompt, as the pairing does not wait.
      if (const auto passkey = Peripheral::passkey(); passkey != shown_passkey) {
        shown_passkey = passkey;
        if (passkey) {
          io::println("Bluetooth passkey: {:0>6}", *passkey);
        }
      }
      if (const auto kept = Peripheral::bonds_kept(); kept != were_kept) {
        were_kept = kept;
        if (!kept) {
          io::println("{}", demo::kNotKept);
        }
      }
      if (const auto written = sensor.take_led_write()) {
        lit = *written;
      }
      if (reading.due(timer.now_us())) {
        static_cast<void>(sensor.update_temperature());
      }
    }
#endif

    if (prompt == Prompt::Scanning) {
      const auto finished = cyw43::Cyw43::scan_finished();
      if (!finished) {
        io::println("The scan failed: {}", wifi::name(finished.error()));
        prompt = Prompt::None;
      } else if (*finished) {
        choices = list_networks();
        ask_choice();
      }
    }

    page.update(timer.now_us());
#if CONSULATE_DEMO_TLS
    secure_page.update(timer.now_us());
#endif
    clock.update(timer.now_us());

    if (const auto has_address = net::Net::config().has_value(); has_address != had_address) {
      had_address = has_address;
      lit = has_address;
      if (has_address && !led_page.started()) {
        if (const auto started = led_page.start(); !started) {
          io::println("Cannot serve the LED page: {}", net::name(started.error()));
        }
      }
    }
    led_page.update(timer.now_us(), lit);
#if CONSULATE_DEMO_BLE
    if (bluetooth && lit != shown_lit) {
      shown_lit = lit;
      sensor.show_led(lit);
    }
#endif

#if CONSULATE_DEMO_BLE
    if (const auto state = Peripheral::state(); prompt == Prompt::None && greet_at == 0u && state != shown_bluetooth) {
      shown_bluetooth = state;
      if (state == Peripheral::State::Connected) {
        io::println("Bluetooth: connected");
      } else if (state == Peripheral::State::Advertising) {
        io::println("Bluetooth: advertising as \"{}\"", demo::SensorServices::kName);
      } else if (state == Peripheral::State::Failed) {
        io::println("Bluetooth failed: reset the board");
      }
    }
#endif
    // News waits while something is being typed.
    if (prompt == Prompt::None && greet_at == 0u && usb.connected()) {
      const auto config = net::Net::config();
      const auto news = station.state() != shown_state;
      if (news) {
        shown_state = station.state();
        print_status();
      }
      if (config != shown_config) {
        shown_config = config;
        if (config && !news) {
          print_config(*config);
        }
        if (config) {
          const auto& o = config->address.octets;
          io::println("Try: ping {}.{}.{}.{}", o[0], o[1], o[2], o[3]);
          if (led_page.started()) {
            io::println("Switch the LED: open http://{}.{}.{}.{} in a browser on this network", o[0], o[1], o[2], o[3]);
          }
        }
      }
    }
    if (radio && lit != led.is_on()) {
      led.toggle();
    }

    const auto connected = usb.connected();
    if (link.update(connected) == io::Edge::Rising) {
      greet_at = timer.now_us() + kSettleUs;
      prompt = Prompt::None;
    }
    if (!connected || greet_at != 0u) {
      while (usb.read_byte()) {
      }
    } else if (prompt == Prompt::Scanning) {
      // What is typed now waits for the list.
    } else if (prompt != Prompt::None) {
      if (const auto byte = usb.read_byte()) {
        feed_prompt(*byte);
      }
    } else if (const auto byte = usb.read_byte()) {
      // One at a time: what follows a "j" belongs to its prompt.
      static_cast<void>(commands.dispatch(static_cast<char>(*byte)));
    }
    if (connected && greet_at != 0u && timer.now_us() >= greet_at) {
      greet_at = 0u;
      io::println();
      io::println("=== Consulate Wi-Fi station ===");
      commands.print_help();
      print_status();
      shown_state = station.state();
    }
    const auto before = timer.now_us();
    // One character is read each time, and none while the list is awaited.
    if (prompt == Prompt::Scanning || usb.available() == 0u) {
      cyw43::Cyw43::wait(1000u);
    }
    slept_us += timer.now_us() - before;
  }
}
