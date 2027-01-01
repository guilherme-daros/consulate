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

namespace detail {

[[nodiscard]] constexpr bool is_midi_data(std::uint8_t byte) noexcept { return (byte & 0x80u) == 0u; }

[[nodiscard]] constexpr bool has_no_midi_data(std::uint8_t data1, std::uint8_t data2) noexcept {
  return data1 == 0u && data2 == 0u;
}

[[nodiscard]] constexpr bool has_one_midi_data(std::uint8_t data1, std::uint8_t data2) noexcept {
  return is_midi_data(data1) && data2 == 0u;
}

[[nodiscard]] constexpr bool has_two_midi_data(std::uint8_t data1, std::uint8_t data2) noexcept {
  return is_midi_data(data1) && is_midi_data(data2);
}

// True for the messages that belong to one channel.
[[nodiscard]] constexpr bool is_midi_channel_cin(MidiCin cin) noexcept {
  return cin >= MidiCin::NoteOff && cin <= MidiCin::PitchBend;
}

[[nodiscard]] constexpr bool is_well_formed_midi_channel(MidiCin cin, std::uint8_t status, std::uint8_t data1,
                                                         std::uint8_t data2) noexcept {
  if ((status >> 4u) != static_cast<std::uint8_t>(cin)) {
    return false;
  }
  if (cin == MidiCin::ProgramChange || cin == MidiCin::ChannelPressure) {
    return has_one_midi_data(data1, data2);
  }
  return has_two_midi_data(data1, data2);
}

[[nodiscard]] constexpr bool is_well_formed_midi_system(MidiCin cin, std::uint8_t status, std::uint8_t data1,
                                                        std::uint8_t data2) noexcept {
  switch (cin) {
    case MidiCin::SysCommon2Byte:
      return (status == 0xf1u || status == 0xf3u) && has_one_midi_data(data1, data2);
    case MidiCin::SysCommon1ByteOrSysExEnd1:
      return (status == 0xf6u || status == 0xf7u) && has_no_midi_data(data1, data2);
    default:
      return false;
  }
}

// The first byte of a SysEx message, or one of those after it.
[[nodiscard]] constexpr bool is_in_midi_sysex(std::uint8_t byte) noexcept {
  return byte == 0xf0u || is_midi_data(byte);
}

[[nodiscard]] constexpr bool is_well_formed_midi_sysex(MidiCin cin, std::uint8_t first, std::uint8_t data1,
                                                       std::uint8_t data2) noexcept {
  if (!is_in_midi_sysex(first)) {
    return false;
  }
  switch (cin) {
    case MidiCin::SysExStartOrContinue:
      return has_two_midi_data(data1, data2);
    case MidiCin::SysExEnd2:
      return data1 == 0xf7u && data2 == 0u;
    case MidiCin::SysExEnd3:
      return is_midi_data(data1) && data2 == 0xf7u;
    default:
      return false;
  }
}

}  // namespace detail

// True if the bytes after the header are what its Code Index Number announces.
[[nodiscard]] constexpr bool is_well_formed_midi(std::uint8_t cin, std::uint8_t status, std::uint8_t data1,
                                                 std::uint8_t data2) noexcept {
  const auto code = static_cast<MidiCin>(cin);
  if (detail::is_midi_channel_cin(code)) {
    return detail::is_well_formed_midi_channel(code, status, data1, data2);
  }
  switch (code) {
    case MidiCin::SysCommon2Byte:
    case MidiCin::SysCommon1ByteOrSysExEnd1:
      return detail::is_well_formed_midi_system(code, status, data1, data2);
    case MidiCin::SysCommon3Byte:
      return status == 0xf2u && detail::has_two_midi_data(data1, data2);
    case MidiCin::SingleByte:
      return detail::has_no_midi_data(data1, data2);
    default:
      return detail::is_well_formed_midi_sysex(code, status, data1, data2);
  }
}

// Validates and decodes a 4-byte USB-MIDI 1.0 Event Packet.
// Rejects malformed packets (reserved CIN, CIN/status mismatch, data byte MSB >= 0x80).
[[nodiscard]] constexpr std::optional<DecodedMidiMessage> decode_midi_packet(std::array<std::uint8_t, 4> pkt) noexcept {
  const auto cin = static_cast<std::uint8_t>(pkt[0] & 0x0fu);
  if (!is_well_formed_midi(cin, pkt[1], pkt[2], pkt[3])) {
    return std::nullopt;
  }
  const auto has_channel = detail::is_midi_channel_cin(static_cast<MidiCin>(cin));
  return DecodedMidiMessage{
      .cable = static_cast<std::uint8_t>(pkt[0] >> 4u),
      .cin = static_cast<MidiCin>(cin),
      .channel = has_channel ? static_cast<std::uint8_t>(pkt[1] & 0x0fu) : std::uint8_t{0u},
      .status = pkt[1],
      .data1 = pkt[2],
      .data2 = pkt[3],
  };
}

template <typename Packet>
  requires std::same_as<std::remove_cvref_t<Packet>, MidiEventPacket>
[[nodiscard]] constexpr std::optional<DecodedMidiMessage> decode_midi_packet(const Packet& pkt) noexcept {
  return decode_midi_packet(pkt.bytes);
}

}  // namespace rp2040::usb

#endif
