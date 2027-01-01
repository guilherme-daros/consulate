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

void print_uuid(const auto& characteristic) noexcept {
  if (characteristic.uuid != 0u) {
    io::print("{:04x}", characteristic.uuid);
    return;
  }
  for (const auto byte : characteristic.uuid128) {
    io::print("{:02x}", byte);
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
    print_uuid(c);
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
      scan(now_ms);
    } else if (command == "d") {
      Central::disconnect();
    } else if (command == "pair") {
      report(Central::pair());
    } else if (command == "forget") {
      forget();
    } else {
      run_on_item(command, line);
    }
  }

  // The commands that take a number; `line` is what follows the command.
  static void run_on_item(std::string_view command, std::string_view line) noexcept {
    if (command == "c") {
      connect(line);
    } else if (command == "r") {
      read(line);
    } else if (command == "n") {
      subscribe(line);
    } else if (command == "w") {
      write(line);
    } else {
      help();
    }
  }

  static void forget() noexcept { io::println("{}", Central::forget_bonds() ? "Forgotten" : demo::kNotForgotten); }

  void scan(std::uint32_t now_ms) noexcept {
    const auto started = Central::scan();
    if (started) {
      scan_started_ms = now_ms;
    }
    report(started);
  }

  static void read(std::string_view line) noexcept {
    const auto n = number(word(line));
    report(n && Central::read(*n));
  }

  static void subscribe(std::string_view line) noexcept {
    const auto n = number(word(line));
    report(n && Central::subscribe(*n));
  }

  static void connect(std::string_view line) noexcept {
    const auto n = number(word(line));
    report(n && *n < Central::devices().size() && Central::connect(Central::devices()[*n]));
  }

  // Two digits for each byte. False if that is not what it is, or if there is no room for them.
  [[nodiscard]] static bool parse_hex(std::string_view hex, std::span<std::uint8_t> out) noexcept {
    if (hex.empty() || hex.size() % 2u != 0u || hex.size() / 2u > out.size()) {
      return false;
    }
    for (auto i = std::size_t{0u}; i < hex.size(); i += 2u) {
      const auto high = nibble(hex[i]);
      const auto low = nibble(hex[i + 1u]);
      if (!high || !low) {
        return false;
      }
      out[i / 2u] = static_cast<std::uint8_t>((*high << 4u) | *low);
    }
    return true;
  }

  static void write(std::string_view line) noexcept {
    const auto n = number(word(line));
    const auto hex = word(line);
    auto bytes = std::array<std::uint8_t, Central::kMaxWriteLength>{};
    const auto accepted = n && parse_hex(hex, bytes) && Central::write(*n, std::span{bytes}.first(hex.size() / 2u));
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

// Says what has changed since the last time.
class Reporter {
 public:
  void report_state() noexcept {
    const auto state = Central::state();
    if (state == shown_) {
      return;
    }
    if (state == State::Idle) {
      report_idle();
    } else if (state == State::Connecting) {
      io::println("Connecting");
    } else if (state == State::Connected) {
      print_characteristics();
      report_known_device();
      was_busy_ = false;  // the end of the discovery is not a request's
    } else if (state == State::Failed) {
      io::println("Bluetooth failed: reset the board");
    }
    shown_ = state;
  }

  void report_request() noexcept {
    const auto busy = Central::busy();
    if (busy == was_busy_) {
      return;
    }
    was_busy_ = busy;
    if (busy || Central::state() != State::Connected) {
      return;
    }
    const auto error = Central::error();
    if (error == 0u) {
      io::println("Done");
    } else {
      io::println("Refused, ATT error {:#04x}{}", error, error == 0x05u || error == 0x0fu ? ": try \"pair\"" : "");
    }
  }

  void report_pairing() noexcept {
    if (const auto wanted = Central::passkey_wanted(); wanted != asked_for_passkey_) {
      asked_for_passkey_ = wanted;
      if (wanted) {
        io::println("Type the passkey that the other side shows");
      }
    }
    if (const auto kept = Central::bonds_kept(); kept != were_kept_) {
      were_kept_ = kept;
      if (!kept) {
        io::println("{}", demo::kNotKept);
      }
    }
    if (const auto pairing = Central::pairing(); pairing != was_pairing_) {
      was_pairing_ = pairing;
      if (!pairing && Central::state() == State::Connected) {
        io::println("{}", Central::encrypted() ? "Encrypted" : "Pairing failed");
      }
    }
  }

 private:
  // What being idle means depends on what came before.
  void report_idle() const noexcept {
    if (shown_ == State::Starting) {
      help();
    } else if (shown_ == State::Connecting) {
      io::println("Not connected");
    } else if (shown_ == State::Connected || shown_ == State::Discovering) {
      io::println("Disconnected");
    }
  }

  static void report_known_device() noexcept {
    if (Central::encrypted()) {
      io::println("Encrypted");  // with a device that has paired before
    } else if (Central::lost_bond()) {
      io::println("Not encrypted: this device has paired before, and refuses now. Try \"pair\"");
    }
  }

  State shown_ = State::Starting;
  bool was_busy_ = false;
  bool was_pairing_ = false;
  bool were_kept_ = true;
  bool asked_for_passkey_ = false;
};

// The line being typed, echoed as it comes.
class LineInput {
 public:
  // Returns the line that `c` completes, unless it is empty. It is good until the next call.
  [[nodiscard]] std::optional<std::string_view> feed(char c) noexcept {
    if (c == '\r' || c == '\n') {
      return finish();
    }
    if ((c == '\b' || c == 0x7f) && length_ != 0u) {
      --length_;
      io::print("\b \b");
    } else if (c >= ' ' && c < 0x7f && length_ < line_.size()) {
      line_[length_++] = c;
      io::print("{}", c);
    }
    return std::nullopt;
  }

 private:
  [[nodiscard]] std::optional<std::string_view> finish() noexcept {
    if (length_ == 0u) {
      return std::nullopt;
    }
    io::println();
    const auto line = std::string_view{line_.data(), length_};
    length_ = 0u;
    return line;
  }

  std::array<char, 64> line_{};
  std::size_t length_ = 0u;
};

// Says why if it does not start.
[[nodiscard]] bool start_bluetooth() {
  const auto radio = cyw43::Bluetooth::start();
  Central::on_value(print_value);
  if (radio && Central::init(cyw43::kController, "consulate-explorer") &&
      Central::allow_pairing(ble::Pairing::Passkey) && Central::keep_bonds(demo::kSavedBonds) && Central::start()) {
    return true;
  }
  io::println("Bluetooth did not start: {}", radio ? "no reason known" : wifi::name(radio.error()));
  return false;
}

}  // namespace

int main() {
  const auto timer = rp2040::hal::Timer{};
  const auto now_ms = [&] {
    return static_cast<std::uint32_t>(timer.now_us() / 1000u);
  };
  io::println();
  io::println("=== Consulate BLE explorer ===");

  if (!start_bluetooth()) {
    while (true) {
    }
  }

  auto explorer = Explorer{};
  auto reporter = Reporter{};
  auto input = LineInput{};
  while (true) {
    Central::poll(now_ms());

    reporter.report_state();
    if (Central::state() == State::Scanning && now_ms() - explorer.scan_started_ms >= kScanMs) {
      Central::stop_scan();
      print_devices();
    }
    reporter.report_request();
    reporter.report_pairing();

    while (const auto c = Console::read()) {
      if (const auto line = input.feed(*c)) {
        explorer.run(*line, now_ms());
      }
    }
    cyw43::Cyw43::wait(1000u);
  }
}
