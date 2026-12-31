#ifndef CONSULATE_RP2040_USB_HID_PROTOCOL_HPP
#define CONSULATE_RP2040_USB_HID_PROTOCOL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// Pure C++23 USB HID 1.11 protocol definitions, report builders, and ASCII keystroke mapper.
// Header-only, zero heap allocation, zero TinyUSB dependency (100% host-testable).

namespace rp2040::usb {

enum class HidReportId : std::uint8_t {
  Keyboard = 1u,
  Mouse = 2u,
  Consumer = 3u,
};

struct HidModifier {
  static constexpr std::uint8_t None = 0x00u;
  static constexpr std::uint8_t LeftCtrl = 0x01u;
  static constexpr std::uint8_t LeftShift = 0x02u;
  static constexpr std::uint8_t LeftAlt = 0x04u;
  static constexpr std::uint8_t LeftGui = 0x08u;
  static constexpr std::uint8_t RightCtrl = 0x10u;
  static constexpr std::uint8_t RightShift = 0x20u;
  static constexpr std::uint8_t RightAlt = 0x40u;
  static constexpr std::uint8_t RightGui = 0x80u;
};

// USB HID Keyboard/Keypad Page (0x07) usage IDs.
struct HidKey {
  static constexpr std::uint8_t None = 0x00u;
  static constexpr std::uint8_t A = 0x04u;
  static constexpr std::uint8_t B = 0x05u;
  static constexpr std::uint8_t C = 0x06u;
  static constexpr std::uint8_t D = 0x07u;
  static constexpr std::uint8_t E = 0x08u;
  static constexpr std::uint8_t F = 0x09u;
  static constexpr std::uint8_t G = 0x0au;
  static constexpr std::uint8_t H = 0x0bu;
  static constexpr std::uint8_t I = 0x0cu;
  static constexpr std::uint8_t J = 0x0du;
  static constexpr std::uint8_t K = 0x0eu;
  static constexpr std::uint8_t L = 0x0fu;
  static constexpr std::uint8_t M = 0x10u;
  static constexpr std::uint8_t N = 0x11u;
  static constexpr std::uint8_t O = 0x12u;
  static constexpr std::uint8_t P = 0x13u;
  static constexpr std::uint8_t Q = 0x14u;
  static constexpr std::uint8_t R = 0x15u;
  static constexpr std::uint8_t S = 0x16u;
  static constexpr std::uint8_t T = 0x17u;
  static constexpr std::uint8_t U = 0x18u;
  static constexpr std::uint8_t V = 0x19u;
  static constexpr std::uint8_t W = 0x1au;
  static constexpr std::uint8_t X = 0x1bu;
  static constexpr std::uint8_t Y = 0x1cu;
  static constexpr std::uint8_t Z = 0x1du;
  static constexpr std::uint8_t Num1 = 0x1eu;
  static constexpr std::uint8_t Num2 = 0x1fu;
  static constexpr std::uint8_t Num3 = 0x20u;
  static constexpr std::uint8_t Num4 = 0x21u;
  static constexpr std::uint8_t Num5 = 0x22u;
  static constexpr std::uint8_t Num6 = 0x23u;
  static constexpr std::uint8_t Num7 = 0x24u;
  static constexpr std::uint8_t Num8 = 0x25u;
  static constexpr std::uint8_t Num9 = 0x26u;
  static constexpr std::uint8_t Num0 = 0x27u;
  static constexpr std::uint8_t Enter = 0x28u;
  static constexpr std::uint8_t Escape = 0x29u;
  static constexpr std::uint8_t Backspace = 0x2au;
  static constexpr std::uint8_t Tab = 0x2bu;
  static constexpr std::uint8_t Space = 0x2cu;
  static constexpr std::uint8_t Minus = 0x2du;
  static constexpr std::uint8_t Equal = 0x2eu;
  static constexpr std::uint8_t BracketLeft = 0x2fu;
  static constexpr std::uint8_t BracketRight = 0x30u;
  static constexpr std::uint8_t Backslash = 0x31u;
  static constexpr std::uint8_t Semicolon = 0x33u;
  static constexpr std::uint8_t Apostrophe = 0x34u;
  static constexpr std::uint8_t Grave = 0x35u;
  static constexpr std::uint8_t Comma = 0x36u;
  static constexpr std::uint8_t Period = 0x37u;
  static constexpr std::uint8_t Slash = 0x38u;
  static constexpr std::uint8_t CapsLock = 0x39u;
  static constexpr std::uint8_t F1 = 0x3au;
  static constexpr std::uint8_t F2 = 0x3bu;
  static constexpr std::uint8_t F3 = 0x3cu;
  static constexpr std::uint8_t F4 = 0x3du;
  static constexpr std::uint8_t F5 = 0x3eu;
  static constexpr std::uint8_t F6 = 0x3fu;
  static constexpr std::uint8_t F7 = 0x40u;
  static constexpr std::uint8_t F8 = 0x41u;
  static constexpr std::uint8_t F9 = 0x42u;
  static constexpr std::uint8_t F10 = 0x43u;
  static constexpr std::uint8_t F11 = 0x44u;
  static constexpr std::uint8_t F12 = 0x45u;
  static constexpr std::uint8_t Insert = 0x49u;
  static constexpr std::uint8_t Home = 0x4au;
  static constexpr std::uint8_t PageUp = 0x4bu;
  static constexpr std::uint8_t Delete = 0x4cu;
  static constexpr std::uint8_t End = 0x4du;
  static constexpr std::uint8_t PageDown = 0x4eu;
  static constexpr std::uint8_t ArrowRight = 0x4fu;
  static constexpr std::uint8_t ArrowLeft = 0x50u;
  static constexpr std::uint8_t ArrowDown = 0x51u;
  static constexpr std::uint8_t ArrowUp = 0x52u;
};

struct HidMouseButton {
  static constexpr std::uint8_t None = 0x00u;
  static constexpr std::uint8_t Left = 0x01u;
  static constexpr std::uint8_t Right = 0x02u;
  static constexpr std::uint8_t Middle = 0x04u;
  static constexpr std::uint8_t Backward = 0x08u;
  static constexpr std::uint8_t Forward = 0x10u;
};

// USB HID Consumer Page (0x0C) usage IDs.
struct HidConsumerUsage {
  static constexpr std::uint16_t None = 0x0000u;
  static constexpr std::uint16_t ScanNext = 0x00b5u;
  static constexpr std::uint16_t ScanPrev = 0x00b6u;
  static constexpr std::uint16_t Stop = 0x00b7u;
  static constexpr std::uint16_t PlayPause = 0x00cdu;
  static constexpr std::uint16_t Mute = 0x00e2u;
  static constexpr std::uint16_t VolumeIncrement = 0x00e9u;
  static constexpr std::uint16_t VolumeDecrement = 0x00eau;
};

// Keyboard 1-byte OUTPUT report LED flags.
struct HidLedFlags {
  static constexpr std::uint8_t None = 0x00u;
  static constexpr std::uint8_t NumLock = 0x01u;
  static constexpr std::uint8_t CapsLock = 0x02u;
  static constexpr std::uint8_t ScrollLock = 0x04u;
  static constexpr std::uint8_t Compose = 0x08u;
  static constexpr std::uint8_t Kana = 0x10u;

  [[nodiscard]] static constexpr bool has(std::uint8_t flags, std::uint8_t mask) noexcept {
    return (flags & mask) != 0u;
  }
};

struct HidKeystroke {
  std::uint8_t modifier = HidModifier::None;
  std::uint8_t keycode = HidKey::None;

  constexpr bool operator==(const HidKeystroke&) const noexcept = default;
};

// Keyboard IN report: 8 bytes (6-key rollover), sent behind a report ID, so 9 on the wire. The report descriptor is not
// the boot-protocol one: the interface does not offer the boot protocol.
struct HidKeyboardReport {
  std::uint8_t modifier = HidModifier::None;
  std::uint8_t reserved = 0u;
  std::array<std::uint8_t, 6> keycodes{};

  // Adds `keycode` to the report (idempotent if already present). Returns false if 6 keys are already held
  // or `keycode == HidKey::None`.
  constexpr bool press_key(std::uint8_t keycode) noexcept {
    if (keycode == HidKey::None) {
      return false;
    }
    for (const auto existing : keycodes) {
      if (existing == keycode) {
        return true;
      }
    }
    for (auto& slot : keycodes) {
      if (slot == HidKey::None) {
        slot = keycode;
        return true;
      }
    }
    return false;
  }

  // Releases `keycode` and compacts remaining pressed keycodes to the front.
  constexpr void release_key(std::uint8_t keycode) noexcept {
    if (keycode == HidKey::None) {
      return;
    }
    auto write_idx = std::size_t{0u};
    for (auto read_idx = std::size_t{0u}; read_idx < keycodes.size(); ++read_idx) {
      if (keycodes[read_idx] != keycode && keycodes[read_idx] != HidKey::None) {
        keycodes[write_idx++] = keycodes[read_idx];
      }
    }
    while (write_idx < keycodes.size()) {
      keycodes[write_idx++] = HidKey::None;
    }
  }

  constexpr void clear() noexcept {
    modifier = HidModifier::None;
    reserved = 0u;
    keycodes = {};
  }

  [[nodiscard]] constexpr bool is_pressed(std::uint8_t keycode) const noexcept {
    if (keycode == HidKey::None) {
      return false;
    }
    for (const auto existing : keycodes) {
      if (existing == keycode) {
        return true;
      }
    }
    return false;
  }

  [[nodiscard]] constexpr std::size_t key_count() const noexcept {
    auto count = std::size_t{0u};
    for (const auto existing : keycodes) {
      if (existing != HidKey::None) {
        ++count;
      }
    }
    return count;
  }

  [[nodiscard]] constexpr std::array<std::uint8_t, 8> to_bytes() const noexcept {
    return {modifier, reserved, keycodes[0], keycodes[1], keycodes[2], keycodes[3], keycodes[4], keycodes[5]};
  }
};

// Standard 5-byte relative mouse IN report (buttons, dx, dy, vertical wheel, horizontal pan).
struct HidMouseReport {
  std::uint8_t buttons = HidMouseButton::None;
  std::int8_t dx = 0;
  std::int8_t dy = 0;
  std::int8_t wheel = 0;
  std::int8_t pan = 0;

  [[nodiscard]] constexpr std::array<std::uint8_t, 5> to_bytes() const noexcept {
    return {
        buttons,
        static_cast<std::uint8_t>(dx),
        static_cast<std::uint8_t>(dy),
        static_cast<std::uint8_t>(wheel),
        static_cast<std::uint8_t>(pan),
    };
  }
};

// Standard 2-byte little-endian Consumer Control IN report.
struct HidConsumerReport {
  std::uint16_t usage = HidConsumerUsage::None;

  [[nodiscard]] constexpr std::array<std::uint8_t, 2> to_bytes() const noexcept {
    return {
        static_cast<std::uint8_t>(usage & 0xffu),
        static_cast<std::uint8_t>((usage >> 8u) & 0xffu),
    };
  }
};

// Maps US-ANSI printable ASCII (' '..'~') plus '\b', '\t', '\n', '\r' to a HID {modifier, keycode} pair.
[[nodiscard]] constexpr std::optional<HidKeystroke> ascii_to_hid(char ch) noexcept {
  const auto code = static_cast<unsigned char>(ch);
  if (code >= static_cast<unsigned char>('a') && code <= static_cast<unsigned char>('z')) {
    return HidKeystroke{HidModifier::None, static_cast<std::uint8_t>(HidKey::A + (code - 'a'))};
  }
  if (code >= static_cast<unsigned char>('A') && code <= static_cast<unsigned char>('Z')) {
    return HidKeystroke{HidModifier::LeftShift, static_cast<std::uint8_t>(HidKey::A + (code - 'A'))};
  }
  if (code >= static_cast<unsigned char>('1') && code <= static_cast<unsigned char>('9')) {
    return HidKeystroke{HidModifier::None, static_cast<std::uint8_t>(HidKey::Num1 + (code - '1'))};
  }

  switch (ch) {
    case '0':
      return HidKeystroke{HidModifier::None, HidKey::Num0};
    case '\b':
      return HidKeystroke{HidModifier::None, HidKey::Backspace};
    case '\t':
      return HidKeystroke{HidModifier::None, HidKey::Tab};
    case '\n':
    case '\r':
      return HidKeystroke{HidModifier::None, HidKey::Enter};
    case ' ':
      return HidKeystroke{HidModifier::None, HidKey::Space};
    case '!':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num1};
    case '@':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num2};
    case '#':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num3};
    case '$':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num4};
    case '%':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num5};
    case '^':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num6};
    case '&':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num7};
    case '*':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num8};
    case '(':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num9};
    case ')':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Num0};
    case '-':
      return HidKeystroke{HidModifier::None, HidKey::Minus};
    case '_':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Minus};
    case '=':
      return HidKeystroke{HidModifier::None, HidKey::Equal};
    case '+':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Equal};
    case '[':
      return HidKeystroke{HidModifier::None, HidKey::BracketLeft};
    case '{':
      return HidKeystroke{HidModifier::LeftShift, HidKey::BracketLeft};
    case ']':
      return HidKeystroke{HidModifier::None, HidKey::BracketRight};
    case '}':
      return HidKeystroke{HidModifier::LeftShift, HidKey::BracketRight};
    case '\\':
      return HidKeystroke{HidModifier::None, HidKey::Backslash};
    case '|':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Backslash};
    case ';':
      return HidKeystroke{HidModifier::None, HidKey::Semicolon};
    case ':':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Semicolon};
    case '\'':
      return HidKeystroke{HidModifier::None, HidKey::Apostrophe};
    case '"':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Apostrophe};
    case '`':
      return HidKeystroke{HidModifier::None, HidKey::Grave};
    case '~':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Grave};
    case ',':
      return HidKeystroke{HidModifier::None, HidKey::Comma};
    case '<':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Comma};
    case '.':
      return HidKeystroke{HidModifier::None, HidKey::Period};
    case '>':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Period};
    case '/':
      return HidKeystroke{HidModifier::None, HidKey::Slash};
    case '?':
      return HidKeystroke{HidModifier::LeftShift, HidKey::Slash};
    default:
      return std::nullopt;
  }
}

// What a US-ANSI key other than A..Z and 1..9 types, without and with Shift; '\0' if nothing.
[[nodiscard]] constexpr std::array<char, 2> hid_symbol(std::uint8_t keycode) noexcept {
  switch (keycode) {
    case HidKey::Num0:
      return {'0', ')'};
    case HidKey::Enter:
      return {'\n', '\n'};
    case HidKey::Backspace:
      return {'\b', '\b'};
    case HidKey::Tab:
      return {'\t', '\t'};
    case HidKey::Space:
      return {' ', ' '};
    case HidKey::Minus:
      return {'-', '_'};
    case HidKey::Equal:
      return {'=', '+'};
    case HidKey::BracketLeft:
      return {'[', '{'};
    case HidKey::BracketRight:
      return {']', '}'};
    case HidKey::Backslash:
      return {'\\', '|'};
    case HidKey::Semicolon:
      return {';', ':'};
    case HidKey::Apostrophe:
      return {'\'', '"'};
    case HidKey::Grave:
      return {'`', '~'};
    case HidKey::Comma:
      return {',', '<'};
    case HidKey::Period:
      return {'.', '>'};
    case HidKey::Slash:
      return {'/', '?'};
    default:
      return {'\0', '\0'};
  }
}

// Inverse US-ANSI mapper: converts a HID Keyboard/Keypad Page (0x07) keycode + modifier bitmask
// back to ASCII (' '..'~', '\b', '\t', '\n'), or '\0' for non-printable / special keys.
[[nodiscard]] constexpr char hid_keycode_to_ascii(std::uint8_t keycode, std::uint8_t modifier = 0u) noexcept {
  const auto shifted = (modifier & (HidModifier::LeftShift | HidModifier::RightShift)) != 0u;

  if (keycode >= HidKey::A && keycode <= HidKey::Z) {
    const auto base = shifted ? 'A' : 'a';
    return static_cast<char>(base + (keycode - HidKey::A));
  }

  if (keycode >= HidKey::Num1 && keycode <= HidKey::Num9) {
    constexpr char kShiftedDigits[] = "!@#$%^&*(";
    const auto idx = static_cast<std::size_t>(keycode - HidKey::Num1);
    return shifted ? kShiftedDigits[idx] : static_cast<char>('1' + idx);
  }

  return hid_symbol(keycode)[shifted ? 1u : 0u];
}

}  // namespace rp2040::usb

#endif
