#ifndef CONSULATE_RP2040_WIFI_BLUETOOTH_HPP
#define CONSULATE_RP2040_WIFI_BLUETOOTH_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "rp2040/ble/Controller.hpp"
#include "rp2040/wifi/Cyw43.hpp"

// Bluetooth on the CYW43439 of the Pico W, as HCI packets (Bluetooth Core Specification, Vol 4). Link rp2040_cyw43_bt,
// which takes the place of rp2040_cyw43 and has Cyw43 too; its chip firmware is the one for Wi-Fi and Bluetooth
// together. ble/ has what uses it.
//
// As for Cyw43: one core, never from an interrupt handler, and Cyw43::poll() in the main loop.

namespace rp2040::wifi {

struct Bluetooth {
  // The longest packet send() takes: enough for every command, and for ACL data only in small pieces.
  static constexpr std::size_t kMaxSendLength = 259u;
  static constexpr std::uint16_t kSetAddressCommand = 0xfc01u;  // Broadcom's, and so Cypress's

  // Starts the chip if it does not run yet, and its Bluetooth side, which takes a few hundred milliseconds more. After
  // an error it may be repeated; if the chip was running already (Wi-Fi), call Cyw43::stop() first.
  [[nodiscard]] static std::expected<void, Error> start() noexcept;
  [[nodiscard]] static std::expected<void, ble::HciError> send(ble::HciPacket type,
                                                               std::span<const std::uint8_t> packet) noexcept;
  // The next packet the chip has sent, if any.
  [[nodiscard]] static std::expected<ble::HciReceived, ble::HciError> receive(std::span<std::uint8_t> buffer) noexcept;
  // The chip's Wi-Fi address plus one, as the pico-sdk has it.
  [[nodiscard]] static ble::Address address() noexcept;
};

static_assert(Bluetooth::kMaxSendLength >= 255u, "too short for ble::Peripheral and ble::Central");

// For ble::Advertiser, ble::Peripheral and ble::Central, once Bluetooth::start() has worked.
inline constexpr auto kCyw43Controller = ble::Controller{
    .address = Bluetooth::address,
    .send = Bluetooth::send,
    .receive = Bluetooth::receive,
    .poll = Cyw43::poll,
    .max_send_length = Bluetooth::kMaxSendLength,
    .set_address_command = Bluetooth::kSetAddressCommand,
};

}  // namespace rp2040::wifi

#endif
