#ifndef CONSULATE_RP2040_WIFI_BLUETOOTH_HPP
#define CONSULATE_RP2040_WIFI_BLUETOOTH_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "rp2040/wifi/Cyw43.hpp"

// Bluetooth on the CYW43439 of the Pico W, as HCI packets (Bluetooth Core Specification, Vol 4). Link rp2040_cyw43_bt,
// which takes the place of rp2040_cyw43 and has Cyw43 too; its chip firmware is the one for Wi-Fi and Bluetooth
// together. ble/Advertiser.hpp is a user of it.
//
// As for Cyw43: one core, never from an interrupt handler, and Cyw43::poll() in the main loop.

namespace rp2040::wifi {

enum class HciPacket : std::uint8_t {
  Command = 0x01,
  Acl = 0x02,
  Sco = 0x03,
  Event = 0x04,
};

struct Bluetooth {
  struct Received {
    HciPacket type{HciPacket::Event};
    std::size_t length{0u};  // 0: nothing is waiting
  };

  // The longest packet send() takes: enough for every command, and for ACL data only in small pieces.
  static constexpr std::size_t kMaxSendLength = 259u;

  // Starts the chip if it does not run yet, and its Bluetooth side, which takes a few hundred milliseconds more. After
  // an error it may be repeated; if the chip was running already (Wi-Fi), call Cyw43::stop() first.
  [[nodiscard]] static std::expected<void, Cyw43Error> start() noexcept;
  // Busy: the chip has not taken earlier packets yet.
  [[nodiscard]] static std::expected<void, Cyw43Error> send(HciPacket type,
                                                            std::span<const std::uint8_t> packet) noexcept;
  // The next packet the chip has sent, if any. InvalidArg if `buffer` is too small for it; the packet is lost.
  [[nodiscard]] static std::expected<Received, Cyw43Error> receive(std::span<std::uint8_t> buffer) noexcept;
};

}  // namespace rp2040::wifi

#endif
