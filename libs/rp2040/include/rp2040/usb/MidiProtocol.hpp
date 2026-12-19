#ifndef CONSULATE_RP2040_USB_MIDI_PROTOCOL_HPP
#define CONSULATE_RP2040_USB_MIDI_PROTOCOL_HPP

#include <array>
#include <concepts>
#include <cstdint>
#include <optional>
#include <type_traits>

// Pure C++23 USB-MIDI 1.0 4-byte Event Packet encoder & validator/decoder.
// Header-only, constexpr, zero heap allocation, zero TinyUSB dependency (100% host-testable).

namespace rp2040::usb {

// USB-MIDI 1.0 Code Index Numbers (CIN), Table 4-1.
enum class MidiCin : std::uint8_t {
  SysCommon2Byte = 0x2u,
  SysCommon3Byte = 0x3u,
  SysExStartOrContinue = 0x4u,
  SysCommon1ByteOrSysExEnd1 = 0x5u,
  SysExEnd2 = 0x6u,
  SysExEnd3 = 0x7u,
  NoteOff = 0x8u,
  NoteOn = 0x9u,
  PolyKeyPress = 0xau,
  ControlChange = 0xbu,
  ProgramChange = 0xcu,
  ChannelPressure = 0xdu,
  PitchBend = 0xeu,
  SingleByte = 0xfu,
};

inline constexpr std::uint16_t kMidiPitchBendCenter = 8192u;
inline constexpr std::uint16_t kMidiPitchBendMax = 16383u;

struct MidiEventPacket {
  std::array<std::uint8_t, 4> bytes{};

  constexpr bool operator==(const MidiEventPacket&) const noexcept = default;

  [[nodiscard]] constexpr std::uint8_t cable() const noexcept { return static_cast<std::uint8_t>(bytes[0] >> 4u); }
  [[nodiscard]] constexpr MidiCin cin() const noexcept { return static_cast<MidiCin>(bytes[0] & 0x0fu); }
  [[nodiscard]] constexpr std::uint8_t status() const noexcept { return bytes[1]; }
  [[nodiscard]] constexpr std::uint8_t data1() const noexcept { return bytes[2]; }
  [[nodiscard]] constexpr std::uint8_t data2() const noexcept { return bytes[3]; }

  [[nodiscard]] static constexpr std::uint8_t make_header(std::uint8_t cable, MidiCin cin) noexcept {
    return static_cast<std::uint8_t>(((cable & 0x0fu) << 4u) | (static_cast<std::uint8_t>(cin) & 0x0fu));
  }

  [[nodiscard]] static constexpr MidiEventPacket note_on(std::uint8_t channel, std::uint8_t note, std::uint8_t velocity,
                                                         std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::NoteOn);
    const auto status_byte = static_cast<std::uint8_t>(0x90u | (channel & 0x0fu));
    return MidiEventPacket{
        {header, status_byte, static_cast<std::uint8_t>(note & 0x7fu), static_cast<std::uint8_t>(velocity & 0x7fu)}};
  }

  [[nodiscard]] static constexpr MidiEventPacket note_off(std::uint8_t channel, std::uint8_t note,
                                                          std::uint8_t velocity = 0u,
                                                          std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::NoteOff);
    const auto status_byte = static_cast<std::uint8_t>(0x80u | (channel & 0x0fu));
    return MidiEventPacket{
        {header, status_byte, static_cast<std::uint8_t>(note & 0x7fu), static_cast<std::uint8_t>(velocity & 0x7fu)}};
  }

  [[nodiscard]] static constexpr MidiEventPacket poly_key_press(std::uint8_t channel, std::uint8_t note,
                                                                std::uint8_t pressure,
                                                                std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::PolyKeyPress);
    const auto status_byte = static_cast<std::uint8_t>(0xa0u | (channel & 0x0fu));
    return MidiEventPacket{
        {header, status_byte, static_cast<std::uint8_t>(note & 0x7fu), static_cast<std::uint8_t>(pressure & 0x7fu)}};
  }

  [[nodiscard]] static constexpr MidiEventPacket control_change(std::uint8_t channel, std::uint8_t controller,
                                                                std::uint8_t value, std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::ControlChange);
    const auto status_byte = static_cast<std::uint8_t>(0xb0u | (channel & 0x0fu));
    return MidiEventPacket{
        {header, status_byte, static_cast<std::uint8_t>(controller & 0x7fu), static_cast<std::uint8_t>(value & 0x7fu)}};
  }

  [[nodiscard]] static constexpr MidiEventPacket program_change(std::uint8_t channel, std::uint8_t program,
                                                                std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::ProgramChange);
    const auto status_byte = static_cast<std::uint8_t>(0xc0u | (channel & 0x0fu));
    return MidiEventPacket{{header, status_byte, static_cast<std::uint8_t>(program & 0x7fu), 0u}};
  }

  [[nodiscard]] static constexpr MidiEventPacket channel_pressure(std::uint8_t channel, std::uint8_t pressure,
                                                                  std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::ChannelPressure);
    const auto status_byte = static_cast<std::uint8_t>(0xd0u | (channel & 0x0fu));
    return MidiEventPacket{{header, status_byte, static_cast<std::uint8_t>(pressure & 0x7fu), 0u}};
  }

  [[nodiscard]] static constexpr MidiEventPacket pitch_bend(std::uint8_t channel, std::uint16_t value_14bit,
                                                            std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::PitchBend);
    const auto status_byte = static_cast<std::uint8_t>(0xe0u | (channel & 0x0fu));
    const auto lsb = static_cast<std::uint8_t>(value_14bit & 0x7fu);
    const auto msb = static_cast<std::uint8_t>((value_14bit >> 7u) & 0x7fu);
    return MidiEventPacket{{header, status_byte, lsb, msb}};
  }

  [[nodiscard]] static constexpr MidiEventPacket mtc_quarter_frame(std::uint8_t time_code,
                                                                   std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::SysCommon2Byte);
    return MidiEventPacket{{header, 0xf1u, static_cast<std::uint8_t>(time_code & 0x7fu), 0u}};
  }

  [[nodiscard]] static constexpr MidiEventPacket song_select(std::uint8_t song, std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::SysCommon2Byte);
    return MidiEventPacket{{header, 0xf3u, static_cast<std::uint8_t>(song & 0x7fu), 0u}};
  }

  [[nodiscard]] static constexpr MidiEventPacket song_position(std::uint16_t beats_14bit,
                                                               std::uint8_t cable = 0u) noexcept {
    const auto header = make_header(cable, MidiCin::SysCommon3Byte);
    const auto lsb = static_cast<std::uint8_t>(beats_14bit & 0x7fu);
    const auto msb = static_cast<std::uint8_t>((beats_14bit >> 7u) & 0x7fu);
    return MidiEventPacket{{header, 0xf2u, lsb, msb}};
  }
};

struct DecodedMidiMessage {
  std::uint8_t cable = 0u;
  MidiCin cin = MidiCin::NoteOff;
  std::uint8_t channel = 0u;
  std::uint8_t status = 0u;
  std::uint8_t data1 = 0u;
  std::uint8_t data2 = 0u;

  constexpr bool operator==(const DecodedMidiMessage&) const noexcept = default;

  [[nodiscard]] constexpr std::uint16_t pitch_bend_value() const noexcept {
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(data1 & 0x7fu) |
                                      (static_cast<std::uint16_t>(data2 & 0x7fu) << 7u));
  }
};

// Validates and decodes a 4-byte USB-MIDI 1.0 Event Packet.
// Rejects malformed packets (reserved CIN, CIN/status mismatch, data byte MSB >= 0x80).
[[nodiscard]] constexpr std::optional<DecodedMidiMessage> decode_midi_packet(std::array<std::uint8_t, 4> pkt) noexcept {
  const auto cable = static_cast<std::uint8_t>(pkt[0] >> 4u);
  const auto cin_raw = static_cast<std::uint8_t>(pkt[0] & 0x0fu);
  const auto status = pkt[1];
  const auto data1 = pkt[2];
  const auto data2 = pkt[3];

  switch (cin_raw) {
    case static_cast<std::uint8_t>(MidiCin::SysCommon2Byte): {
      const auto valid_status = (status == 0xf1u) || (status == 0xf3u);
      if (!valid_status || (data1 & 0x80u) != 0u || data2 != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SysCommon2Byte,
          .channel = 0u,
          .status = status,
          .data1 = data1,
          .data2 = 0u,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::SysCommon3Byte): {
      if (status != 0xf2u || (data1 & 0x80u) != 0u || (data2 & 0x80u) != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SysCommon3Byte,
          .channel = 0u,
          .status = status,
          .data1 = data1,
          .data2 = data2,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::NoteOff):
    case static_cast<std::uint8_t>(MidiCin::NoteOn):
    case static_cast<std::uint8_t>(MidiCin::PolyKeyPress):
    case static_cast<std::uint8_t>(MidiCin::ControlChange):
    case static_cast<std::uint8_t>(MidiCin::PitchBend): {
      if ((status >> 4u) != cin_raw || (data1 & 0x80u) != 0u || (data2 & 0x80u) != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = static_cast<MidiCin>(cin_raw),
          .channel = static_cast<std::uint8_t>(status & 0x0fu),
          .status = status,
          .data1 = data1,
          .data2 = data2,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::ProgramChange):
    case static_cast<std::uint8_t>(MidiCin::ChannelPressure): {
      if ((status >> 4u) != cin_raw || (data1 & 0x80u) != 0u || data2 != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = static_cast<MidiCin>(cin_raw),
          .channel = static_cast<std::uint8_t>(status & 0x0fu),
          .status = status,
          .data1 = data1,
          .data2 = 0u,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::SingleByte): {
      if (data1 != 0u || data2 != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SingleByte,
          .channel = 0u,
          .status = status,
          .data1 = 0u,
          .data2 = 0u,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::SysExStartOrContinue): {
      const auto first_ok = (status == 0xf0u) || ((status & 0x80u) == 0u);
      if (!first_ok || (data1 & 0x80u) != 0u || (data2 & 0x80u) != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SysExStartOrContinue,
          .channel = 0u,
          .status = status,
          .data1 = data1,
          .data2 = data2,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::SysCommon1ByteOrSysExEnd1): {
      if ((status != 0xf6u && status != 0xf7u) || data1 != 0u || data2 != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SysCommon1ByteOrSysExEnd1,
          .channel = 0u,
          .status = status,
          .data1 = 0u,
          .data2 = 0u,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::SysExEnd2): {
      const auto first_ok = (status == 0xf0u) || ((status & 0x80u) == 0u);
      if (!first_ok || data1 != 0xf7u || data2 != 0u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SysExEnd2,
          .channel = 0u,
          .status = status,
          .data1 = data1,
          .data2 = 0u,
      };
    }

    case static_cast<std::uint8_t>(MidiCin::SysExEnd3): {
      const auto first_ok = (status == 0xf0u) || ((status & 0x80u) == 0u);
      if (!first_ok || (data1 & 0x80u) != 0u || data2 != 0xf7u) {
        return std::nullopt;
      }
      return DecodedMidiMessage{
          .cable = cable,
          .cin = MidiCin::SysExEnd3,
          .channel = 0u,
          .status = status,
          .data1 = data1,
          .data2 = data2,
      };
    }

    default:
      return std::nullopt;
  }
}

template <typename Packet>
  requires std::same_as<std::remove_cvref_t<Packet>, MidiEventPacket>
[[nodiscard]] constexpr std::optional<DecodedMidiMessage> decode_midi_packet(const Packet& pkt) noexcept {
  return decode_midi_packet(pkt.bytes);
}

}  // namespace rp2040::usb

#endif
