// Over-the-air updates over Wi-Fi, on a Pico W: this application replaces itself with a signed .rpimg that arrives over
// TCP. It is demo/ota with a network in place of the USB cable, and takes the same frames.
//
//   ./scripts/flash --attach --wait output/WifiOtaApp.rpimg     # once, over the cable; then join a network with "j"
//   ./scripts/flash --host 192.168.0.57 output/WifiOtaApp.rpimg # from then on; the console says the address
//
// It can also fetch them by itself. Any web server will do, such as this one on a PC:
//
//   python3 -m http.server --directory output                   # then "u", and
//   http://192.168.0.10:8000/WifiOtaApp.rpimg
//
// It looks there when it starts and every hour, or with "c", and installs what the server has if that is another image
// than the one that runs. So take the server out ("u", then "-") before sending another image from the PC, or the board
// goes back to the server's.
//
// The console is USB and UART0 (GP0 TX, GP1 RX, 115200 8N1), both at once. A network that gave an address is kept in
// flash, unencrypted, so that the board is back on it after an update; "f" forgets it. The server is kept there too,
// until another is given.
//
// An update is a trial: the new image has three boots to confirm itself. This one does so when it is on the network and
// takes updates again. One that cannot get there is given up after three restarts, and the old one is back. Another
// application can be sent as well, but then the next update needs what that one offers.
//
// The LED flashes once every 2.4 s when running from slot A, twice from slot B, and is on while an update comes in.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

#include "../common/TwoConsoles.hpp"
#include "BootPublicKey.hpp"  // generated from CONSULATE_BOOT_PUBLIC_KEY by CMake
#include "OtaServer.hpp"
#include "SavedNetwork.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/shell/LineEditor.hpp"
#include "cyw43/Cyw43.hpp"
#include "net/HttpGet.hpp"
#include "net/Net.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/boot/AppSlot.hpp"
#include "rp2040/boot/OtaFetcher.hpp"
#include "rp2040/boot/OtaReceiver.hpp"
#include "rp2040/boot/OtaUpdate.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/usb/UsbSerial.hpp"
#include "wifi/Station.hpp"

namespace {

using Usb = rp2040::usb::UsbSerial;
using Console = demo::TwoConsoles;

}  // namespace

struct consulate::io::DefaultSink {
  using type = Console;
};

namespace io = consulate::io;
namespace shell = consulate::shell;
namespace boot = rp2040::boot;

namespace {

constexpr std::size_t kMaxRelocs = 4096u;         // offsets kept for the updater, as in demo/ota
constexpr std::uint64_t kSettleUs = 500'000u;     // what arrives as a USB terminal opens is not typed
constexpr std::uint64_t kPromptUs = 60'000'000u;  // then nobody is typing any more
// The host closes the connection once it has the last reply. One that got lost is sent again after a second or two.
constexpr std::uint64_t kLastReplyUs = 5'000'000u;
constexpr std::uint64_t kClosingUs = 100'000u;

using Flash = rp2040::hal::Flash;
using Updater = boot::OtaUpdater<Flash>;
using Receiver = boot::OtaReceiver<Updater, kMaxRelocs>;
using Http = net::HttpGet<net::LwipStack>;
using Fetcher = boot::OtaFetcher<Updater, Http, kMaxRelocs>;
using Saved = demo::SavedNetwork<Flash>;
using Station = wifi::Station<cyw43::Cyw43>;

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Replaces itself with an image received over Wi-Fi">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

struct RunningSlot {
  std::optional<std::uint8_t> number{};  // nothing if the bootloader did not start this
  bool trial{false};
};

RunningSlot running_slot() noexcept {
  const auto table = boot::read_table();
  if (!table) {
    return {};
  }
  const auto number = boot::slot_containing(*table, boot::running_image_address());
  return {.number = number, .trial = number && table->slots[*number].state == boot::SlotState::Trial};
}

enum class Prompt : std::uint8_t { None, Name, Password, Server };
enum class Source : std::uint8_t { Usb, Uart };

using Server = demo::OtaServer<Receiver>;
using Radio = std::expected<void, wifi::Error>;

// Turns the radio on and the network with it.
[[nodiscard]] Radio start_radio() noexcept {
  const auto started = cyw43::Cyw43::start();
  const auto radio = started ? cyw43::Cyw43::enable_station() : started;
  if (radio) {
    // It fails only without a radio.
    static_cast<void>(net::Net::start(cyw43::kLink, "consulate-ota"));
    // Every piece of an image waits for its reply, and a radio that sleeps in between makes each one take longer.
    static_cast<void>(cyw43::Cyw43::set_power_save(false));
  }
  return radio;
}

void discard_input(Usb& usb) noexcept {
  while (usb.read_byte()) {
  }
}

// Once: every call of reboot() starts the 50 ms anew.
[[noreturn]] void restart(Usb& usb) noexcept {
  rp2040::hal::Watchdog{}.reboot(50u);
  while (true) {
    usb.poll();
  }
}

struct News {
  boot::FetchEvent event;
  std::string_view text;
};

// What needs no more than a sentence. That an update is installed is for the main loop to say.
constexpr auto kPlainNews = std::array{
    News{boot::FetchEvent::UpToDate, "This is what the server has"},
    News{boot::FetchEvent::FailedBefore, "The server has an update that failed here: not taking it again"},
    News{boot::FetchEvent::Changed, "The file on the server has changed: starting over"},
    News{boot::FetchEvent::ChangedAgain, "The file on the server keeps changing. Looking again in an hour"},
    News{boot::FetchEvent::Overtaken, "Another update came first. Looking again in an hour"},
};

void show_plain_news(boot::FetchEvent event) noexcept {
  const auto news = std::ranges::find(kPlainNews, event, &News::event);
  if (news != kPlainNews.end()) {
    io::println("{}", news->text);
  }
}

// The updates that this fetches from a web server by itself.
class ServerUpdates {
 public:
  ServerUpdates(Fetcher& fetcher, Http& http, Saved& saved) noexcept : fetcher_{fetcher}, http_{http}, saved_{saved} {}
  ServerUpdates(const ServerUpdates&) = delete;  // the HTTP client reads the address here
  ServerUpdates& operator=(const ServerUpdates&) = delete;

  // Empty if there is no server.
  [[nodiscard]] std::string_view source() const noexcept { return {source_.data(), source_size_}; }
  // One has been installed.
  [[nodiscard]] bool fetched() const noexcept { return fetched_; }

  // An address that parse_http_url() takes, or an empty one for no server.
  void fetch_from(std::string_view url) noexcept {
    fetcher_.stop();
    news_ = boot::FetchEvent::None;
    std::ranges::copy(url, source_.begin());
    source_size_ = http_.set_url({source_.data(), url.size()}) ? url.size() : 0u;
    fetcher_.check(rp2040::hal::Timer{}.now_us());
  }

  // What was typed: an address, or "-" for no server.
  void set_server(std::string_view line) noexcept {
    const auto url = line == "-" ? std::string_view{} : line;
    if (!url.empty() && !net::parse_http_url(url)) {
      io::println("That is not an address such as http://192.168.0.10:8000/WifiOtaApp.rpimg");
      return;
    }
    fetch_from(url);
    if (!saved_.save_server(url)) {
      io::println("The flash did not take it: it is lost at a restart");
    } else if (url.empty()) {
      io::println("Updates are not fetched any more");
    }
  }

  void look_now(const RunningSlot& slot) noexcept {
    if (source_size_ == 0u) {
      io::println("There is no server to look at");
    } else if (!net::Net::config()) {
      io::println("There is no network yet");
    } else if (!slot.number) {
      io::println("Not started by the bootloader: this cannot be updated");
    } else if (slot.trial) {
      io::println("Not while this is on trial: the other slot is the way back");
    } else if (fetcher_.looking()) {
      io::println("{}", fetcher_.receiving() ? "An update is coming in" : "Looking already");
    } else {
      io::println("Looking at the server...");
      fetcher_.check(rp2040::hal::Timer{}.now_us());
    }
  }

  // `installed`: another update already is. News waits while something is being typed.
  void update(const RunningSlot& slot, bool installed, bool typing) noexcept {
    if (!installed && may_fetch(slot)) {
      const auto event = fetcher_.update(rp2040::hal::Timer{}.now_us());
      fetched_ = event == boot::FetchEvent::Installed;
      // The reason for a retry is gone with the next try, so it is shown now or never.
      if (event != boot::FetchEvent::None && (!typing || event != boot::FetchEvent::Retrying)) {
        news_ = event;
      }
    }
    if (!typing) {
      show(std::exchange(news_, boot::FetchEvent::None));
    }
  }

 private:
  // Not on trial: the other slot is the way back then.
  [[nodiscard]] bool may_fetch(const RunningSlot& slot) const noexcept {
    return source_size_ != 0u && net::Net::config() && slot.number && !slot.trial && !fetched_;
  }

  // What went wrong with the server, in words.
  void print_reason() const noexcept {
    if (const auto error = http_.network_error()) {
      io::print("No answer from the server: {}", net::name(*error));
    } else if (const auto reason = http_.error(); reason == net::HttpError::Refused) {
      io::print("The server answered {}", http_.status());
    } else if (reason) {
      io::print("No luck with the server: {}", net::name(*reason));
    }
  }

  void show(boot::FetchEvent event) const noexcept {
    switch (event) {
      case boot::FetchEvent::Retrying:
        print_reason();
        io::println(". Trying again in {} s", static_cast<std::uint32_t>(fetcher_.retry_us() / 1'000'000u));
        break;
      case boot::FetchEvent::GaveUp:
        print_reason();
        io::println(". Looking again in an hour");
        break;
      case boot::FetchEvent::Refused:
        io::println("Did not take the server's update: {}. Looking again in an hour", boot::name(fetcher_.status()));
        break;
      default:
        show_plain_news(event);
        break;
    }
  }

  Fetcher& fetcher_;
  Http& http_;
  Saved& saved_;
  std::array<char, Saved::kMaxServer> source_{};  // where updates are fetched from
  std::size_t source_size_{0u};                   // 0 = from nowhere
  bool fetched_{false};
  boot::FetchEvent news_{boot::FetchEvent::None};  // from the fetcher, not shown yet
};

// The network this is on or tries to join, and what follows from being on it.
class Connection {
 public:
  Connection(const Radio& radio, Saved& saved, Server& server, const ServerUpdates& updates) noexcept
      : radio_{radio}, server_{server}, saved_{saved}, updates_{updates} {}

  [[nodiscard]] const RunningSlot& slot() const noexcept { return slot_; }

  // Joins the network from the flash, if there is one.
  void join_saved(std::uint64_t now) noexcept {
    if (radio_ && credentials_) {
      static_cast<void>(
          station_.connect(credentials_->name(), credentials_->password(), now, credentials_->protection()));
    }
  }

  // Joins a network that was typed in, which is kept once it has given an address.
  void join(std::string_view name, std::string_view password, wifi::Protection protection, std::uint64_t now) noexcept {
    if (password.empty() && protection == wifi::Protection::Wpa3) {
      io::println("An open network is not WPA3");
      return;
    }
    const auto typed = demo::NetworkCredentials::from(name, password, protection);
    if (!typed || !station_.connect(typed->name(), typed->password(), now, typed->protection())) {
      io::println("A name has 1 to {} characters, a password {} to {}", wifi::kMaxSsidLength, wifi::kMinPasswordLength,
                  wifi::kMaxPasswordLength);
      return;
    }
    credentials_ = typed;
    must_save_ = true;
  }

  void forget() noexcept {
    station_.disconnect();
    credentials_.reset();
    must_save_ = false;
    io::println("{}", saved_.forget() ? "Forgotten" : "The flash could not be erased");
  }

  void update() noexcept {
    const auto timer = rp2040::hal::Timer{};
    if (radio_) {
      station_.update(timer.now_us());
      net::Net::poll();
    }
    if (net::Net::config()) {
      start_server();
      save_network();
      confirm_update();
    }
    server_.update(timer.now_us());
  }

  void print_status() const noexcept {
    if (slot_.number) {
      io::println("Running from slot {}{}", static_cast<char>('A' + *slot_.number), slot_.trial ? ", on trial" : "");
    } else {
      io::println("Not started by the bootloader: this cannot be updated. Install WifiOtaApp.rpimg instead");
    }
    if (!radio_) {
      io::println("The wireless chip did not start: {}", wifi::name(radio_.error()));
      return;
    }
    print_station();
  }

  // Greeting somebody shows the state of the station too.
  void mark_state_shown() noexcept { shown_state_ = station_.state(); }

  void print_news() noexcept {
    const auto config = net::Net::config();
    const auto address = config ? std::optional{config->address} : std::nullopt;
    if (station_.state() != shown_state_ || address != shown_address_) {
      shown_state_ = station_.state();
      shown_address_ = address;
      print_status();
    }
  }

 private:
  void start_server() noexcept {
    if (server_.started()) {
      return;
    }
    if (const auto started = server_.start(); !started && !told_no_server_) {
      told_no_server_ = true;
      io::println("Cannot take updates: {}", net::name(started.error()));
    }
  }

  void save_network() noexcept {
    if (must_save_) {
      must_save_ = false;
      io::println("{}", saved_.save(*credentials_) ? "Kept this network for the next start"
                                                   : "The flash did not take the network: it is lost at a restart");
    }
  }

  void confirm_update() noexcept {
    if (slot_.trial && server_.started()) {
      const auto confirmed = boot::confirm();
      slot_.trial = false;
      io::println("{}", confirmed ? "Confirmed this update" : "Could not confirm this update");
    }
  }

  void print_station() const noexcept {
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
        if (const auto config = net::Net::config()) {
          const auto& o = config->address.octets;
          io::println("Ready: ./scripts/flash --host {}.{}.{}.{} output/WifiOtaApp.rpimg", o[0], o[1], o[2], o[3]);
          if (!updates_.source().empty()) {
            io::println("Fetches updates from {}", updates_.source());
          }
        } else {
          io::println("Joined {}, waiting for an address...", network.view());
        }
        break;
    }
  }

  Radio radio_;
  Server& server_;
  Saved& saved_;
  const ServerUpdates& updates_;
  Station station_{};
  RunningSlot slot_{running_slot()};
  std::optional<demo::NetworkCredentials> credentials_{saved_.load()};
  bool must_save_{false};  // the credentials were typed, and have not been seen to work
  bool told_no_server_{false};
  Station::State shown_state_{Station::State::Off};
  std::optional<net::Ipv4Address> shown_address_{};
};

// Says how the update goes, and when to restart into it.
class Progress {
 public:
  Progress(const Updater& updater, const Receiver& receiver, const Server& server,
           const ServerUpdates& updates) noexcept
      : updater_{updater}, receiver_{receiver}, server_{server}, updates_{updates} {}

  void report() noexcept {
    const auto receiving = receiver_.receiving();
    if (receiving == was_receiving_) {
      return;
    }
    was_receiving_ = receiving;
    if (receiving) {
      io::println("Receiving an update of {} bytes...", updater_.total());
    } else if (!installed()) {
      io::println("The update ended early or was refused: nothing changed");
    }
  }

  [[nodiscard]] bool must_restart(std::uint64_t now) noexcept {
    if (installed() && !installed_us_) {
      io::println("Installed: restarting into it");
      installed_us_ = now;
    }
    if (installed_us_ && !closed_us_ && (!server_.serving() || now - *installed_us_ > kLastReplyUs)) {
      closed_us_ = now;
    }
    return closed_us_ && now - *closed_us_ > kClosingUs;
  }

 private:
  [[nodiscard]] bool installed() const noexcept { return receiver_.installed() || updates_.fetched(); }

  const Updater& updater_;
  const Receiver& receiver_;
  const Server& server_;
  const ServerUpdates& updates_;
  bool was_receiving_{false};
  std::optional<std::uint64_t> installed_us_{};
  std::optional<std::uint64_t> closed_us_{};
};

// The questions for a network, its password, and the server for updates. They belong to the console they were asked on;
// the other one waits.
class Questions {
 public:
  Questions(Connection& connection, ServerUpdates& updates) noexcept : connection_{connection}, updates_{updates} {}

  [[nodiscard]] bool pending() const noexcept { return prompt_ != Prompt::None; }

  void ask_name(wifi::Protection protection) noexcept {
    protection_ = protection;
    prompt_ = Prompt::Name;
    editor_.reset();
    io::print("Network name (Enter to go back): ");
  }

  void ask_server() noexcept {
    prompt_ = Prompt::Server;
    editor_.reset();
    io::print("Address of the .rpimg, http://... (Enter to go back, - for none): ");
  }

  // False if nothing is being asked, so that `byte` is a command.
  [[nodiscard]] bool take(Source source, std::uint8_t byte) noexcept {
    if (pending() && source != typing_) {
      return true;
    }
    typing_ = source;
    typed_us_ = rp2040::hal::Timer{}.now_us();
    if (!pending()) {
      return false;
    }
    feed(byte);
    return true;
  }

  // The terminal on USB came or went: what was asked there is gone.
  void drop_usb() noexcept {
    if (typing_ == Source::Usb) {
      prompt_ = Prompt::None;
    }
  }

  void drop_if_abandoned(std::uint64_t now) noexcept {
    if (pending() && now - typed_us_ > kPromptUs) {
      prompt_ = Prompt::None;
      io::println();
    }
  }

 private:
  void feed(std::uint8_t byte) noexcept {
    // The password is not echoed: its editor gets an output that goes nowhere.
    const auto echo = prompt_ == Prompt::Password ? io::OutputStream{}
                                                  : io::OutputStream{[](void*, std::string_view text) noexcept {
                                                                       Console::write(text);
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

  void accept(std::string_view line) noexcept {
    if (prompt_ == Prompt::Name) {
      accept_name(line);
      return;
    }
    if (std::exchange(prompt_, Prompt::None) == Prompt::Password) {
      io::println();
      connection_.join({name_.data(), name_size_}, line, protection_, rp2040::hal::Timer{}.now_us());
    } else if (!line.empty()) {
      updates_.set_server(line);
    }
  }

  void accept_name(std::string_view line) noexcept {
    if (line.empty()) {
      prompt_ = Prompt::None;
      return;
    }
    std::ranges::copy(line, name_.begin());
    name_size_ = line.size();
    prompt_ = Prompt::Password;
    io::print("Password (not shown{}): ", protection_ == wifi::Protection::Wpa3 ? "" : ", empty for an open network");
  }

  Connection& connection_;
  ServerUpdates& updates_;
  Prompt prompt_{Prompt::None};
  Source typing_{Source::Usb};
  std::uint64_t typed_us_{0u};
  shell::LineEditor<Saved::kMaxServer> editor_{};
  std::array<char, Saved::kMaxServer> name_{};  // whatever is typed
  std::size_t name_size_{0u};
  wifi::Protection protection_{wifi::Protection::Wpa2};
};

// 200 ms steps in a 2.4 s cycle: a flash at step 0, and at step 2 for slot B.
[[nodiscard]] constexpr bool is_flashing(std::uint64_t now, bool in_slot_b) noexcept {
  const auto step = (now / 200'000u) % 12u;
  return step == 0u || (in_slot_b && step == 2u);
}

void switch_led(rp2040::board::pico_w::OnboardLed& led, bool lit) noexcept {
  if (lit != led.is_on()) {
    led.toggle();
  }
}

// Commands come from USB and the UART. What arrives as a terminal opens on USB is not typed, and is dropped.
class Consoles {
 public:
  explicit Consoles(Questions& questions) noexcept : questions_{questions} {}

  // Calls `greet` once a new terminal has settled.
  void update(Usb& usb, std::uint64_t now, auto& commands, const auto& greet) noexcept {
    const auto connected = usb.connected();
    if (const auto edge = terminal_.update(connected); edge != io::Edge::None) {
      questions_.drop_usb();
      if (edge == io::Edge::Rising) {
        greet_at_ = now + kSettleUs;
      }
    }
    questions_.drop_if_abandoned(now);

    if (!connected || greet_at_ != 0u) {
      discard_input(usb);
    } else {
      take_usb(usb, commands);
    }
    if (connected && greet_at_ != 0u && now >= greet_at_ && !questions_.pending()) {
      greet_at_ = 0u;
      greet();
    }
    if (auto& uart = Console::uart(); uart.is_readable()) {
      take(Source::Uart, uart.read_frame_blocking().data, commands);
    }
  }

 private:
  void take_usb(Usb& usb, auto& commands) noexcept {
    if (const auto byte = usb.read_byte()) {
      take(Source::Usb, *byte, commands);
    }
  }

  void take(Source source, std::uint8_t byte, auto& commands) noexcept {
    if (!questions_.take(source, byte)) {
      static_cast<void>(commands.dispatch(static_cast<char>(byte)));
    }
  }

  Questions& questions_;
  io::EdgeDetector terminal_{};
  std::uint64_t greet_at_{0u};  // 0 = nothing pending
};

}  // namespace

int main() {
  // Before USB: starting the chip blocks for longer than a host waits for a new device to answer.
  const auto radio = start_radio();
  auto led = rp2040::board::pico_w::OnboardLed{};
  if (radio) {
    led.init();
  }

  const auto timer = rp2040::hal::Timer{};
  auto usb = Usb{};

  // Static: the receiver holds the relocation offsets (16 KB) and a frame buffer.
  static auto flash = Flash{};
  static auto updater = Updater{flash, kBootPublicKey, boot::running_image_address()};
  static auto receiver = Receiver{updater};
  static auto server = Server{receiver};
  static auto http = Http{};
  static auto fetcher = Fetcher{updater, http};

  auto saved = Saved{flash};
  auto updates = ServerUpdates{fetcher, http, saved};
  auto connection = Connection{radio, saved, server, updates};
  auto progress = Progress{updater, receiver, server, updates};
  auto questions = Questions{connection, updates};
  auto consoles = Consoles{questions};

  auto commands = io::CommandTable{
      io::Command{"j", "join a network",
                  [&] {
                    questions.ask_name(wifi::Protection::Wpa2);
                  }},
      io::Command{"3", "join one that takes WPA3 only",
                  [&] {
                    questions.ask_name(wifi::Protection::Wpa3);
                  }},
      io::Command{"f", "leave the network and forget it",
                  [&] {
                    connection.forget();
                  }},
      io::Command{"u", "fetch updates from a server",
                  [&] {
                    questions.ask_server();
                  }},
      io::Command{"c", "look for an update now",
                  [&] {
                    updates.look_now(connection.slot());
                  }},
      io::Command{"s", "status",
                  [&] {
                    connection.print_status();
                  }},
      io::HelpCommand{"h"},
  };

  const auto greet = [&] {
    io::println();
    io::println("=== Consulate OTA over Wi-Fi ===");
    commands.print_help();
    connection.print_status();
    connection.mark_state_shown();
  };

  greet();
  connection.join_saved(timer.now_us());
  updates.fetch_from(saved.server());

  while (true) {
    usb.poll();
    connection.update();
    updates.update(connection.slot(), receiver.installed(), questions.pending());

    if (!questions.pending()) {
      progress.report();
    }
    const auto now = timer.now_us();
    if (progress.must_restart(now)) {
      restart(usb);
    }

    // News waits while something is being typed.
    if (!questions.pending()) {
      connection.print_news();
    }

    const auto lit = receiver.receiving() || is_flashing(now, connection.slot().number == 1u);
    if (radio) {
      switch_led(led, lit);
    }

    consoles.update(usb, now, commands, greet);
    if (!Console::uart().is_readable() && usb.available() == 0u) {  // one character is read each time
      cyw43::Cyw43::wait(1000u);
    }
  }
}
