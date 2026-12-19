#ifndef CONSULATE_RP2040_USB_USB_MIDI_HPP
#define CONSULATE_RP2040_USB_USB_MIDI_HPP

#include <cstdint>
#include <optional>

#include "rp2040/usb/MidiProtocol.hpp"

extern "C" {
#include "tusb.h"
}

// Idiomatic C++23 wrapper around upstream TinyUSB USB-MIDI 1.0 device class.
// Non-initializing class facet: composes cleanly alongside UsbSerial and UsbMsc.

namespace rp2040::usb {

class UsbMidi {
 public:
  [[nodiscard]] static bool mounted() noexcept { return tud_midi_mounted(); }

  [[nodiscard]] static std::uint32_t available() noexcept { return tud_midi_available(); }

  static bool write_packet(const MidiEventPacket& pkt) noexcept {
    if (!mounted()) {
      return false;
    }
    return tud_midi_packet_write(pkt.bytes.data());
  }

  [[nodiscard]] static std::optional<MidiEventPacket> read_packet() noexcept {
    auto pkt = MidiEventPacket{};
    if (!tud_midi_packet_read(pkt.bytes.data())) {
      return std::nullopt;
    }
    return pkt;
  }

  [[nodiscard]] static std::optional<DecodedMidiMessage> read_decoded() noexcept {
    const auto pkt = read_packet();
    if (!pkt.has_value()) {
      return std::nullopt;
    }
    return decode_midi_packet(*pkt);
  }

  static bool note_on(std::uint8_t channel, std::uint8_t note, std::uint8_t velocity,
                      std::uint8_t cable = 0u) noexcept {
    return write_packet(MidiEventPacket::note_on(channel, note, velocity, cable));
  }

  static bool note_off(std::uint8_t channel, std::uint8_t note, std::uint8_t velocity = 0u,
                       std::uint8_t cable = 0u) noexcept {
    return write_packet(MidiEventPacket::note_off(channel, note, velocity, cable));
  }

  static bool control_change(std::uint8_t channel, std::uint8_t controller, std::uint8_t value,
                             std::uint8_t cable = 0u) noexcept {
    return write_packet(MidiEventPacket::control_change(channel, controller, value, cable));
  }

  static bool program_change(std::uint8_t channel, std::uint8_t program, std::uint8_t cable = 0u) noexcept {
    return write_packet(MidiEventPacket::program_change(channel, program, cable));
  }

  static bool channel_pressure(std::uint8_t channel, std::uint8_t pressure, std::uint8_t cable = 0u) noexcept {
    return write_packet(MidiEventPacket::channel_pressure(channel, pressure, cable));
  }

  static bool pitch_bend(std::uint8_t channel, std::uint16_t value_14bit, std::uint8_t cable = 0u) noexcept {
    return write_packet(MidiEventPacket::pitch_bend(channel, value_14bit, cable));
  }
};

}  // namespace rp2040::usb

#endif
