#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

#include "rp2040/usb/HidProtocol.hpp"
#include "rp2040/usb/MidiProtocol.hpp"
#include "rp2040/usb/MscRamDisk.hpp"
#include "rp2040/usb/SerialNumber.hpp"

namespace {

using namespace rp2040::usb;

[[nodiscard]] std::uint16_t read_le16(const std::uint8_t* ptr) noexcept {
  return static_cast<std::uint16_t>(static_cast<std::uint16_t>(ptr[0]) | (static_cast<std::uint16_t>(ptr[1]) << 8u));
}

[[nodiscard]] std::uint32_t read_le32(const std::uint8_t* ptr) noexcept {
  return static_cast<std::uint32_t>(ptr[0]) | (static_cast<std::uint32_t>(ptr[1]) << 8u) |
         (static_cast<std::uint32_t>(ptr[2]) << 16u) | (static_cast<std::uint32_t>(ptr[3]) << 24u);
}

[[nodiscard]] std::uint16_t read_fat12_entry(const std::uint8_t* fat, std::uint16_t cluster) noexcept {
  const auto offset = static_cast<std::size_t>(cluster) + (static_cast<std::size_t>(cluster) / 2u);
  const auto pair = read_le16(fat + offset);
  if ((cluster & 1u) == 0u) {
    return static_cast<std::uint16_t>(pair & 0x0fffu);
  }
  return static_cast<std::uint16_t>((pair >> 4u) & 0x0fffu);
}

// --- HID Protocol Tests ---

TEST(UsbHidProtocolTest, KeyboardSixKeyRolloverDedupReleaseAndClear) {
  auto report = HidKeyboardReport{};
  report.modifier = HidModifier::LeftCtrl | HidModifier::LeftShift;

  EXPECT_FALSE(report.press_key(HidKey::None));
  EXPECT_EQ(report.key_count(), 0u);

  EXPECT_TRUE(report.press_key(HidKey::A));
  EXPECT_TRUE(report.press_key(HidKey::B));
  EXPECT_TRUE(report.press_key(HidKey::C));
  // Duplicate press is idempotent and does not consume a new slot.
  EXPECT_TRUE(report.press_key(HidKey::B));
  EXPECT_EQ(report.key_count(), 3u);

  EXPECT_TRUE(report.press_key(HidKey::D));
  EXPECT_TRUE(report.press_key(HidKey::E));
  EXPECT_TRUE(report.press_key(HidKey::F));
  EXPECT_EQ(report.key_count(), 6u);

  // 7th simultaneous key is rejected without disturbing held keys.
  EXPECT_FALSE(report.press_key(HidKey::G));
  EXPECT_FALSE(report.is_pressed(HidKey::G));
  EXPECT_TRUE(report.is_pressed(HidKey::F));

  const auto bytes = report.to_bytes();
  EXPECT_EQ(bytes[0], static_cast<std::uint8_t>(HidModifier::LeftCtrl | HidModifier::LeftShift));
  EXPECT_EQ(bytes[1], 0u);
  EXPECT_EQ(bytes[2], HidKey::A);
  EXPECT_EQ(bytes[3], HidKey::B);
  EXPECT_EQ(bytes[4], HidKey::C);
  EXPECT_EQ(bytes[5], HidKey::D);
  EXPECT_EQ(bytes[6], HidKey::E);
  EXPECT_EQ(bytes[7], HidKey::F);

  // Releasing a middle key compacts remaining keycodes left and zeroes the tail.
  report.release_key(HidKey::C);
  EXPECT_EQ(report.key_count(), 5u);
  EXPECT_FALSE(report.is_pressed(HidKey::C));
  EXPECT_EQ(report.keycodes, (std::array<std::uint8_t, 6>{HidKey::A, HidKey::B, HidKey::D, HidKey::E, HidKey::F, 0u}));

  // Now a 6th key fits again.
  EXPECT_TRUE(report.press_key(HidKey::G));
  EXPECT_EQ(report.keycodes[5], HidKey::G);

  report.clear();
  EXPECT_EQ(report.modifier, HidModifier::None);
  EXPECT_EQ(report.key_count(), 0u);
  EXPECT_EQ(report.to_bytes(), (std::array<std::uint8_t, 8>{}));
}

TEST(UsbHidProtocolTest, AsciiToHidCoversPrintableWhitespaceAndRejectsInvalid) {
  for (auto ch = 'a'; ch <= 'z'; ++ch) {
    const auto stroke = ascii_to_hid(ch);
    ASSERT_TRUE(stroke.has_value());
    EXPECT_EQ(stroke->modifier, HidModifier::None);
    EXPECT_EQ(stroke->keycode, static_cast<std::uint8_t>(HidKey::A + (ch - 'a')));
  }

  for (auto ch = 'A'; ch <= 'Z'; ++ch) {
    const auto stroke = ascii_to_hid(ch);
    ASSERT_TRUE(stroke.has_value());
    EXPECT_EQ(stroke->modifier, HidModifier::LeftShift);
    EXPECT_EQ(stroke->keycode, static_cast<std::uint8_t>(HidKey::A + (ch - 'A')));
  }

  for (auto ch = '1'; ch <= '9'; ++ch) {
    const auto stroke = ascii_to_hid(ch);
    ASSERT_TRUE(stroke.has_value());
    EXPECT_EQ(stroke->modifier, HidModifier::None);
    EXPECT_EQ(stroke->keycode, static_cast<std::uint8_t>(HidKey::Num1 + (ch - '1')));
  }
  EXPECT_EQ(ascii_to_hid('0'), (HidKeystroke{HidModifier::None, HidKey::Num0}));

  // All printable ASCII 0x20..0x7E must map to a valid keystroke.
  for (auto code = 0x20; code <= 0x7e; ++code) {
    const auto stroke = ascii_to_hid(static_cast<char>(code));
    EXPECT_TRUE(stroke.has_value()) << "Unmapped printable ASCII code " << code;
  }

  // Spot-check shifted symbols and whitespace.
  EXPECT_EQ(ascii_to_hid('!'), (HidKeystroke{HidModifier::LeftShift, HidKey::Num1}));
  EXPECT_EQ(ascii_to_hid('@'), (HidKeystroke{HidModifier::LeftShift, HidKey::Num2}));
  EXPECT_EQ(ascii_to_hid('_'), (HidKeystroke{HidModifier::LeftShift, HidKey::Minus}));
  EXPECT_EQ(ascii_to_hid('+'), (HidKeystroke{HidModifier::LeftShift, HidKey::Equal}));
  EXPECT_EQ(ascii_to_hid('?'), (HidKeystroke{HidModifier::LeftShift, HidKey::Slash}));
  EXPECT_EQ(ascii_to_hid('~'), (HidKeystroke{HidModifier::LeftShift, HidKey::Grave}));
  EXPECT_EQ(ascii_to_hid(' '), (HidKeystroke{HidModifier::None, HidKey::Space}));
  EXPECT_EQ(ascii_to_hid('\n'), (HidKeystroke{HidModifier::None, HidKey::Enter}));
  EXPECT_EQ(ascii_to_hid('\r'), (HidKeystroke{HidModifier::None, HidKey::Enter}));
  EXPECT_EQ(ascii_to_hid('\t'), (HidKeystroke{HidModifier::None, HidKey::Tab}));
  EXPECT_EQ(ascii_to_hid('\b'), (HidKeystroke{HidModifier::None, HidKey::Backspace}));

  // Non-ASCII and unsupported control characters are rejected.
  EXPECT_FALSE(ascii_to_hid('\0').has_value());
  EXPECT_FALSE(ascii_to_hid('\x1b').has_value());
  EXPECT_FALSE(ascii_to_hid('\x7f').has_value());
  EXPECT_FALSE(ascii_to_hid(static_cast<char>(0x80u)).has_value());
  EXPECT_FALSE(ascii_to_hid(static_cast<char>(0xffu)).has_value());
}

TEST(UsbHidProtocolTest, MouseConsumerAndLedFlagsSerialization) {
  const auto mouse = HidMouseReport{
      .buttons = HidMouseButton::Left | HidMouseButton::Forward,
      .dx = -127,
      .dy = 42,
      .wheel = -1,
      .pan = 5,
  };
  const auto mouse_bytes = mouse.to_bytes();
  EXPECT_EQ(mouse_bytes[0], static_cast<std::uint8_t>(0x11u));
  EXPECT_EQ(mouse_bytes[1], static_cast<std::uint8_t>(0x81u));
  EXPECT_EQ(mouse_bytes[2], static_cast<std::uint8_t>(42u));
  EXPECT_EQ(mouse_bytes[3], static_cast<std::uint8_t>(0xffu));
  EXPECT_EQ(mouse_bytes[4], static_cast<std::uint8_t>(5u));

  const auto consumer = HidConsumerReport{.usage = HidConsumerUsage::PlayPause};
  EXPECT_EQ(consumer.to_bytes(), (std::array<std::uint8_t, 2>{0xcdu, 0x00u}));

  const auto consumer_hi = HidConsumerReport{.usage = 0x03ffu};
  EXPECT_EQ(consumer_hi.to_bytes(), (std::array<std::uint8_t, 2>{0xffu, 0x03u}));

  const auto leds = static_cast<std::uint8_t>(HidLedFlags::CapsLock | HidLedFlags::ScrollLock);
  EXPECT_FALSE(HidLedFlags::has(leds, HidLedFlags::NumLock));
  EXPECT_TRUE(HidLedFlags::has(leds, HidLedFlags::CapsLock));
  EXPECT_TRUE(HidLedFlags::has(leds, HidLedFlags::ScrollLock));
  EXPECT_FALSE(HidLedFlags::has(leds, HidLedFlags::Compose));
  EXPECT_FALSE(HidLedFlags::has(leds, HidLedFlags::Kana));
}

// --- MSC RAM Disk Tests ---

TEST(UsbMscRamDiskTest, FormatFat12SingleClusterBootSectorFatRootAndData) {
  auto disk = MscRamDisk<64u, 512u>{};
  constexpr auto kReadme = std::string_view{"Hello FAT12!\r\n"};
  disk.format_fat12("CONSULATE", "README  TXT", kReadme);

  const auto raw = disk.raw_storage();
  const auto* boot = raw.data();

  // Boot Sector / BPB validation.
  EXPECT_EQ(boot[0], 0xebu);
  EXPECT_EQ(boot[1], 0x3cu);
  EXPECT_EQ(boot[2], 0x90u);
  EXPECT_EQ(std::memcmp(boot + 3u, "MSWIN4.1", 8u), 0);
  EXPECT_EQ(read_le16(boot + 11u), 512u);
  EXPECT_EQ(boot[13], 1u);
  EXPECT_EQ(read_le16(boot + 14u), 1u);
  EXPECT_EQ(boot[16], 1u);
  EXPECT_EQ(read_le16(boot + 17u), 16u);
  EXPECT_EQ(read_le16(boot + 19u), 64u);
  EXPECT_EQ(boot[21], 0xf8u);
  EXPECT_EQ(read_le16(boot + 22u), 1u);
  EXPECT_EQ(boot[38], 0x29u);
  EXPECT_EQ(std::memcmp(boot + 43u, "CONSULATE  ", 11u), 0);
  EXPECT_EQ(std::memcmp(boot + 54u, "FAT12   ", 8u), 0);
  EXPECT_EQ(boot[510], 0x55u);
  EXPECT_EQ(boot[511], 0xaau);

  // FAT12 table (sector 1).
  const auto* fat = raw.data() + 512u;
  EXPECT_EQ(fat[0], 0xf8u);
  EXPECT_EQ(fat[1], 0xffu);
  EXPECT_EQ(fat[2], 0xffu);
  EXPECT_EQ(read_fat12_entry(fat, 0u), 0x0ff8u);
  EXPECT_EQ(read_fat12_entry(fat, 1u), 0x0fffu);
  EXPECT_EQ(read_fat12_entry(fat, 2u), 0x0fffu);
  EXPECT_EQ(read_fat12_entry(fat, 3u), 0x0000u);

  // Root directory (sector 2).
  const auto* root = raw.data() + 2u * 512u;
  EXPECT_EQ(std::memcmp(root, "CONSULATE  ", 11u), 0);
  EXPECT_EQ(root[11], 0x08u);
  EXPECT_EQ(read_le16(root + 24u), 0x5c21u);  // Valid FAT date 2026-01-01.

  const auto* readme_entry = root + 32u;
  EXPECT_EQ(std::memcmp(readme_entry, "README  TXT", 11u), 0);
  EXPECT_EQ(readme_entry[11], 0x20u);
  EXPECT_EQ(read_le16(readme_entry + 16u), 0x5c21u);
  EXPECT_EQ(read_le16(readme_entry + 18u), 0x5c21u);
  EXPECT_EQ(read_le16(readme_entry + 24u), 0x5c21u);
  EXPECT_EQ(read_le16(readme_entry + 26u), 2u);
  EXPECT_EQ(read_le32(readme_entry + 28u), kReadme.size());

  // Data cluster 2 (sector 3).
  const auto* data = raw.data() + 3u * 512u;
  EXPECT_EQ(std::memcmp(data, kReadme.data(), kReadme.size()), 0);
}

TEST(UsbMscRamDiskTest, FormatFat12MultiClusterEvenAndOddFatPacking) {
  auto disk = MscRamDisk<64u, 512u>{};
  // 1300 bytes spans 3 clusters (clusters 2 -> 3 -> 4 -> 0xFFF), exercising both even and odd 12-bit entries.
  auto payload = std::string(1300u, '\0');
  for (auto i = std::size_t{0u}; i < payload.size(); ++i) {
    payload[i] = static_cast<char>('A' + (i % 26u));
  }
  disk.format_fat12("MULTI", "BIGFILE TXT", payload);

  const auto raw = disk.raw_storage();
  const auto* fat = raw.data() + 512u;
  EXPECT_EQ(read_fat12_entry(fat, 2u), 3u);
  EXPECT_EQ(read_fat12_entry(fat, 3u), 4u);
  EXPECT_EQ(read_fat12_entry(fat, 4u), 0x0fffu);
  EXPECT_EQ(read_fat12_entry(fat, 5u), 0x0000u);

  const auto* entry = raw.data() + 2u * 512u + 32u;
  EXPECT_EQ(read_le16(entry + 26u), 2u);
  EXPECT_EQ(read_le32(entry + 28u), 1300u);

  // Read back across clusters 2, 3, 4 (sectors 3, 4, 5) via read10.
  auto readback = std::array<std::uint8_t, 1300>{};
  EXPECT_EQ(disk.read10(3u, 0u, readback), 1300);
  EXPECT_EQ(std::memcmp(readback.data(), payload.data(), payload.size()), 0);

  // Empty file assigns starting cluster 0 and leaves cluster 2 free.
  disk.format_fat12("EMPTY", "EMPTY   TXT", "");
  const auto* empty_entry = disk.raw_storage().data() + 2u * 512u + 32u;
  EXPECT_EQ(read_le16(empty_entry + 26u), 0u);
  EXPECT_EQ(read_le32(empty_entry + 28u), 0u);
  EXPECT_EQ(read_fat12_entry(disk.raw_storage().data() + 512u, 2u), 0u);
}

TEST(UsbMscRamDiskTest, FormatFat12EmptyVolumeLabelTwoFatSectorsOversizedTruncationAndReformat) {
  // 1. Empty volume label writes "NO NAME    " in BPB and places README at root entry 0.
  auto small_disk = MscRamDisk<64u, 512u>{};
  small_disk.format_fat12("", "README  TXT", "abc");
  const auto* small_boot = small_disk.raw_storage().data();
  EXPECT_EQ(std::memcmp(small_boot + 43u, "NO NAME    ", 11u), 0);
  const auto* small_root = small_disk.raw_storage().data() + 2u * 512u;
  EXPECT_EQ(std::memcmp(small_root, "README  TXT", 11u), 0);
  EXPECT_EQ(small_root[11], 0x20u);
  EXPECT_EQ(read_le32(small_root + 28u), 3u);
  EXPECT_EQ(small_root[32], 0x00u);  // No second entry.

  // 2. Oversized README exceeding disk capacity is safely truncated to exact capacity with EOF in last cluster.
  constexpr auto kSmallCapacity = MscRamDisk<64u, 512u>::kDataClusterCount * 512u;
  const auto oversized = std::string(kSmallCapacity + 2048u, 'Z');
  small_disk.format_fat12("FULL", "BIG     BIN", oversized);
  const auto* full_entry = small_disk.raw_storage().data() + 2u * 512u + 32u;
  EXPECT_EQ(read_le32(full_entry + 28u), kSmallCapacity);
  const auto* full_fat = small_disk.raw_storage().data() + 512u;
  const auto last_cluster = static_cast<std::uint16_t>(2u + MscRamDisk<64u, 512u>::kDataClusterCount - 1u);
  EXPECT_EQ(read_fat12_entry(full_fat, static_cast<std::uint16_t>(last_cluster - 1u)), last_cluster);
  EXPECT_EQ(read_fat12_entry(full_fat, last_cluster), 0x0fffu);

  // 3. Re-formatting with a smaller file clears stale FAT entries and data sectors.
  small_disk.format_fat12("CLEAN", "README  TXT", "tiny");
  const auto* clean_fat = small_disk.raw_storage().data() + 512u;
  EXPECT_EQ(read_fat12_entry(clean_fat, 2u), 0x0fffu);
  EXPECT_EQ(read_fat12_entry(clean_fat, 3u), 0x0000u);
  EXPECT_EQ(read_fat12_entry(clean_fat, last_cluster), 0x0000u);
  EXPECT_EQ(small_disk.raw_storage()[4u * 512u], 0u);

  // 4. BlockCount > 342 (400 blocks) uses 2 FAT sectors and valid cluster chains spanning past sector 1.
  using BigDisk = MscRamDisk<400u, 512u>;
  auto big_disk = BigDisk{};
  EXPECT_EQ(BigDisk::kFatSectors, 2u);
  EXPECT_EQ(BigDisk::kRootDirStartSector, 3u);
  EXPECT_EQ(BigDisk::kDataStartSector, 4u);
  const auto big_payload = std::string(350u * 512u, 'Q');
  big_disk.format_fat12("BIGDISK", "LARGE   DAT", big_payload);
  const auto* big_boot = big_disk.raw_storage().data();
  EXPECT_EQ(read_le16(big_boot + 19u), 400u);
  EXPECT_EQ(read_le16(big_boot + 22u), 2u);
  const auto* big_fat = big_disk.raw_storage().data() + 512u;
  // Cluster 341..351 live in the second FAT sector!
  EXPECT_EQ(read_fat12_entry(big_fat, 340u), 341u);
  EXPECT_EQ(read_fat12_entry(big_fat, 341u), 342u);
  EXPECT_EQ(read_fat12_entry(big_fat, 350u), 351u);
  EXPECT_EQ(read_fat12_entry(big_fat, 351u), 0x0fffu);
  EXPECT_EQ(read_fat12_entry(big_fat, 352u), 0x0000u);
}

TEST(UsbMscRamDiskTest, ReadWriteSubBlockCrossBlockBoundsReadOnlyAndReady) {
  auto disk = MscRamDisk<64u, 512u>{};
  disk.format_fat12();

  // Write 20 bytes crossing the boundary between LBA 10 and LBA 11.
  auto pattern = std::array<std::uint8_t, 20>{};
  for (auto i = std::size_t{0u}; i < pattern.size(); ++i) {
    pattern[i] = static_cast<std::uint8_t>(0xa0u + i);
  }
  EXPECT_EQ(disk.write10(10u, 502u, pattern), 20);
  EXPECT_EQ(disk.write_count(), 1u);

  auto out = std::array<std::uint8_t, 20>{};
  EXPECT_EQ(disk.read10(10u, 502u, out), 20);
  EXPECT_EQ(disk.read_count(), 1u);
  EXPECT_EQ(out, pattern);

  // Verify the second half landed at LBA 11, offset 0.
  auto tail = std::array<std::uint8_t, 10>{};
  EXPECT_EQ(disk.read10(11u, 0u, tail), 10);
  EXPECT_EQ(std::memcmp(tail.data(), pattern.data() + 10u, 10u), 0);

  // Out-of-bounds and uint32_t overflow checks.
  auto buf = std::array<std::uint8_t, 64>{};
  EXPECT_EQ(disk.read10(64u, 0u, buf), -1);
  EXPECT_EQ(disk.write10(64u, 0u, buf), -1);
  EXPECT_EQ(disk.read10(63u, 480u, buf), -1);
  EXPECT_EQ(disk.write10(63u, 480u, buf), -1);
  EXPECT_EQ(disk.read10(std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max(), buf), -1);
  EXPECT_EQ(disk.write10(std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max(), buf),
            -1);
  EXPECT_EQ(disk.read10(0u, 64u * 512u, buf), -1);

  // Read-only mode rejects writes without mutating storage, while allowing reads.
  disk.set_read_only(true);
  EXPECT_TRUE(disk.is_read_only());
  const auto writes_before = disk.write_count();
  auto ones = std::array<std::uint8_t, 10>{};
  ones.fill(0xffu);
  EXPECT_EQ(disk.write10(11u, 0u, ones), -1);
  EXPECT_EQ(disk.write_count(), writes_before);
  EXPECT_EQ(disk.read10(11u, 0u, tail), 10);
  EXPECT_EQ(std::memcmp(tail.data(), pattern.data() + 10u, 10u), 0);
  disk.set_read_only(false);

  // Ejected (not ready) rejects both reads and writes until re-inserted.
  disk.set_ready(false);
  EXPECT_FALSE(disk.is_ready());
  EXPECT_EQ(disk.read10(0u, 0u, buf), -1);
  EXPECT_EQ(disk.write10(11u, 0u, ones), -1);
  disk.set_ready(true);
  EXPECT_EQ(disk.read10(0u, 0u, buf), 64);
}

// --- USB-MIDI 1.0 Protocol Tests ---

TEST(UsbMidiProtocolTest, EncodeAndDecodeAllChannelVoiceMessages) {
  // NoteOn (cable 3, ch 5, note 60, vel 100).
  const auto note_on = MidiEventPacket::note_on(5u, 60u, 100u, 3u);
  EXPECT_EQ(note_on.bytes, (std::array<std::uint8_t, 4>{0x39u, 0x95u, 60u, 100u}));
  const auto dec_on = decode_midi_packet(note_on);
  ASSERT_TRUE(dec_on.has_value());
  EXPECT_EQ(dec_on->cable, 3u);
  EXPECT_EQ(dec_on->cin, MidiCin::NoteOn);
  EXPECT_EQ(dec_on->channel, 5u);
  EXPECT_EQ(dec_on->data1, 60u);
  EXPECT_EQ(dec_on->data2, 100u);

  // NoteOff (cable 15, ch 15, note 64, vel 0) with out-of-range inputs masked cleanly.
  const auto note_off = MidiEventPacket::note_off(0x1fu, 0xc0u, 0x80u, 0xffu);
  EXPECT_EQ(note_off.bytes, (std::array<std::uint8_t, 4>{0xf8u, 0x8fu, 64u, 0u}));
  const auto dec_off = decode_midi_packet(note_off);
  ASSERT_TRUE(dec_off.has_value());
  EXPECT_EQ(dec_off->cable, 15u);
  EXPECT_EQ(dec_off->cin, MidiCin::NoteOff);
  EXPECT_EQ(dec_off->channel, 15u);
  EXPECT_EQ(dec_off->data1, 64u);
  EXPECT_EQ(dec_off->data2, 0u);

  // PolyKeyPress.
  const auto poly = MidiEventPacket::poly_key_press(2u, 67u, 88u, 1u);
  const auto dec_poly = decode_midi_packet(poly);
  ASSERT_TRUE(dec_poly.has_value());
  EXPECT_EQ(dec_poly->cin, MidiCin::PolyKeyPress);
  EXPECT_EQ(dec_poly->channel, 2u);
  EXPECT_EQ(dec_poly->data1, 67u);
  EXPECT_EQ(dec_poly->data2, 88u);

  // ControlChange.
  const auto cc = MidiEventPacket::control_change(0u, 74u, 127u, 2u);
  EXPECT_EQ(cc.bytes, (std::array<std::uint8_t, 4>{0x2bu, 0xb0u, 74u, 127u}));
  const auto dec_cc = decode_midi_packet(cc);
  ASSERT_TRUE(dec_cc.has_value());
  EXPECT_EQ(dec_cc->cable, 2u);
  EXPECT_EQ(dec_cc->cin, MidiCin::ControlChange);
  EXPECT_EQ(dec_cc->data1, 74u);
  EXPECT_EQ(dec_cc->data2, 127u);

  // ProgramChange (2-byte message, data2 == 0).
  const auto pc = MidiEventPacket::program_change(9u, 42u, 0u);
  EXPECT_EQ(pc.bytes, (std::array<std::uint8_t, 4>{0x0cu, 0xc9u, 42u, 0u}));
  const auto dec_pc = decode_midi_packet(pc);
  ASSERT_TRUE(dec_pc.has_value());
  EXPECT_EQ(dec_pc->cin, MidiCin::ProgramChange);
  EXPECT_EQ(dec_pc->channel, 9u);
  EXPECT_EQ(dec_pc->data1, 42u);
  EXPECT_EQ(dec_pc->data2, 0u);

  // ChannelPressure (2-byte message, data2 == 0).
  const auto cp = MidiEventPacket::channel_pressure(4u, 99u, 7u);
  EXPECT_EQ(cp.bytes, (std::array<std::uint8_t, 4>{0x7du, 0xd4u, 99u, 0u}));
  const auto dec_cp = decode_midi_packet(cp);
  ASSERT_TRUE(dec_cp.has_value());
  EXPECT_EQ(dec_cp->cable, 7u);
  EXPECT_EQ(dec_cp->cin, MidiCin::ChannelPressure);
  EXPECT_EQ(dec_cp->channel, 4u);
  EXPECT_EQ(dec_cp->data1, 99u);
  EXPECT_EQ(dec_cp->data2, 0u);

  // PitchBend: min (0), center (8192), max (16383).
  for (const auto value : std::array<std::uint16_t, 3>{0u, kMidiPitchBendCenter, kMidiPitchBendMax}) {
    const auto pb = MidiEventPacket::pitch_bend(1u, value, 4u);
    const auto dec_pb = decode_midi_packet(pb);
    ASSERT_TRUE(dec_pb.has_value());
    EXPECT_EQ(dec_pb->cable, 4u);
    EXPECT_EQ(dec_pb->cin, MidiCin::PitchBend);
    EXPECT_EQ(dec_pb->channel, 1u);
    EXPECT_EQ(dec_pb->pitch_bend_value(), value);
  }
}

TEST(UsbMidiProtocolTest, EncodeAndDecodeSystemCommonAndSysExPackets) {
  // CIN 0x2: 2-byte System Common (MTC Quarter Frame 0xF1, Song Select 0xF3).
  const auto mtc = MidiEventPacket::mtc_quarter_frame(0x3au, 2u);
  EXPECT_EQ(mtc.bytes, (std::array<std::uint8_t, 4>{0x22u, 0xf1u, 0x3au, 0u}));
  const auto dec_mtc = decode_midi_packet(mtc);
  ASSERT_TRUE(dec_mtc.has_value());
  EXPECT_EQ(dec_mtc->cable, 2u);
  EXPECT_EQ(dec_mtc->cin, MidiCin::SysCommon2Byte);
  EXPECT_EQ(dec_mtc->status, 0xf1u);
  EXPECT_EQ(dec_mtc->data1, 0x3au);

  const auto song_sel = MidiEventPacket::song_select(12u, 1u);
  EXPECT_EQ(song_sel.bytes, (std::array<std::uint8_t, 4>{0x12u, 0xf3u, 12u, 0u}));
  const auto dec_sel = decode_midi_packet(song_sel);
  ASSERT_TRUE(dec_sel.has_value());
  EXPECT_EQ(dec_sel->cin, MidiCin::SysCommon2Byte);
  EXPECT_EQ(dec_sel->status, 0xf3u);
  EXPECT_EQ(dec_sel->data1, 12u);

  // CIN 0x3: 3-byte System Common (Song Position Pointer 0xF2, 14-bit beat value).
  const auto spp = MidiEventPacket::song_position(0x1234u, 3u);
  EXPECT_EQ(spp.bytes, (std::array<std::uint8_t, 4>{0x33u, 0xf2u, 0x34u, 0x24u}));
  const auto dec_spp = decode_midi_packet(spp);
  ASSERT_TRUE(dec_spp.has_value());
  EXPECT_EQ(dec_spp->cable, 3u);
  EXPECT_EQ(dec_spp->cin, MidiCin::SysCommon3Byte);
  EXPECT_EQ(dec_spp->status, 0xf2u);
  EXPECT_EQ(dec_spp->pitch_bend_value(), 0x1234u);

  // CIN 0x4: SysEx start/continue (3 bytes).
  const auto sysex_start = decode_midi_packet({0x04u, 0xf0u, 0x7eu, 0x7fu});
  ASSERT_TRUE(sysex_start.has_value());
  EXPECT_EQ(sysex_start->cin, MidiCin::SysExStartOrContinue);

  // CIN 0x5: Tune Request (0xF6) and 1-byte SysEx end (0xF7).
  const auto tune_req = decode_midi_packet({0x05u, 0xf6u, 0u, 0u});
  ASSERT_TRUE(tune_req.has_value());
  EXPECT_EQ(tune_req->cin, MidiCin::SysCommon1ByteOrSysExEnd1);
  const auto sysex_end1 = decode_midi_packet({0x05u, 0xf7u, 0u, 0u});
  ASSERT_TRUE(sysex_end1.has_value());
  EXPECT_EQ(sysex_end1->cin, MidiCin::SysCommon1ByteOrSysExEnd1);

  // CIN 0x6: 2-byte SysEx end.
  const auto sysex_end2 = decode_midi_packet({0x06u, 0x01u, 0xf7u, 0u});
  ASSERT_TRUE(sysex_end2.has_value());
  EXPECT_EQ(sysex_end2->cin, MidiCin::SysExEnd2);

  // CIN 0x7: 3-byte SysEx end.
  const auto sysex_end3 = decode_midi_packet({0x07u, 0xf0u, 0x06u, 0xf7u});
  ASSERT_TRUE(sysex_end3.has_value());
  EXPECT_EQ(sysex_end3->cin, MidiCin::SysExEnd3);
}

TEST(UsbMidiProtocolTest, RejectsMalformedPackets) {
  // Reserved / invalid CINs 0x0..0x1.
  EXPECT_FALSE(decode_midi_packet({0x00u, 0x90u, 60u, 100u}).has_value());
  EXPECT_FALSE(decode_midi_packet({0x01u, 0x90u, 60u, 100u}).has_value());

  // Malformed System Common & SysEx packets (CIN 0x2..0x7).
  EXPECT_FALSE(decode_midi_packet({0x02u, 0xf2u, 0u, 0u}).has_value());        // 0xF2 is 3-byte, not CIN 0x2.
  EXPECT_FALSE(decode_midi_packet({0x02u, 0xf1u, 0x80u, 0u}).has_value());     // MSB set in data1.
  EXPECT_FALSE(decode_midi_packet({0x02u, 0xf3u, 5u, 1u}).has_value());        // Non-zero trailing byte.
  EXPECT_FALSE(decode_midi_packet({0x03u, 0xf1u, 0u, 0u}).has_value());        // 0xF1 is 2-byte, not CIN 0x3.
  EXPECT_FALSE(decode_midi_packet({0x03u, 0xf2u, 0u, 0x80u}).has_value());     // MSB set in data2.
  EXPECT_FALSE(decode_midi_packet({0x04u, 0x90u, 0x01u, 0x02u}).has_value());  // Bad status for SysEx start.
  EXPECT_FALSE(decode_midi_packet({0x05u, 0xf8u, 0u, 0u}).has_value());        // Realtime 0xF8 belongs in CIN 0xF.
  EXPECT_FALSE(decode_midi_packet({0x06u, 0x01u, 0x02u, 0u}).has_value());     // Missing 0xF7 terminator.
  EXPECT_FALSE(decode_midi_packet({0x07u, 0xf0u, 0x01u, 0x02u}).has_value());  // Missing 0xF7 terminator.

  // CIN / status nibble mismatch (CIN NoteOn 0x9 vs status NoteOff 0x80).
  EXPECT_FALSE(decode_midi_packet({0x09u, 0x80u, 60u, 100u}).has_value());
  EXPECT_FALSE(decode_midi_packet({0x0bu, 0x90u, 7u, 127u}).has_value());

  // Data byte MSB set (>= 0x80).
  EXPECT_FALSE(decode_midi_packet({0x09u, 0x90u, 0x80u, 100u}).has_value());
  EXPECT_FALSE(decode_midi_packet({0x09u, 0x90u, 60u, 0xffu}).has_value());
  EXPECT_FALSE(decode_midi_packet({0x0cu, 0xc0u, 0x81u, 0u}).has_value());

  // Non-zero trailing padding byte on 2-byte messages.
  EXPECT_FALSE(decode_midi_packet({0x0cu, 0xc0u, 10u, 1u}).has_value());
  EXPECT_FALSE(decode_midi_packet({0x0du, 0xd0u, 10u, 1u}).has_value());
  EXPECT_FALSE(decode_midi_packet({0x0fu, 0xf8u, 1u, 0u}).has_value());

  // Valid realtime single-byte clock packet succeeds.
  const auto clock = decode_midi_packet({0x0fu, 0xf8u, 0u, 0u});
  ASSERT_TRUE(clock.has_value());
  EXPECT_EQ(clock->cin, MidiCin::SingleByte);
  EXPECT_EQ(clock->status, 0xf8u);
}

TEST(UsbSerialNumberTest, FormatsTheBoardIdAsUppercaseHex) {
  constexpr auto id = std::array<std::uint8_t, 8>{0xE6u, 0x60u, 0x04u, 0x0Au, 0x00u, 0xFFu, 0x1Bu, 0x9Cu};
  constexpr auto text = rp2040::usb::format_serial_number(id);
  static_assert(text.back() == '\0');
  EXPECT_STREQ(text.data(), "E660040A00FF1B9C");
}

}  // namespace
