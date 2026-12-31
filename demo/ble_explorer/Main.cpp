// The Pico W as a Bluetooth LE central (scripts/build --baremetal --board pico_w): it looks for devices, connects to
// one and uses its services. Commands are lines on the console, UART0, GP0 (TX) / GP1 (RX), 115200 8N1:
//
//   scan           look for devices, for 5 seconds
//   c <n>          connect to device n
//   r <n>          read characteristic n
//   w <n> <hex>    write it, e.g. w 3 01
//   n <n>          have its changes sent here
//   pair           pair; then type in the six digits that the other side shows. A device that has paired is
//                  remembered, also after a reset: the next connection is encrypted without them
//   forget         forget the devices that have paired
//   d              disconnect

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "../ble_temp_sensor/SavedBonds.hpp"

#include "ble/Central.hpp"
#include "consulate/io/Format.hpp"
#include "cyw43/Bluetooth.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"

namespace {

struct Console {
  static constexpr std::string_view kLineEnding = "\r\n";

  static auto& uart() noexcept {
    static auto instance = rp2040::board::pico_w::Uart0{};
    [[maybe_unused]] static const auto baud = instance.init({.baudrate = 115200u, .rx_pull_up = true});  // once
    return instance;
  }
  static void write(std::string_view text) noexcept { uart().puts(text); }
  [[nodiscard]] static std::optional<char> read() noexcept {
    if (!uart().is_readable()) {
      return std::nullopt;
    }
    return static_cast<char>(uart().read_frame_blocking().data);
  }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = Console;
};

namespace io = consulate::io;

namespace {

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Explores Bluetooth LE devices">,
                  info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", rp2040::board::pico_w::Radio>>;

using Central = ble::Central;
using State = Central::State;

constexpr auto kScanMs = std::uint32_t{5000u};

// The next word of `line`, which loses it.
[[nodiscard]] std::string_view word(std::string_view& line) noexcept {
  while (line.starts_with(' ')) {
    line.remove_prefix(1u);
  }
  // Not line.find(), which calls memchr, and there is no libc.
  const auto end = static_cast<std::size_t>(std::ranges::find(line, ' ') - line.begin());
  const auto found = line.substr(0u, end);
  line.remove_prefix(found.size());
  return found;
}

[[nodiscard]] std::optional<std::uint32_t> number(std::string_view text) noexcept {
  if (text.empty() || text.size() > 6u) {
    return std::nullopt;
  }
  auto value = std::uint32_t{0u};
  for (const auto c : text) {
    if (c < '0' || c > '9') {
      return std::nullopt;
    }
    value = value * 10u + static_cast<std::uint32_t>(c - '0');
  }
  return value;
}

[[nodiscard]] std::optional<std::uint8_t> nibble(char c) noexcept {
  if (c >= '0' && c <= '9') {
    return static_cast<std::uint8_t>(c - '0');
  }
  const auto lower = static_cast<char>(c | 0x20);
  if (lower >= 'a' && lower <= 'f') {
    return static_cast<std::uint8_t>(lower - 'a' + 10);
  }
  return std::nullopt;
}

// A name is the other side's bytes: only plain characters are sent to the terminal.
void print_name(std::string_view name) noexcept {
  for (const auto c : name) {
    io::print("{}", c >= ' ' && c < 0x7f ? c : '?');
  }
}

void print_devices() noexcept {
  const auto devices = Central::devices();
  io::println("{} device(s)", devices.size());
  for (auto i = std::size_t{0u}; i < devices.size(); ++i) {
    const auto& device = devices[i];
    const auto& a = device.address;
    io::print("  {:>2}  {:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}  {:>4}  ", i, a[0], a[1], a[2], a[3], a[4], a[5],
              static_cast<int>(device.rssi));
    print_name(device.name());
    for (auto service : std::span{device.services}.first(device.service_count)) {
      io::print(" [{:04x}]", service);
    }
    io::println();
  }
}

void print_characteristics() noexcept {
  const auto characteristics = Central::characteristics();
  io::println("{} characteristic(s): number, service, characteristic, what it allows", characteristics.size());
  for (auto i = std::size_t{0u}; i < characteristics.size(); ++i) {
    const auto& c = characteristics[i];
    io::print("  {:>2}  ", i);
    if (c.service != 0u) {
      io::print("{:04x}  ", c.service);
    } else {
      io::print("long  ");
    }
    if (c.uuid != 0u) {
      io::print("{:04x}", c.uuid);
    } else {
      for (const auto byte : c.uuid128) {
        io::print("{:02x}", byte);
      }
    }
    io::println("  {}{}{}", c.read ? "read " : "", c.write ? "write " : "", c.notify ? "notify" : "");
  }
  if (Central::truncated()) {
    io::println("The device has more than this list holds");
  }
}

void print_value(std::size_t characteristic, std::span<const std::uint8_t> value) noexcept {
  io::print("{}:", characteristic);
  for (const auto byte : value) {
    io::print(" {:02x}", byte);
  }
  io::println();
}

void help() noexcept { io::println("Commands: scan, c <n>, r <n>, w <n> <hex>, n <n>, pair, forget, d"); }

struct Explorer {
  std::uint32_t scan_started_ms = 0u;

  void run(std::string_view line, std::uint32_t now_ms) noexcept {
    const auto command = word(line);
    if (command.empty()) {
      return;
    }
    if (const auto passkey = number(command); passkey && Central::passkey_wanted()) {
      report(Central::enter_passkey(*passkey));
    } else if (command == "scan") {
      const auto started = Central::scan();
      if (started) {
        scan_started_ms = now_ms;
      }
      report(started);
    } else if (command == "d") {
      Central::disconnect();
    } else if (command == "pair") {
      report(Central::pair());
    } else if (command == "forget") {
      io::println("{}", Central::forget_bonds() ? "Forgotten" : demo::kNotForgotten);
    } else if (command == "c") {
      const auto n = number(word(line));
      report(n && *n < Central::devices().size() && Central::connect(Central::devices()[*n]));
    } else if (command == "r" || command == "n") {
      const auto n = number(word(line));
      report(n && (command == "r" ? Central::read(*n) : Central::subscribe(*n)));
    } else if (command == "w") {
      write(line);
    } else {
      help();
    }
  }

  static void write(std::string_view line) noexcept {
    const auto n = number(word(line));
    const auto hex = word(line);
    auto bytes = std::array<std::uint8_t, Central::kMaxWriteLength>{};
    auto ok = n && !hex.empty() && hex.size() % 2u == 0u && hex.size() / 2u <= bytes.size();
    for (auto i = std::size_t{0u}; ok && i < hex.size(); i += 2u) {
      const auto high = nibble(hex[i]);
      const auto low = nibble(hex[i + 1u]);
      ok = high && low;
      if (ok) {
        bytes[i / 2u] = static_cast<std::uint8_t>((*high << 4u) | *low);
      }
    }
    const auto accepted = ok && Central::write(*n, std::span{bytes}.first(hex.size() / 2u));
    report(accepted);
    if (accepted && !Central::busy()) {
      io::println("Sent");  // a write that the other side does not answer
    }
  }

  static void report(bool accepted) noexcept {
    if (!accepted) {
      io::println("Not possible now, or not like that");
    }
  }
};

}  // namespace

int main() {
  const auto timer = rp2040::hal::Timer{};
  const auto now_ms = [&] { return static_cast<std::uint32_t>(timer.now_us() / 1000u); };
  io::println();
  io::println("=== Consulate BLE explorer ===");

  const auto radio = cyw43::Bluetooth::start();
  Central::on_value(print_value);
  if (!radio || !Central::init(cyw43::kController, "consulate-explorer") ||
      !Central::allow_pairing(ble::Pairing::Passkey) || !Central::keep_bonds(demo::kSavedBonds) || !Central::start()) {
    io::println("Bluetooth did not start: {}", radio ? "no reason known" : wifi::name(radio.error()));
    while (true) {
    }
  }

  auto explorer = Explorer{};
  auto shown = State::Starting;
  auto line = std::array<char, 64>{};
  auto length = std::size_t{0u};
  auto was_busy = false;
  auto was_pairing = false;
  auto were_kept = true;
  auto asked_for_passkey = false;
  while (true) {
    Central::poll(now_ms());

    if (const auto state = Central::state(); state != shown) {
      if (state == State::Idle && shown == State::Starting) {
        help();
      } else if (state == State::Idle && shown == State::Connecting) {
        io::println("Not connected");
      } else if (state == State::Idle && (shown == State::Connected || shown == State::Discovering)) {
        io::println("Disconnected");
      } else if (state == State::Connecting) {
        io::println("Connecting");
      } else if (state == State::Connected) {
        print_characteristics();
        if (Central::encrypted()) {
          io::println("Encrypted");  // with a device that has paired before
        } else if (Central::lost_bond()) {
          io::println("Not encrypted: this device has paired before, and refuses now. Try \"pair\"");
        }
        was_busy = false;  // the end of the discovery is not a request's
      } else if (state == State::Failed) {
        io::println("Bluetooth failed: reset the board");
      }
      shown = state;
    }
    if (Central::state() == State::Scanning && now_ms() - explorer.scan_started_ms >= kScanMs) {
      Central::stop_scan();
      print_devices();
    }
    if (const auto busy = Central::busy(); busy != was_busy) {
      was_busy = busy;
      if (!busy && Central::state() == State::Connected) {
        const auto error = Central::error();
        if (error == 0u) {
          io::println("Done");
        } else {
          io::println("Refused, ATT error {:#04x}{}", error, error == 0x05u || error == 0x0fu ? ": try \"pair\"" : "");
        }
      }
    }
    if (const auto wanted = Central::passkey_wanted(); wanted != asked_for_passkey) {
      asked_for_passkey = wanted;
      if (wanted) {
        io::println("Type the passkey that the other side shows");
      }
    }
    if (const auto kept = Central::bonds_kept(); kept != were_kept) {
      were_kept = kept;
      if (!kept) {
        io::println("{}", demo::kNotKept);
      }
    }
    if (const auto pairing = Central::pairing(); pairing != was_pairing) {
      was_pairing = pairing;
      if (!pairing && Central::state() == State::Connected) {
        io::println("{}", Central::encrypted() ? "Encrypted" : "Pairing failed");
      }
    }

    while (const auto c = Console::read()) {
      if (*c == '\r' || *c == '\n') {
        if (length != 0u) {
          io::println();
          explorer.run({line.data(), length}, now_ms());
          length = 0u;
        }
      } else if ((*c == '\b' || *c == 0x7f) && length != 0u) {
        --length;
        io::print("\b \b");
      } else if (*c >= ' ' && *c < 0x7f && length < line.size()) {
        line[length++] = *c;
        io::print("{}", *c);
      }
    }
    cyw43::Cyw43::wait(1000u);
  }
}
