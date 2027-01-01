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
#include <expected>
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
    const auto same = std::ranges::find_if(shown, [&](const auto* other) {
      return other->ssid() == network.ssid();
    });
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

using Radio = std::expected<void, wifi::Error>;
using Led = rp2040::board::pico_w::OnboardLed;
using Station = wifi::Station<cyw43::Cyw43>;

// Turns the radio on and the network with it.
[[nodiscard]] Radio start_radio(wifi::Country country = {}) {
  const auto started = cyw43::Cyw43::start();
  const auto radio = started ? cyw43::Cyw43::enable_station(country) : started;
  if (radio) {
    static_cast<void>(net::Net::start(cyw43::kLink, "consulate"));  // it fails only without a radio
  }
  return radio;
}

void discard_input(Serial& usb) {
  while (usb.read_byte()) {
  }
}

// The network this is on or tries to join.
class Connection {
 public:
  explicit Connection(const Radio& radio) : radio_{radio} {}

  [[nodiscard]] Station& station() { return station_; }
  [[nodiscard]] const Radio& radio() const { return radio_; }
  [[nodiscard]] wifi::Country country() const { return country_; }

  void print_status() {
    if (!radio_) {
      io::println("The wireless chip did not start: {}", wifi::name(radio_.error()));
      return;
    }
#if CONSULATE_DEMO_BLE
    if (bluetooth_problem_ != nullptr) {
      io::println("Bluetooth did not start: {}", bluetooth_problem_);
    }
#endif
    print_station();
    const auto counters = net::Net::counters();
    io::println("  Frames: {} received, {} sent, {} dropped", counters.received, counters.sent, counters.dropped);
    const auto now = rp2040::hal::Timer{}.now_us();
    io::println("  The processor slept {} % of the time since the last status",
                static_cast<unsigned>(slept_us_ * 100u / (now - counted_from_us_ + 1u)));
    slept_us_ = 0u;
    counted_from_us_ = now;
  }

  // Until the chip has something to report, or for a millisecond. It is counted for the status.
  void sleep() {
    const auto timer = rp2040::hal::Timer{};
    const auto before = timer.now_us();
    cyw43::Cyw43::wait(1000u);
    slept_us_ += timer.now_us() - before;
  }

  // Greeting somebody shows the state of the station too.
  void mark_state_shown() { shown_state_ = station_.state(); }

  void print_news(bool serves_page) {
    const auto config = net::Net::config();
    const auto news = station_.state() != shown_state_;
    if (news) {
      shown_state_ = station_.state();
      print_status();
    }
    if (config == shown_config_) {
      return;
    }
    shown_config_ = config;
    if (!config) {
      return;
    }
    if (!news) {
      print_config(*config);
    }
    const auto& o = config->address.octets;
    io::println("Try: ping {}.{}.{}.{}", o[0], o[1], o[2], o[3]);
    if (serves_page) {
      io::println("Switch the LED: open http://{}.{}.{}.{} in a browser on this network", o[0], o[1], o[2], o[3]);
    }
  }

  void toggle_power_save() {
    if (const auto set = cyw43::Cyw43::set_power_save(!power_save_); !set) {
      io::println("Cannot change power saving: {}", wifi::name(set.error()));
      return;
    }
    power_save_ = !power_save_;
    io::println("Power saving is {}", power_save_ ? "on" : "off: the radio always listens");
  }

  // The chip takes the country only when its radio is turned on, so it has to start anew.
  void restart_radio(wifi::Country country, Led& led) {
    country_ = country;
    io::println("Restarting the wireless chip for {}{}...", country.first, country.second);
    station_.disconnect();
    cyw43::Cyw43::stop();
    radio_ = start_radio(country);
    if (radio_) {
      power_save_ = true;  // as after every start
      led.init();
    }
    print_status();
    mark_state_shown();
  }

#if CONSULATE_DEMO_BLE
  void set_bluetooth_problem(const char* problem) { bluetooth_problem_ = problem; }
#endif

 private:
  void print_station() const {
    const auto network = wifi::printable_ssid(station_.ssid());
    switch (station_.state()) {
      case Station::State::Off:
        io::println("Not connected");
        break;
      case Station::State::Waiting:
        if (station_.failure() == wifi::JoinStatus::Idle) {
          io::println("Connecting to {}...", network.view());
        } else {
          io::println("Could not join {}: {}. Trying again in a few seconds", network.view(),
                      wifi::name(station_.failure()));
        }
        break;
      case Station::State::Joining:
        io::println("Joining {}...", network.view());
        break;
      case Station::State::Joined:
        io::println("Joined {}", network.view());
        if (const auto config = net::Net::config()) {
          print_config(*config);
        } else {
          io::println("  Waiting for an address...");
        }
        break;
    }
  }

  Radio radio_;
  Station station_{};
  Station::State shown_state_{Station::State::Off};
  std::optional<net::Ipv4Config> shown_config_{};
  wifi::Country country_{};
  bool power_save_{true};
  std::uint64_t slept_us_{0u};
  std::uint64_t counted_from_us_{rp2040::hal::Timer{}.now_us()};
#if CONSULATE_DEMO_BLE
  const char* bluetooth_problem_{nullptr};
#endif
};

[[nodiscard]] constexpr char to_upper(char ch) noexcept {
  return ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 'a' + 'A') : ch;
}

[[nodiscard]] constexpr bool is_letter(char ch) noexcept { return to_upper(ch) >= 'A' && to_upper(ch) <= 'Z'; }

// What is asked on the console: which network to join, its password, and the country.
class Questions {
 public:
  Questions(Connection& connection, Led& led) : connection_{connection}, led_{led} {}

  [[nodiscard]] bool pending() const { return prompt_ != Prompt::None; }
  [[nodiscard]] bool scanning() const { return prompt_ == Prompt::Scanning; }
  void drop() { prompt_ = Prompt::None; }

  void ask_network() {
    if (!connection_.radio()) {
      connection_.print_status();
      return;
    }
    // A join under way would get in the way of the scan. A finished one does not.
    if (connection_.station().state() != Station::State::Joined) {
      connection_.station().disconnect();
    }
    if (const auto started = cyw43::Cyw43::start_scan(g_results); !started) {
      io::println("Cannot scan: {}", wifi::name(started.error()));
      return;
    }
    io::println("Looking for networks...");
    prompt_ = Prompt::Scanning;
  }

  void ask_country() {
    const auto country = connection_.country();
    prompt_ = Prompt::Country;
    editor_.reset();
    io::print("Country, two letters (now {}{}, Enter to go back): ", country.first, country.second);
  }

  // While scanning: goes on to the choice once the scan has ended.
  void update_scan() {
    const auto finished = cyw43::Cyw43::scan_finished();
    if (!finished) {
      io::println("The scan failed: {}", wifi::name(finished.error()));
      prompt_ = Prompt::None;
    } else if (*finished) {
      choices_ = list_networks();
      ask_choice();
    }
  }

  void feed(std::uint8_t byte) {
    // The password is not echoed: its editor gets an output that goes nowhere.
    const auto echo = prompt_ == Prompt::Password ? io::OutputStream{}
                                                  : io::OutputStream{[](void*, std::string_view text) noexcept {
                                                                       Serial::write_all(text);
                                                                     },
                                                                     nullptr};
    const auto event = editor_.feed(byte, echo);
    if (event == shell::LineEvent::Cancel) {
      prompt_ = Prompt::None;
      io::println();
    } else if (event == shell::LineEvent::Line) {
      accept(editor_.line());
    }
  }

 private:
  void accept(std::string_view line) {
    if (prompt_ == Prompt::Password) {
      accept_password(line);
    } else if (line.empty()) {
      prompt_ = Prompt::None;
    } else if (prompt_ == Prompt::Choice) {
      choose(line);
    } else if (prompt_ == Prompt::Country) {
      set_country(line);
    } else {
      ask_password(line);
      needs_password_ = false;
      io::print("Password (not shown, empty for an open network): ");
    }
  }

  void accept_password(std::string_view line) {
    io::println();
    if (line.empty() && needs_password_) {
      prompt_ = Prompt::None;
    } else {
      connect(line);
    }
  }

  void ask_choice() {
    prompt_ = Prompt::Choice;
    editor_.reset();
    io::print("Number (Enter to go back): ");
  }

  void choose(std::string_view line) {
    const auto choice = parse_choice(line);
    if (!choice || *choice > choices_.count) {
      io::println("Pick 0 to {}", choices_.count);
      ask_choice();
      return;
    }
    if (*choice == 0u) {
      prompt_ = Prompt::Ssid;
      io::print("Network name: ");
      return;
    }
    const auto& network = *choices_.networks[*choice - 1u];
    if (!wifi::can_join(network.security)) {
      io::println("Only WPA2, WPA3 and open networks can be joined");
      ask_choice();
      return;
    }
    ask_password(network.ssid());
    if (network.security == wifi::Security::Open) {
      connect({});
    } else {
      needs_password_ = true;
      io::print("Password (not shown, Enter to go back): ");
    }
  }

  void ask_password(std::string_view name) {
    protection_ = g_results.protection_for(name);
    std::ranges::copy(name, ssid_.begin());
    ssid_length_ = name.size();
    prompt_ = Prompt::Password;
  }

  void connect(std::string_view password) {
    prompt_ = Prompt::None;
    if (!connection_.station().connect({ssid_.data(), ssid_length_}, password, rp2040::hal::Timer{}.now_us(),
                                       protection_)) {
      io::println("A name has 1 to {} characters, a password {} to {}", wifi::kMaxSsidLength, wifi::kMinPasswordLength,
                  wifi::kMaxPasswordLength);
    }
  }

  void set_country(std::string_view line) {
    prompt_ = Prompt::None;
    if (line.size() != 2u || !is_letter(line[0]) || !is_letter(line[1])) {
      io::println("Two letters, such as BR or DE. XX is what is allowed everywhere");
      return;
    }
    connection_.restart_radio({.first = to_upper(line[0]), .second = to_upper(line[1])}, led_);
  }

  Connection& connection_;
  Led& led_;
  Prompt prompt_{Prompt::None};
  shell::LineEditor<wifi::kMaxPasswordLength> editor_{};
  std::array<char, wifi::kMaxPasswordLength> ssid_{};
  std::size_t ssid_length_{0u};
  wifi::Protection protection_{wifi::Protection::Wpa2};
  Choices choices_{};
  bool needs_password_{false};  // the list says so
};

// What is fetched from the internet. All of it looks a name up, and there is one lookup at a time.
class Fetchers {
 public:
  void fetch_page() { fetch(page_); }
  void fetch_time() { fetch(clock_); }
#if CONSULATE_DEMO_TLS
  void fetch_secure_page() { fetch(secure_page_); }
#endif

  void update() {
    const auto timer = rp2040::hal::Timer{};
    page_.update(timer.now_us());
#if CONSULATE_DEMO_TLS
    secure_page_.update(timer.now_us());
#endif
    clock_.update(timer.now_us());
  }

 private:
  [[nodiscard]] bool busy() const {
#if CONSULATE_DEMO_TLS
    if (secure_page_.busy()) {
      return true;
    }
#endif
    return page_.busy() || clock_.busy();
  }

  void fetch(auto& fetcher) {
    if (busy()) {
      io::println("Wait for the last one to finish");
      return;
    }
    fetcher.fetch(rp2040::hal::Timer{}.now_us());
  }

  demo::PageFetcher<demo::PlainPage> page_{};
#if CONSULATE_DEMO_TLS
  demo::PageFetcher<demo::SecurePage> secure_page_{};
#endif
  demo::TimeFetcher clock_{};
};

void switch_led(Led& led, bool lit) {
  if (lit != led.is_on()) {
    led.toggle();
  }
}

// Serves the page while there is an address. The LED goes on and off with the address.
void follow_address(demo::LedPage& page, bool& had_address, bool& lit) {
  const auto has_address = net::Net::config().has_value();
  if (has_address == had_address) {
    return;
  }
  had_address = has_address;
  lit = has_address;
  if (has_address && !page.started()) {
    if (const auto started = page.start(); !started) {
      io::println("Cannot serve the LED page: {}", net::name(started.error()));
    }
  }
}

#if CONSULATE_DEMO_BLE
// The BLE device that this is at the same time.
class BluetoothSide {
 public:
  explicit BluetoothSide(const Radio& radio)
      : radio_{radio ? cyw43::Bluetooth::start() : radio}, started_{radio_ && sensor_.start(cyw43::kController)} {}

  // nullptr if there is none.
  [[nodiscard]] const char* problem() const {
    if (started_) {
      return nullptr;
    }
    return radio_ ? "no room for the services" : wifi::name(radio_.error());
  }

  // `lit` changes when the other side switches the LED.
  void update(bool& lit) {
    if (!started_) {
      return;
    }
    const auto timer = rp2040::hal::Timer{};
    ble::Peripheral::poll(static_cast<std::uint32_t>(timer.now_us() / 1000u));
    // Shown even in the middle of a prompt, as the pairing does not wait.
    if (const auto passkey = ble::Peripheral::passkey(); passkey != shown_passkey_) {
      shown_passkey_ = passkey;
      if (passkey) {
        io::println("Bluetooth passkey: {:0>6}", *passkey);
      }
    }
    if (const auto kept = ble::Peripheral::bonds_kept(); kept != were_kept_) {
      were_kept_ = kept;
      if (!kept) {
        io::println("{}", demo::kNotKept);
      }
    }
    if (const auto written = sensor_.take_led_write()) {
      lit = *written;
    }
    if (reading_.due(timer.now_us())) {
      static_cast<void>(sensor_.update_temperature());
    }
  }

  void show_led(bool lit) {
    if (started_ && lit != shown_lit_) {
      shown_lit_ = lit;
      sensor_.show_led(lit);
    }
  }

  void print_news() {
    const auto state = ble::Peripheral::state();
    if (state == shown_state_) {
      return;
    }
    shown_state_ = state;
    if (state == State::Connected) {
      io::println("Bluetooth: connected");
    } else if (state == State::Advertising) {
      io::println("Bluetooth: advertising as \"{}\"", demo::SensorServices::kName);
    } else if (state == State::Failed) {
      io::println("Bluetooth failed: reset the board");
    }
  }

 private:
  using State = ble::Peripheral::State;

  demo::SensorServices sensor_{};
  Radio radio_;
  bool started_;
  State shown_state_{State::Starting};
  bool shown_lit_{false};
  bool were_kept_{true};
  std::optional<std::uint32_t> shown_passkey_{};
  consulate::time::Periodic reading_{std::chrono::seconds{2}, rp2040::hal::Timer{}.now_us()};
};
#else
struct BluetoothSide {
  explicit BluetoothSide(const Radio&) {}
  void update(bool&) {}
  void show_led(bool) {}
  void print_news() {}
};
#endif

// Input is a command, or the answer to what was asked. What arrives as a terminal opens is not typed, and is dropped.
class Terminal {
 public:
  explicit Terminal(Questions& questions) : questions_{questions} {}

  // News waits while something is being typed.
  [[nodiscard]] bool takes_news() const { return !questions_.pending() && greet_at_ == 0u; }

  // One character is read each time, and none while the list is awaited.
  [[nodiscard]] bool may_sleep(const Serial& usb) const { return questions_.scanning() || usb.available() == 0u; }

  // Calls `greet` once a new terminal has settled.
  void update(Serial& usb, auto& commands, const auto& greet) {
    const auto timer = rp2040::hal::Timer{};
    const auto connected = usb.connected();
    if (link_.update(connected) == io::Edge::Rising) {
      greet_at_ = timer.now_us() + kSettleUs;
      questions_.drop();
    }
    if (!connected || greet_at_ != 0u) {
      discard_input(usb);
    } else if (!questions_.scanning()) {  // what is typed during a scan waits for the list
      take_byte(usb, commands);
    }
    if (connected && greet_at_ != 0u && timer.now_us() >= greet_at_) {
      greet_at_ = 0u;
      greet();
    }
  }

 private:
  // One at a time: what follows a "j" belongs to its prompt.
  void take_byte(Serial& usb, auto& commands) {
    const auto byte = usb.read_byte();
    if (!byte) {
      return;
    }
    if (questions_.pending()) {
      questions_.feed(*byte);
    } else {
      static_cast<void>(commands.dispatch(static_cast<char>(*byte)));
    }
  }

  Questions& questions_;
  io::EdgeDetector link_{};
  std::uint64_t greet_at_{0u};  // 0 = nothing pending
};

}  // namespace

int main() {
  // Before the console: starting the chip blocks for longer than a host waits for a new device to answer.
  const auto radio = start_radio();
  auto led = Led{};
  if (radio) {
    led.init();
  }

  const auto timer = rp2040::hal::Timer{};
  auto usb = Serial{};
  auto connection = Connection{radio};
  auto questions = Questions{connection, led};
  auto fetchers = Fetchers{};
  auto terminal = Terminal{questions};
  auto led_page = demo::LedPage{};
  auto lit = false;
  auto had_address = false;
  auto bluetooth = BluetoothSide{radio};
#if CONSULATE_DEMO_BLE
  connection.set_bluetooth_problem(bluetooth.problem());
#endif

  auto commands = io::CommandTable{
      io::Command{"j", "join a network",
                  [&] {
                    questions.ask_network();
                  }},
      io::Command{"d", "disconnect",
                  [&] {
                    connection.station().disconnect();
                  }},
      io::Command{"s", "status",
                  [&] {
                    connection.print_status();
                  }},
      io::Command{"g", "get a web page",
                  [&] {
                    fetchers.fetch_page();
                  }},
#if CONSULATE_DEMO_TLS
      io::Command{"e", "get a web page over an encrypted connection",
                  [&] {
                    fetchers.fetch_secure_page();
                  }},
#endif
      io::Command{"t", "get the time",
                  [&] {
                    fetchers.fetch_time();
                  }},
#if !CONSULATE_DEMO_BLE
      io::Command{"c", "set the country",
                  [&] {
                    questions.ask_country();
                  }},
#else
      io::Command{"f", "forget the Bluetooth devices",
                  [&] {
                    io::println("{}", ble::Peripheral::forget_bonds() ? "Forgotten" : demo::kNotForgotten);
                  }},
#endif
      io::Command{"p", "power saving on or off",
                  [&] {
                    connection.toggle_power_save();
                  }},
      io::HelpCommand{"h"},
  };

  const auto greet = [&] {
    io::println();
    io::println("=== Consulate Wi-Fi station ===");
    commands.print_help();
    connection.print_status();
    connection.mark_state_shown();
  };

  while (true) {
    usb.poll();
    if (!questions.scanning()) {
      connection.station().update(timer.now_us());
    }
    net::Net::poll();
    bluetooth.update(lit);

    if (questions.scanning()) {
      questions.update_scan();
    }
    fetchers.update();

    follow_address(led_page, had_address, lit);
    led_page.update(timer.now_us(), lit);
    bluetooth.show_led(lit);

    if (terminal.takes_news()) {
      bluetooth.print_news();
    }
    if (terminal.takes_news() && usb.connected()) {
      connection.print_news(led_page.started());
    }
    if (connection.radio()) {
      switch_led(led, lit);
    }

    terminal.update(usb, commands, greet);

    if (terminal.may_sleep(usb)) {
      connection.sleep();
    }
  }
}
