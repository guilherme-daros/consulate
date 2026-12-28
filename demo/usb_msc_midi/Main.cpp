#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "Tune.hpp"
#include "consulate/io/Commands.hpp"
#include "consulate/io/EdgeDetector.hpp"
#include "consulate/io/Format.hpp"
#include "consulate/time/Periodic.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/usb/MidiProtocol.hpp"
#include "rp2040/usb/MscRamDisk.hpp"
#include "rp2040/usb/UsbMidi.hpp"
#include "rp2040/usb/UsbMsc.hpp"
#include "rp2040/usb/UsbSerial.hpp"

using namespace consulate;
using namespace std::chrono_literals;

struct consulate::io::DefaultSink {
  using type = rp2040::usb::UsbSerial;
};

struct consulate::io::DefaultSource {
  using type = rp2040::usb::UsbSerial;
};

// Standalone bare-metal RP2040 Composite USB CDC + Mass Storage (32 KB FAT12 RAM disk) + USB-MIDI 1.0 demo.
// Zero pico-sdk, zero newlib, zero printf, zero heap allocation.

namespace {

using RamDisk = rp2040::usb::MscRamDisk<64u, 512u>;

// Keep the 32 KB RAM disk in .bss (not on the main stack).
RamDisk g_ram_disk{};

struct MidiTriadPlayer {
  static constexpr auto kNotes = std::array<std::uint8_t, 3>{60u, 64u, 67u};  // C4, E4, G4
  static constexpr std::uint8_t kAllNotesMask = 0x07u;

  bool active = false;
  std::uint8_t sounding_mask = 0u;
  std::uint8_t pending_note_off_mask = 0u;
  std::uint8_t pending_note_on_mask = 0u;
  std::uint64_t release_at_us = 0u;

  void trigger(std::uint64_t now_us) noexcept {
    // If re-triggered while notes are already sounding, queue NoteOff before the new NoteOn triad.
    pending_note_off_mask = static_cast<std::uint8_t>(pending_note_off_mask | sounding_mask);
    pending_note_on_mask = kAllNotesMask;
    active = true;
    release_at_us = now_us + 400'000u;
  }

  void step(std::uint64_t now_us) noexcept {
    if (!rp2040::usb::UsbMidi::mounted()) {
      return;
    }

    // 1. Drain any pending NoteOff packets first (retrying on next step if MIDI TX FIFO is full).
    for (auto i = std::size_t{0u}; i < kNotes.size(); ++i) {
      const auto bit = static_cast<std::uint8_t>(std::uint8_t{1u} << i);
      if ((pending_note_off_mask & bit) != 0u) {
        if (!rp2040::usb::UsbMidi::note_off(0u, kNotes[i], 0u)) {
          return;
        }
        pending_note_off_mask = static_cast<std::uint8_t>(pending_note_off_mask & ~bit);
        sounding_mask = static_cast<std::uint8_t>(sounding_mask & ~bit);
      }
    }

    // 2. Drain any pending NoteOn packets.
    for (auto i = std::size_t{0u}; i < kNotes.size(); ++i) {
      const auto bit = static_cast<std::uint8_t>(std::uint8_t{1u} << i);
      if ((pending_note_on_mask & bit) != 0u) {
        if (!rp2040::usb::UsbMidi::note_on(0u, kNotes[i], 100u)) {
          return;
        }
        pending_note_on_mask = static_cast<std::uint8_t>(pending_note_on_mask & ~bit);
        sounding_mask = static_cast<std::uint8_t>(sounding_mask | bit);
      }
    }

    // 3. Once the hold interval elapses, queue NoteOff and only clear `active` after all NoteOffs succeed.
    if (active && now_us >= release_at_us) {
      if (sounding_mask != 0u) {
        pending_note_off_mask = static_cast<std::uint8_t>(pending_note_off_mask | sounding_mask);
        for (auto i = std::size_t{0u}; i < kNotes.size(); ++i) {
          const auto bit = static_cast<std::uint8_t>(std::uint8_t{1u} << i);
          if ((pending_note_off_mask & bit) != 0u) {
            if (!rp2040::usb::UsbMidi::note_off(0u, kNotes[i], 0u)) {
              return;
            }
            pending_note_off_mask = static_cast<std::uint8_t>(pending_note_off_mask & ~bit);
            sounding_mask = static_cast<std::uint8_t>(sounding_mask & ~bit);
          }
        }
      }
      if (sounding_mask == 0u && pending_note_off_mask == 0u && pending_note_on_mask == 0u) {
        active = false;
      }
    }
  }
};

void print_banner() {
  io::println();
  io::println("=======================================================");
  io::println(" Consulate — RP2040 Bare-Metal USB CDC + MSC + MIDI");
  io::println(" 32 KB FAT12 RAM Disk + USB-MIDI 1.0 (cafe:100b)");
  io::println(" Zero pico-sdk | Zero malloc | Zero printf");
  io::println("=======================================================");
}

void print_disk_status() {
  io::println("RAM Disk: {} blocks x {} B ({} KB) | ready={} ro={} | reads={} writes={}", RamDisk::block_count(),
              RamDisk::block_size(), (RamDisk::kTotalBytes / 1024u), g_ram_disk.is_ready() ? "YES" : "NO",
              g_ram_disk.is_read_only() ? "YES" : "NO", g_ram_disk.read_count(), g_ram_disk.write_count());

  const auto raw = g_ram_disk.raw_storage();
  const auto data_start = RamDisk::kDataStartSector * RamDisk::kBlockSize;
  auto preview_len = std::size_t{0u};
  auto lines = std::size_t{0u};
  while (preview_len < 160u && (data_start + preview_len) < raw.size()) {
    const auto byte = raw[data_start + preview_len];
    if (byte == 0u) {
      break;
    }
    if (byte == '\n') {
      ++lines;
      if (lines >= 3u) {
        ++preview_len;
        break;
      }
    }
    ++preview_len;
  }
  const auto text = std::string_view(reinterpret_cast<const char*>(raw.data() + data_start), preview_len);
  io::println("--- README.TXT preview ---");
  io::print("{}", text);
  if (preview_len == 0u || raw[data_start + preview_len - 1u] != '\n') {
    io::println();
  }
  io::println("--------------------------");
}

void poll_incoming_midi(auto& led) {
  while (const auto pkt = rp2040::usb::UsbMidi::read_packet()) {
    led.toggle();
    const auto decoded = rp2040::usb::decode_midi_packet(*pkt);
    if (decoded.has_value()) {
      io::println("[MIDI RX] cable={} cin={:#04x} ch={} status={:#04x} d1={} d2={}", decoded->cable,
                  static_cast<std::uint8_t>(decoded->cin), decoded->channel, decoded->status, decoded->data1,
                  decoded->data2);
    } else {
      io::println("[MIDI RX raw] {:#04x} {:#04x} {:#04x} {:#04x}", pkt->bytes[0], pkt->bytes[1], pkt->bytes[2],
                  pkt->bytes[3]);
    }
  }
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"USB drive in RAM and USB MIDI">, info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  auto timer = rp2040::hal::Timer{};

  g_ram_disk.format_fat12();
  auto msc = rp2040::usb::UsbMsc{g_ram_disk};
  (void)msc;

  auto usb = rp2040::usb::UsbSerial{};
  auto triad = MidiTriadPlayer{};
  auto player = tune::Player{};

  auto commands = io::CommandTable{
      io::Command{"i", "show RAM disk status & README.TXT preview", [] { print_disk_status(); }},
      io::Command{"r", "toggle RAM disk read-only protection",
                  [] {
                    g_ram_disk.set_read_only(!g_ram_disk.is_read_only());
                    io::println("RAM Disk read-only -> {}", g_ram_disk.is_read_only() ? "ON" : "OFF");
                  }},
      io::Command{"f", "re-format FAT12 RAM disk",
                  [] {
                    // Not ready while it is rewritten, so the host sees the medium go away and come back (a host that
                    // still has the old image cached would otherwise write its stale view over the new one).
                    g_ram_disk.set_ready(false);
                    g_ram_disk.format_fat12();
                    g_ram_disk.set_ready(true);
                    io::println(
                        "RAM Disk formatted (FAT12, 32 KB); a host that had it mounted should eject and remount.");
                  }},
      io::Command{"n", "play C-major triad (C4, E4, G4) over USB-MIDI",
                  [&] {
                    if (!rp2040::usb::UsbMidi::mounted()) {
                      io::println("USB-MIDI not mounted yet.");
                      return;
                    }
                    io::println("USB-MIDI: NoteOn C4/E4/G4 (ch 0, vel 100)");
                    triad.trigger(timer.now_us());
                  }},
      io::Command{"p", "play / stop the song over USB-MIDI",
                  [&] {
                    if (!rp2040::usb::UsbMidi::mounted()) {
                      io::println("USB-MIDI not mounted yet.");
                      return;
                    }
                    if (player.playing()) {
                      player.stop();
                      io::println("Tune stopped.");
                    } else {
                      player.start(timer.now_us());
                      io::println("Playing (about a minute); p again stops.");
                    }
                  }},
      io::HelpCommand{"h"},
      io::Command{"\r\n", "", [] { io::println(); }},
  };

  auto link = io::EdgeDetector{};
  auto waiting_blink = time::Periodic{500ms, timer.now_us()};

  while (true) {
    usb.poll();

    const auto now = timer.now_us();
    const auto connected = usb.connected();

    if (link.update(connected) == io::Edge::Rising) {
      print_banner();
      commands.print_help();
    }

    if (!connected && waiting_blink.due(now)) {
      led.toggle();
    }

    triad.step(now);
    player.step(now, [](const auto& packet) { return rp2040::usb::UsbMidi::write_packet(packet); });
    poll_incoming_midi(led);
    commands.poll();
  }
}
