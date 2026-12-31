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
using Fetcher = boot::OtaFetcher<Updater, net::HttpGet<net::LwipStack>, kMaxRelocs>;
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

}  // namespace

int main() {
  // Before USB: starting the chip blocks for longer than a host waits for a new device to answer.
  auto radio = cyw43::Cyw43::start();
  if (radio) {
    radio = cyw43::Cyw43::enable_station();
  }
  auto led = rp2040::board::pico_w::OnboardLed{};
  if (radio) {
    // It fails only without a radio.
    static_cast<void>(net::Net::start(cyw43::kLink, "consulate-ota"));
    // Every piece of an image waits for its reply, and a radio that sleeps in between makes each one take longer.
    static_cast<void>(cyw43::Cyw43::set_power_save(false));
    led.init();
  }

  const auto timer = rp2040::hal::Timer{};
  auto usb = Usb{};

  // Static: the receiver holds the relocation offsets (16 KB) and a frame buffer.
  static auto flash = Flash{};
  static auto updater = Updater{flash, kBootPublicKey, boot::running_image_address()};
  static auto receiver = Receiver{updater};
  static auto server = demo::OtaServer<Receiver>{receiver};
  static auto http = net::HttpGet<net::LwipStack>{};
  static auto fetcher = Fetcher{updater, http};

  auto saved = Saved{flash};
  auto station = Station{};
  auto slot = running_slot();
  auto credentials = saved.load();
  auto must_save = false;  // the credentials were typed, and have not been seen to work

  auto prompt = Prompt::None;
  auto typing = Source::Usb;  // the console that the prompt belongs to; the other one waits
  auto typed_us = std::uint64_t{0u};
  auto editor = shell::LineEditor<Saved::kMaxServer>{};
  auto name = std::array<char, Saved::kMaxServer>{};  // whatever is typed
  auto name_size = std::size_t{0u};
  auto protection = wifi::Protection::Wpa2;
  auto shown_state = Station::State::Off;
  auto shown_address = std::optional<net::Ipv4Address>{};
  auto was_receiving = false;
  auto told_no_server = false;
  auto source = std::array<char, Saved::kMaxServer>{};  // where updates are fetched from
  auto source_size = std::size_t{0u};                   // 0 = from nowhere
  auto fetched = false;
  auto news = boot::FetchEvent::None;  // from the fetcher, not shown yet
  auto installed_us = std::optional<std::uint64_t>{};
  auto closed_us = std::optional<std::uint64_t>{};

  // An address that parse_http_url() takes, or an empty one for no server.
  const auto fetch_from = [&](std::string_view url) {
    fetcher.stop();
    news = boot::FetchEvent::None;
    std::ranges::copy(url, source.begin());
    source_size = http.set_url({source.data(), url.size()}) ? url.size() : 0u;
    fetcher.check(timer.now_us());
  };

  const auto print_status = [&] {
    if (slot.number) {
      io::println("Running from slot {}{}", static_cast<char>('A' + *slot.number), slot.trial ? ", on trial" : "");
    } else {
      io::println("Not started by the bootloader: this cannot be updated. Install WifiOtaApp.rpimg instead");
    }
    if (!radio) {
      io::println("The wireless chip did not start: {}", wifi::name(radio.error()));
      return;
    }
    const auto network = wifi::printable_ssid(station.ssid());
    switch (station.state()) {
      case Station::State::Off:
        io::println("Not connected");
        break;
      case Station::State::Waiting:
        if (station.failure() == wifi::JoinStatus::Idle) {
          io::println("Connecting to {}...", network.view());
        } else {
          io::println("Could not join {}: {}. Trying again in a few seconds", network.view(),
                      wifi::name(station.failure()));
        }
        break;
      case Station::State::Joining:
        io::println("Joining {}...", network.view());
        break;
      case Station::State::Joined:
        if (const auto config = net::Net::config()) {
          const auto& o = config->address.octets;
          io::println("Ready: ./scripts/flash --host {}.{}.{}.{} output/WifiOtaApp.rpimg", o[0], o[1], o[2], o[3]);
          if (source_size != 0u) {
            io::println("Fetches updates from {}", std::string_view{source.data(), source_size});
          }
        } else {
          io::println("Joined {}, waiting for an address...", network.view());
        }
        break;
    }
  };

  const auto ask_name = [&](wifi::Protection needed) {
    protection = needed;
    prompt = Prompt::Name;
    editor.reset();
    io::print("Network name (Enter to go back): ");
  };
  auto commands = io::CommandTable{
      io::Command{"j", "join a network", [&] { ask_name(wifi::Protection::Wpa2); }},
      io::Command{"3", "join one that takes WPA3 only", [&] { ask_name(wifi::Protection::Wpa3); }},
      io::Command{"f", "leave the network and forget it",
                  [&] {
                    station.disconnect();
                    credentials.reset();
                    must_save = false;
                    io::println("{}", saved.forget() ? "Forgotten" : "The flash could not be erased");
                  }},
      io::Command{"u", "fetch updates from a server",
                  [&] {
                    prompt = Prompt::Server;
                    editor.reset();
                    io::print("Address of the .rpimg, http://... (Enter to go back, - for none): ");
                  }},
      io::Command{"c", "look for an update now",
                  [&] {
                    if (source_size == 0u) {
                      io::println("There is no server to look at");
                    } else if (!net::Net::config()) {
                      io::println("There is no network yet");
                    } else if (!slot.number) {
                      io::println("Not started by the bootloader: this cannot be updated");
                    } else if (slot.trial) {
                      io::println("Not while this is on trial: the other slot is the way back");
                    } else if (fetcher.looking()) {
                      io::println("{}", fetcher.receiving() ? "An update is coming in" : "Looking already");
                    } else {
                      io::println("Looking at the server...");
                      fetcher.check(timer.now_us());
                    }
                  }},
      io::Command{"s", "status", print_status},
      io::HelpCommand{"h"},
  };

  const auto greet = [&] {
    io::println();
    io::println("=== Consulate OTA over Wi-Fi ===");
    commands.print_help();
    print_status();
    shown_state = station.state();
  };

  const auto feed_prompt = [&](std::uint8_t byte) {
    // The password is not echoed: its editor gets an output that goes nowhere.
    const auto echo =
        prompt == Prompt::Password
            ? io::OutputStream{}
            : io::OutputStream{[](void*, std::string_view text) noexcept { Console::write(text); }, nullptr};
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
    if (prompt == Prompt::Name) {
      if (line.empty()) {
        prompt = Prompt::None;
        return;
      }
      std::ranges::copy(line, name.begin());
      name_size = line.size();
      prompt = Prompt::Password;
      io::print("Password (not shown{}): ", protection == wifi::Protection::Wpa3 ? "" : ", empty for an open network");
      return;
    }
    if (prompt == Prompt::Server) {
      prompt = Prompt::None;
      if (line.empty()) {
        return;
      }
      const auto url = line == "-" ? std::string_view{} : line;
      if (!url.empty() && !net::parse_http_url(url)) {
        io::println("That is not an address such as http://192.168.0.10:8000/WifiOtaApp.rpimg");
        return;
      }
      fetch_from(url);
      if (!saved.save_server(url)) {
        io::println("The flash did not take it: it is lost at a restart");
      } else if (url.empty()) {
        io::println("Updates are not fetched any more");
      }
      return;
    }
    prompt = Prompt::None;
    io::println();
    if (line.empty() && protection == wifi::Protection::Wpa3) {
      io::println("An open network is not WPA3");
      return;
    }
    const auto typed = demo::NetworkCredentials::from({name.data(), name_size}, line, protection);
    if (!typed || !station.connect(typed->name(), typed->password(), timer.now_us(), typed->protection())) {
      io::println("A name has 1 to {} characters, a password {} to {}", wifi::kMaxSsidLength, wifi::kMinPasswordLength,
                  wifi::kMaxPasswordLength);
      return;
    }
    credentials = typed;
    must_save = true;
  };

  const auto take = [&](Source source, std::uint8_t byte) {
    if (prompt != Prompt::None && source != typing) {
      return;
    }
    typing = source;
    typed_us = timer.now_us();
    if (prompt != Prompt::None) {
      feed_prompt(byte);
    } else {
      static_cast<void>(commands.dispatch(static_cast<char>(byte)));
    }
  };

  greet();
  if (radio && credentials) {
    static_cast<void>(
        station.connect(credentials->name(), credentials->password(), timer.now_us(), credentials->protection()));
  }

  fetch_from(saved.server());

  // What went wrong with the server, in words.
  const auto print_reason = [&] {
    if (const auto error = http.network_error()) {
      io::print("No answer from the server: {}", net::name(*error));
    } else if (const auto reason = http.error(); reason == net::HttpError::Refused) {
      io::print("The server answered {}", http.status());
    } else if (reason) {
      io::print("No luck with the server: {}", net::name(*reason));
    }
  };
  const auto show = [&](boot::FetchEvent event) {
    switch (event) {
      case boot::FetchEvent::None:
        break;
      case boot::FetchEvent::UpToDate:
        io::println("This is what the server has");
        break;
      case boot::FetchEvent::FailedBefore:
        io::println("The server has an update that failed here: not taking it again");
        break;
      case boot::FetchEvent::Changed:
        io::println("The file on the server has changed: starting over");
        break;
      case boot::FetchEvent::ChangedAgain:
        io::println("The file on the server keeps changing. Looking again in an hour");
        break;
      case boot::FetchEvent::Retrying:
        print_reason();
        io::println(". Trying again in {} s", static_cast<std::uint32_t>(fetcher.retry_us() / 1'000'000u));
        break;
      case boot::FetchEvent::GaveUp:
        print_reason();
        io::println(". Looking again in an hour");
        break;
      case boot::FetchEvent::Refused:
        io::println("Did not take the server's update: {}. Looking again in an hour", boot::name(fetcher.status()));
        break;
      case boot::FetchEvent::Overtaken:
        io::println("Another update came first. Looking again in an hour");
        break;
      case boot::FetchEvent::Installed:  // the main loop says so
        break;
    }
  };

  auto terminal = io::EdgeDetector{};
  auto greet_at = std::uint64_t{0u};  // 0 = nothing pending

  while (true) {
    usb.poll();
    if (radio) {
      station.update(timer.now_us());
      net::Net::poll();
    }

    if (const auto config = net::Net::config()) {
      if (!server.started()) {
        if (const auto started = server.start(); !started && !told_no_server) {
          told_no_server = true;
          io::println("Cannot take updates: {}", net::name(started.error()));
        }
      }
      if (must_save) {
        must_save = false;
        io::println("{}", saved.save(*credentials) ? "Kept this network for the next start"
                                                   : "The flash did not take the network: it is lost at a restart");
      }
      if (slot.trial && server.started()) {
        const auto confirmed = boot::confirm();
        slot.trial = false;
        io::println("{}", confirmed ? "Confirmed this update" : "Could not confirm this update");
      }
    }
    server.update(timer.now_us());
    // Not on trial: the other slot is the way back then.
    if (source_size != 0u && net::Net::config() && slot.number && !slot.trial && !receiver.installed() && !fetched) {
      const auto event = fetcher.update(timer.now_us());
      fetched = event == boot::FetchEvent::Installed;
      // The reason for a retry is gone with the next try, so it is shown now or never.
      if (event != boot::FetchEvent::None && (prompt == Prompt::None || event != boot::FetchEvent::Retrying)) {
        news = event;
      }
    }
    if (prompt == Prompt::None) {
      show(std::exchange(news, boot::FetchEvent::None));
    }

    if (const auto receiving = receiver.receiving(); prompt == Prompt::None && receiving != was_receiving) {
      was_receiving = receiving;
      if (receiving) {
        io::println("Receiving an update of {} bytes...", updater.total());
      } else if (!receiver.installed() && !fetched) {
        io::println("The update ended early or was refused: nothing changed");
      }
    }
    const auto now = timer.now_us();
    if ((receiver.installed() || fetched) && !installed_us) {
      io::println("Installed: restarting into it");
      installed_us = now;
    }
    if (installed_us && !closed_us && (!server.serving() || now - *installed_us > kLastReplyUs)) {
      closed_us = now;
    }
    if (closed_us && now - *closed_us > kClosingUs) {
      rp2040::hal::Watchdog{}.reboot(50u);  // once: every call starts the 50 ms anew
      while (true) {
        usb.poll();
      }
    }

    // News waits while something is being typed.
    const auto config = net::Net::config();
    const auto address = config ? std::optional{config->address} : std::nullopt;
    if (prompt == Prompt::None && (station.state() != shown_state || address != shown_address)) {
      shown_state = station.state();
      shown_address = address;
      print_status();
    }

    // 200 ms steps in a 2.4 s cycle: a flash at step 0, and at step 2 for slot B.
    const auto step = (now / 200'000u) % 12u;
    const auto lit = receiver.receiving() || step == 0u || (slot.number == 1u && step == 2u);
    if (radio && lit != led.is_on()) {
      led.toggle();
    }

    const auto connected = usb.connected();
    if (const auto edge = terminal.update(connected); edge != io::Edge::None) {
      if (typing == Source::Usb) {
        prompt = Prompt::None;  // of a terminal that is gone
      }
      if (edge == io::Edge::Rising) {
        greet_at = now + kSettleUs;
      }
    }
    if (prompt != Prompt::None && now - typed_us > kPromptUs) {
      prompt = Prompt::None;
      io::println();
    }
    if (!connected || greet_at != 0u) {
      while (usb.read_byte()) {
      }
    } else if (const auto byte = usb.read_byte()) {
      take(Source::Usb, *byte);
    }
    if (connected && greet_at != 0u && now >= greet_at && prompt == Prompt::None) {
      greet_at = 0u;
      greet();
    }
    if (auto& uart = Console::uart(); uart.is_readable()) {
      take(Source::Uart, uart.read_frame_blocking().data);
    }
    if (!Console::uart().is_readable() && usb.available() == 0u) {  // one character is read each time
      cyw43::Cyw43::wait(1000u);
    }
  }
}
