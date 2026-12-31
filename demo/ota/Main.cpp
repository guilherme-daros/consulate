#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "BootPublicKey.hpp"  // generated from CONSULATE_BOOT_PUBLIC_KEY by CMake
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/boot/AppSlot.hpp"
#include "rp2040/boot/OtaReceiver.hpp"
#include "rp2040/boot/OtaUpdate.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/usb/UsbSerial.hpp"

// Over-the-air update demo: this application replaces itself with a signed .rpimg that arrives over USB CDC.
//
// It runs from either application slot of the bootloader's table. `scripts/flash` sends a signed `.rpimg` (any app
// built by this repository) as frames (see rp2040/boot/OtaReceiver.hpp); this app checks the signature while the
// image streams into the slot that is NOT running (rp2040/boot/OtaUpdate.hpp), marks it the one to boot, and resets.
// The bootloader then starts the new image as a trial. Nothing is printed: the link carries binary frames.
//
// The LED says what is happening:
//   one flash every 2.4 s    running from slot A       two flashes: running from slot B
//   steady on                an update is being received (the slot erase and the signature check take a while)
//
// A trial image has three boots to confirm itself. This demo confirms once a host has had the port open for a moment
// (so a newly installed copy of it is kept as soon as you connect).

namespace {

constexpr std::size_t kMaxRelocs = 4096u;  // offsets kept for the updater: images up to a few hundred KB of code
constexpr std::uint64_t kSettleUs = 300'000u;
constexpr std::uint64_t kFrameTimeoutUs = 200'000u;  // a frame that stops half way is dropped after this
constexpr std::uint64_t kRebootDelayUs = 300'000u;   // the last reply needs to reach the host first

using Updater = rp2040::boot::OtaUpdater<rp2040::hal::Flash>;
using Receiver = rp2040::boot::OtaReceiver<Updater, kMaxRelocs>;

// How many flashes per cycle: the slot number plus one, or three if this image was not started from a slot.
std::uint32_t flashes_for_running_slot() {
  const auto table = rp2040::boot::read_table();
  if (!table.has_value()) {
    return 3u;
  }
  const auto slot = rp2040::boot::slot_containing(*table, rp2040::boot::running_image_address());
  return slot.has_value() ? static_cast<std::uint32_t>(*slot) + 1u : 3u;
}

bool this_slot_is_a_trial() {
  const auto table = rp2040::boot::read_table();
  return table.has_value() && table->slots[table->active].state == rp2040::boot::SlotState::Trial;
}

void discard_input(rp2040::usb::UsbSerial& usb) {
  while (usb.read_byte().has_value()) {
  }
}

// Notes since when a host has had the port open. Without one an update that was coming in is over.
void follow_connection(rp2040::usb::UsbSerial& usb, Receiver& receiver, std::uint64_t now,
                       std::optional<std::uint64_t>& connected_since) {
  if (!usb.connected()) {
    connected_since.reset();
    receiver.reset();
  } else if (!connected_since.has_value()) {
    connected_since = now;
    discard_input(usb);  // what a terminal or ModemManager sends as the port opens
  }
}

// Feeds the receiver what has arrived and sends its replies. True if a reply was that the update is installed.
[[nodiscard]] bool receive(rp2040::usb::UsbSerial& usb, Receiver& receiver, std::uint64_t now,
                           std::uint64_t& last_byte_us) {
  auto installed = false;
  while (const auto byte = usb.read_byte()) {
    last_byte_us = now;
    if (const auto reply = receiver.feed(*byte)) {
      const auto data = std::array{static_cast<std::byte>(*reply)};
      (void)usb.write(data);
      usb.flush();
      installed = installed || receiver.installed();
    }
  }
  if (receiver.in_frame() && now - last_byte_us > kFrameTimeoutUs) {
    receiver.reset();
  }
  return installed;
}

// Once: reboot() restarts the countdown every time it is called, so calling it from the main loop would keep pushing
// the reset 50 ms into the future. This just keeps USB serviced until the watchdog fires.
[[noreturn]] void restart(rp2040::usb::UsbSerial& usb) {
  rp2040::hal::Watchdog{}.reboot(50u);
  while (true) {
    usb.poll();
  }
}

// 200 ms steps in a 2.4 s cycle: a flash at step 0, and at step 2 for slot B.
constexpr bool is_flashing(std::uint64_t now, std::uint32_t flashes) {
  const auto step = (now / 200'000u) % 12u;
  return step == 0u || (flashes >= 2u && step == 2u) || (flashes >= 3u && step == 4u);
}

}  // namespace

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo = info::entries<info::Description<"Replaces itself with an image received over USB serial">,
                                     info::Pins<"LED", rp2040::board::pico::LedPin>>;

int main() {
  auto led = rp2040::board::pico::OnboardLed{};
  led.init(/*initial_on=*/false);
  auto timer = rp2040::hal::Timer{};
  auto usb = rp2040::usb::UsbSerial{};

  // Static: the receiver holds the relocation offsets (16 KB) and a frame buffer.
  static auto flash = rp2040::hal::Flash{};
  static auto updater = Updater{flash, kBootPublicKey, rp2040::boot::running_image_address()};
  static auto receiver = Receiver{updater};

  const auto flashes = flashes_for_running_slot();
  auto connected_since = std::optional<std::uint64_t>{};
  auto confirm_pending = this_slot_is_a_trial();
  auto last_byte_us = timer.now_us();
  auto reboot_at = std::optional<std::uint64_t>{};

  while (true) {
    usb.poll();
    const auto now = timer.now_us();

    follow_connection(usb, receiver, now, connected_since);

    if (connected_since.has_value() && now - *connected_since >= kSettleUs) {
      if (confirm_pending) {
        confirm_pending = false;
        (void)rp2040::boot::confirm();
      }
      if (receive(usb, receiver, now, last_byte_us) && !reboot_at.has_value()) {
        reboot_at = now + kRebootDelayUs;
      }
    }

    if (reboot_at.has_value() && now >= *reboot_at) {
      restart(usb);
    }

    led.set(receiver.receiving() || is_flashing(now, flashes));
  }
}
