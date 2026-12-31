#ifndef CONSULATE_RP2040_BLE_CONTROLLER_HPP
#define CONSULATE_RP2040_BLE_CONTROLLER_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

// A Bluetooth controller, as the host side of this library uses it: HCI packets (Bluetooth Core Specification, Vol 4).
// The driver of the chip fills a Controller in, starts the chip, and it must outlive the program.

namespace rp2040::ble {

using Address = std::array<std::uint8_t, 6>;  // as it is written: most significant byte first

enum class HciPacket : std::uint8_t {
  Command = 0x01,
  Acl = 0x02,
  Sco = 0x03,
  Event = 0x04,
};

enum class HciError : std::uint8_t {
  Busy,     // no room for the packet, even after the wait that send() makes
  TooLong,  // for the controller to take, or for the buffer it should go to; the packet is lost
  Failed,   // the controller does not run, or cannot be reached
};

struct HciReceived {
  HciPacket type{HciPacket::Event};
  std::size_t length{0u};  // 0: nothing is waiting
};

// All of it is called from the main loop only, and calls nothing back.
struct Controller {
  Address (*address)() noexcept;  // the public address it is to have
  // Peripheral and Central call it again at once when it is Busy, a thousand times and without poll(), and then fail
  // for good. So where another task makes the room, this waits for it: some milliseconds each time, not for ever.
  std::expected<void, HciError> (*send)(HciPacket type, std::span<const std::uint8_t> packet) noexcept;
  std::expected<HciReceived, HciError> (*receive)(std::span<std::uint8_t> buffer) noexcept;
  void (*poll)() noexcept;
  std::size_t max_send_length;  // the longest packet that send() takes
  // The chip maker's command that sets the public address, which HCI has none for. 0: the chip has it already.
  std::uint16_t set_address_command;
};

}  // namespace rp2040::ble

#endif
