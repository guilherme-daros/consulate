#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "rp2040/boot/UartBootProtocol.hpp"
#include "rp2040/hal/Flash.hpp"

namespace {

using namespace rp2040::boot;
using namespace rp2040::hal;

// The single-slot engine takes its app offset as an argument: these tests use a small 32 KB bootloader + 32 KB app.
constexpr std::uint32_t kLegacyAppOffset = 0x8000u;

struct MockTransport {
  std::vector<std::uint8_t> tx;
  int flush_count = 0;

  void write_bytes(std::span<const std::uint8_t> data) noexcept { tx.insert(tx.end(), data.begin(), data.end()); }
  void flush() noexcept { ++flush_count; }
};

struct MockBootActions {
  int boot_count = 0;
  int bootsel_count = 0;

  void boot_app() noexcept { ++boot_count; }
  void enter_bootsel() noexcept { ++bootsel_count; }
};

// Actions that also know about a crashed application.
struct FaultAwareBootActions : MockBootActions {
  std::optional<FaultReport> fault;
  int clear_count = 0;

  std::optional<FaultReport> fault_report() const noexcept { return fault; }
  void clear_fault() noexcept {
    fault.reset();
    ++clear_count;
  }
};

std::vector<std::uint8_t> make_frame(Command cmd, std::uint8_t seq, std::span<const std::uint8_t> payload = {}) {
  std::vector<std::uint8_t> body(4u + payload.size());
  body[0] = static_cast<std::uint8_t>(cmd);
  body[1] = seq;
  write_u16_le(&body[2], static_cast<std::uint16_t>(payload.size()));
  for (std::size_t i = 0u; i < payload.size(); ++i) {
    body[4u + i] = payload[i];
  }
  const std::uint32_t c = crc32(body);

  std::vector<std::uint8_t> frame;
  frame.push_back(kFrameMagic0);
  frame.push_back(kFrameMagic1);
  frame.insert(frame.end(), body.begin(), body.end());
  std::uint8_t crc_bytes[4]{};
  write_u32_le(crc_bytes, c);
  frame.insert(frame.end(), crc_bytes, crc_bytes + 4);
  return frame;
}

struct DecodedResponse {
  Status status = Status::BadCrc;
  std::uint8_t seq = 0u;
  std::vector<std::uint8_t> payload;
};

DecodedResponse decode_response(const std::vector<std::uint8_t>& raw) {
  EXPECT_GE(raw.size(), 10u);
  EXPECT_EQ(raw[0], kFrameMagic0);
  EXPECT_EQ(raw[1], kFrameMagic1);
  const std::uint16_t len = read_u16_le(&raw[4]);
  EXPECT_EQ(raw.size(), 10u + len);
  const std::uint32_t expected_crc = read_u32_le(&raw[6u + len]);
  const std::uint32_t actual_crc = crc32({&raw[2], 4u + len});
  EXPECT_EQ(actual_crc, expected_crc);

  DecodedResponse resp{};
  resp.status = static_cast<Status>(raw[2]);
  resp.seq = raw[3];
  resp.payload.assign(raw.begin() + 6, raw.begin() + 6 + len);
  return resp;
}

template <typename EngineT>
DecodedResponse send_and_recv(EngineT& engine, MockTransport& transport, Command cmd, std::uint8_t seq,
                              std::span<const std::uint8_t> payload = {}) {
  transport.tx.clear();
  const auto frame = make_frame(cmd, seq, payload);
  bool handled = false;
  for (const std::uint8_t byte : frame) {
    handled = engine.feed_byte(byte);
  }
  EXPECT_TRUE(handled);
  return decode_response(transport.tx);
}

TEST(UartBootloaderTest, Crc32MatchesStandardIeeeVector) {
  constexpr std::string_view kCheck = "123456789";
  std::array<std::uint8_t, 9> bytes{};
  for (std::size_t i = 0u; i < kCheck.size(); ++i) {
    bytes[i] = static_cast<std::uint8_t>(kCheck[i]);
  }
  EXPECT_EQ(crc32(bytes), 0xCBF43926u);
}

TEST(UartBootloaderTest, AppHeaderValidationChecksSpAndThumbResetVector) {
  EXPECT_TRUE(is_valid_app_header(0x20040000u, 0x10010101u));
  EXPECT_FALSE(is_valid_app_header(0xFFFFFFFFu, 0xFFFFFFFFu));  // Erased flash
  EXPECT_FALSE(is_valid_app_header(0x20040004u, 0x10010101u));  // SP not 8-byte aligned
  EXPECT_FALSE(is_valid_app_header(0x10000000u, 0x10010101u));  // SP outside SRAM
  EXPECT_FALSE(is_valid_app_header(0x20040000u, 0x10010100u));  // Missing Thumb bit
  EXPECT_FALSE(is_valid_app_header(0x20040000u, 0x10000101u));  // Inside bootloader slot, not app slot
}

TEST(UartBootloaderTest, SimulatedFlashEnforcesAlignmentAndNorSemantics) {
  SimulatedFlash<64u * 1024u> flash;

  EXPECT_EQ(flash.erase(100u, 4096u).error(), FlashError::UnalignedOffset);
  EXPECT_EQ(flash.erase(0x8000u, 100u).error(), FlashError::UnalignedSize);
  EXPECT_EQ(flash.erase(0x10000u, 4096u).error(), FlashError::OutOfBounds);

  std::array<std::uint8_t, 256> page{};
  page.fill(0xA5u);
  ASSERT_TRUE(flash.erase(0x8000u, 4096u).has_value());
  ASSERT_TRUE(flash.program(0x8000u, page).has_value());
  EXPECT_EQ(flash.read_view(0x8000u, 4u)[0], 0xA5u);

  // NOR flash cannot turn 0 bits back into 1 bits without erasing.
  page.fill(0x5Au);
  ASSERT_TRUE(flash.program(0x8000u, page).has_value());
  EXPECT_EQ(flash.read_view(0x8000u, 4u)[0], 0x00u);
}

TEST(UartBootloaderTest, EndToEndFlashVerifyAndBootSession) {
  MockTransport transport;
  SimulatedFlash<64u * 1024u> flash;  // 32 KB bootloader + 32 KB app slot
  MockBootActions actions;
  UartBootloaderEngine engine(transport, flash, actions, kLegacyAppOffset);

  EXPECT_FALSE(engine.has_valid_app());
  EXPECT_FALSE(engine.host_synced());

  // 1. PING returns protocol version & geometry.
  const auto ping = send_and_recv(engine, transport, Command::Ping, 1u);
  EXPECT_EQ(ping.status, Status::Ok);
  EXPECT_TRUE(engine.host_synced());
  ASSERT_EQ(ping.payload.size(), 20u);
  EXPECT_EQ(read_u32_le(&ping.payload[0]), kProtocolVersion);
  EXPECT_EQ(read_u32_le(&ping.payload[4]), static_cast<std::uint32_t>(kFlashXipBase + kLegacyAppOffset));
  EXPECT_EQ(read_u32_le(&ping.payload[8]), 32u * 1024u);
  EXPECT_EQ(read_u32_le(&ping.payload[12]), 256u);
  EXPECT_EQ(read_u32_le(&ping.payload[16]), 4096u);

  // Booting before flashing must fail with InvalidApp.
  const auto bad_boot = send_and_recv(engine, transport, Command::Boot, 2u);
  EXPECT_EQ(bad_boot.status, Status::InvalidApp);
  EXPECT_EQ(actions.boot_count, 0);

  // 2. ERASE 1 sector (4 KB) at relative offset 0 (maps to 0x8000, never touching 0x0000..0x7FFF).
  std::array<std::uint8_t, 8> erase_req{};
  write_u32_le(&erase_req[0], 0u);
  write_u32_le(&erase_req[4], 4096u);
  const auto erase_resp = send_and_recv(engine, transport, Command::Erase, 3u, erase_req);
  EXPECT_EQ(erase_resp.status, Status::Ok);
  EXPECT_EQ(flash.erase_count(), 1u);

  // 3. Build a 300-byte fake app image (2 pages: 256 B + 44 B partial tail) with valid vector header.
  std::vector<std::uint8_t> image(300u);
  for (std::size_t i = 0u; i < image.size(); ++i) {
    image[i] = static_cast<std::uint8_t>((i * 37u + 13u) & 0xffu);
  }
  write_u32_le(&image[0], 0x20040000u);  // Initial MSP
  write_u32_le(&image[4], 0x100080c1u);  // Thumb Reset_Handler inside app slot

  // Write page 0 (256 B) and page 1 (44 B -> bootloader pads tail with 0xFF).
  std::vector<std::uint8_t> write0(4u + 256u);
  write_u32_le(&write0[0], 0u);
  for (std::size_t i = 0u; i < 256u; ++i) {
    write0[4u + i] = image[i];
  }
  EXPECT_EQ(send_and_recv(engine, transport, Command::Write, 4u, write0).status, Status::Ok);

  std::vector<std::uint8_t> write1(4u + 44u);
  write_u32_le(&write1[0], 256u);
  for (std::size_t i = 0u; i < 44u; ++i) {
    write1[4u + i] = image[256u + i];
  }
  EXPECT_EQ(send_and_recv(engine, transport, Command::Write, 5u, write1).status, Status::Ok);

  // Verify Flash bytes match image and tail padding is 0xFF.
  const auto stored = flash.read_view(kLegacyAppOffset, 512u);
  for (std::size_t i = 0u; i < image.size(); ++i) {
    EXPECT_EQ(stored[i], image[i]);
  }
  EXPECT_EQ(stored[300], 0xFFu);
  EXPECT_EQ(stored[511], 0xFFu);

  // 4. VERIFY detects mismatch and accepts exact CRC32.
  const std::uint32_t expected_crc = crc32(image);
  std::array<std::uint8_t, 8> verify_req{};
  write_u32_le(&verify_req[0], static_cast<std::uint32_t>(image.size()));
  write_u32_le(&verify_req[4], expected_crc ^ 1u);
  const auto bad_verify = send_and_recv(engine, transport, Command::Verify, 6u, verify_req);
  EXPECT_EQ(bad_verify.status, Status::CrcMismatch);
  EXPECT_EQ(read_u32_le(bad_verify.payload.data()), expected_crc);

  write_u32_le(&verify_req[4], expected_crc);
  const auto ok_verify = send_and_recv(engine, transport, Command::Verify, 7u, verify_req);
  EXPECT_EQ(ok_verify.status, Status::Ok);

  // 5. BOOT validates app header, flushes UART, and triggers chainload.
  EXPECT_TRUE(engine.has_valid_app());
  const auto boot_resp = send_and_recv(engine, transport, Command::Boot, 8u);
  EXPECT_EQ(boot_resp.status, Status::Ok);
  EXPECT_EQ(actions.boot_count, 1);
  EXPECT_EQ(transport.flush_count, 1);

  // 6. BOOTSEL triggers USB ROM bootloader escape hatch.
  const auto bootsel_resp = send_and_recv(engine, transport, Command::Bootsel, 9u);
  EXPECT_EQ(bootsel_resp.status, Status::Ok);
  EXPECT_EQ(actions.bootsel_count, 1);
}

TEST(UartBootloaderTest, RejectsCorruptCrcAndOutOfBoundsErase) {
  MockTransport transport;
  SimulatedFlash<64u * 1024u> flash;
  MockBootActions actions;
  UartBootloaderEngine engine(transport, flash, actions, kLegacyAppOffset);

  // Corrupt last byte of a PING frame -> BadCrc.
  auto frame = make_frame(Command::Ping, 42u);
  frame.back() ^= 0xFFu;
  for (const std::uint8_t b : frame) {
    engine.feed_byte(b);
  }
  const auto resp = decode_response(transport.tx);
  EXPECT_EQ(resp.status, Status::BadCrc);
  EXPECT_EQ(resp.seq, 42u);
  EXPECT_FALSE(engine.host_synced());

  // Attempt to erase past end of 32 KB app slot -> OutOfBounds.
  std::array<std::uint8_t, 8> oob{};
  write_u32_le(&oob[0], 32u * 1024u);
  write_u32_le(&oob[4], 4096u);
  EXPECT_EQ(send_and_recv(engine, transport, Command::Erase, 43u, oob).status, Status::OutOfBounds);
}

TEST(UartBootloaderTest, FaultCommandReportsTheCrashedAppAndEraseForgetsIt) {
  MockTransport transport;
  SimulatedFlash<64u * 1024u> flash;
  FaultAwareBootActions actions;
  actions.fault =
      FaultReport{.r0 = 1u, .lr = 0x1000'8101u, .pc = 0x1000'8202u, .xpsr = 0x2100'0000u, .sp = 0x2004'1d00u};
  UartBootloaderEngine engine(transport, flash, actions, kLegacyAppOffset);

  const auto fault = send_and_recv(engine, transport, Command::Fault, 1u);
  EXPECT_EQ(fault.status, Status::Ok);
  ASSERT_EQ(fault.payload.size(), kFaultReportBytes);
  EXPECT_EQ(read_u32_le(&fault.payload[0]), 1u);             // r0
  EXPECT_EQ(read_u32_le(&fault.payload[20]), 0x1000'8101u);  // lr
  EXPECT_EQ(read_u32_le(&fault.payload[24]), 0x1000'8202u);  // pc
  EXPECT_EQ(read_u32_le(&fault.payload[32]), 0x2004'1d00u);  // sp

  // A rejected erase leaves it alone.
  std::array<std::uint8_t, 8> bad_erase{};
  write_u32_le(&bad_erase[0], 0xffff'0000u);
  write_u32_le(&bad_erase[4], static_cast<std::uint32_t>(kFlashSectorSize));
  EXPECT_EQ(send_and_recv(engine, transport, Command::Erase, 5u, bad_erase).status, Status::OutOfBounds);
  EXPECT_EQ(actions.clear_count, 0);

  // Asking again does not consume it; a new image does.
  EXPECT_EQ(send_and_recv(engine, transport, Command::Fault, 2u).payload.size(), kFaultReportBytes);
  std::array<std::uint8_t, 8> erase{};
  write_u32_le(&erase[0], 0u);
  write_u32_le(&erase[4], static_cast<std::uint32_t>(kFlashSectorSize));
  EXPECT_EQ(send_and_recv(engine, transport, Command::Erase, 3u, erase).status, Status::Ok);
  EXPECT_EQ(actions.clear_count, 1);
  EXPECT_TRUE(send_and_recv(engine, transport, Command::Fault, 4u).payload.empty());
}

TEST(UartBootloaderTest, FaultCommandIsEmptyWhenActionsCannotReportOne) {
  MockTransport transport;
  SimulatedFlash<64u * 1024u> flash;
  MockBootActions actions;  // no fault_report()
  UartBootloaderEngine engine(transport, flash, actions, kLegacyAppOffset);

  const auto fault = send_and_recv(engine, transport, Command::Fault, 1u);
  EXPECT_EQ(fault.status, Status::Ok);
  EXPECT_TRUE(fault.payload.empty());
}

// Actions that learn which slot was booted.
struct SlotBootActions : MockBootActions {
  std::uintptr_t booted_base = 0u;

  void boot_app(std::uintptr_t base) noexcept {
    ++boot_count;
    booted_base = base;
  }
};

TEST(UartBootloaderTest, SlotCommandRetargetsEverythingAndBootStartsThatSlot) {
  MockTransport transport;
  SimulatedFlash<128u * 1024u> flash;
  SlotBootActions actions;
  // Slot 0 at 0x8000 (32 KB) and slot 1 at 0x10000 (64 KB); the engine starts out talking to slot 0.
  constexpr auto kSlots = std::array{Slot{0x8000u, 0x8000u}, Slot{0x10000u, 0x10000u}};
  UartBootloaderEngine engine(transport, flash, actions, kSlots, 0u);
  EXPECT_EQ(engine.target_base(), kFlashXipBase + 0x8000u);

  auto ping = send_and_recv(engine, transport, Command::Ping, 1u);
  EXPECT_EQ(read_u32_le(&ping.payload[4]), kFlashXipBase + 0x8000u);
  EXPECT_EQ(read_u32_le(&ping.payload[8]), 0x8000u);

  // Slot lookup: replies with the slot count and the slot's base and size, and retargets.
  const std::array<std::uint8_t, 1> pick_one{1u};
  const auto picked = send_and_recv(engine, transport, Command::Slot, 2u, pick_one);
  ASSERT_EQ(picked.status, Status::Ok);
  ASSERT_EQ(picked.payload.size(), 12u);
  EXPECT_EQ(read_u32_le(&picked.payload[0]), 2u);
  EXPECT_EQ(read_u32_le(&picked.payload[4]), kFlashXipBase + 0x10000u);
  EXPECT_EQ(read_u32_le(&picked.payload[8]), 0x10000u);
  EXPECT_EQ(engine.target_base(), kFlashXipBase + 0x10000u);
  ping = send_and_recv(engine, transport, Command::Ping, 3u);
  EXPECT_EQ(read_u32_le(&ping.payload[8]), 0x10000u);

  // Bad requests leave the target alone.
  const std::array<std::uint8_t, 1> past_end{2u};
  EXPECT_EQ(send_and_recv(engine, transport, Command::Slot, 4u, past_end).status, Status::OutOfBounds);
  EXPECT_EQ(send_and_recv(engine, transport, Command::Slot, 5u).status, Status::InvalidLength);
  EXPECT_EQ(engine.target_base(), kFlashXipBase + 0x10000u);

  // Flash an image into slot 1: offsets are relative to the slot, and slot 0 stays erased.
  std::array<std::uint8_t, 8> erase{};
  write_u32_le(&erase[0], 0u);
  write_u32_le(&erase[4], 4096u);
  ASSERT_EQ(send_and_recv(engine, transport, Command::Erase, 6u, erase).status, Status::Ok);
  std::array<std::uint8_t, 4u + 256u> page{};
  write_u32_le(&page[0], 0u);
  write_u32_le(&page[4], 0x20040000u);                                                    // initial MSP
  write_u32_le(&page[8], static_cast<std::uint32_t>(kFlashXipBase + 0x10000u + 0x101u));  // reset handler in slot 1
  ASSERT_EQ(send_and_recv(engine, transport, Command::Write, 7u, page).status, Status::Ok);
  EXPECT_EQ(flash.read_view(0x10000u, 4u)[2], 0x04u);
  EXPECT_EQ(flash.read_view(0x8000u, 4u)[0], 0xFFu);
  EXPECT_TRUE(engine.has_valid_app());

  // An offset past the end of slot 1 is refused (its size, not the flash size, is the limit).
  write_u32_le(&erase[0], 0x10000u);
  EXPECT_EQ(send_and_recv(engine, transport, Command::Erase, 8u, erase).status, Status::OutOfBounds);

  // Boot starts the target slot, at that slot's address.
  EXPECT_EQ(send_and_recv(engine, transport, Command::Boot, 9u).status, Status::Ok);
  EXPECT_EQ(actions.boot_count, 1);
  EXPECT_EQ(actions.booted_base, kFlashXipBase + 0x10000u);

  // Slot 0 holds nothing bootable: a Boot there is refused.
  const std::array<std::uint8_t, 1> pick_zero{0u};
  ASSERT_EQ(send_and_recv(engine, transport, Command::Slot, 10u, pick_zero).status, Status::Ok);
  EXPECT_FALSE(engine.has_valid_app());
  EXPECT_EQ(send_and_recv(engine, transport, Command::Boot, 11u).status, Status::InvalidApp);
}

TEST(UartBootloaderTest, InitialSlotIsTheOneTheHostStartsWith) {
  MockTransport transport;
  SimulatedFlash<128u * 1024u> flash;
  SlotBootActions actions;
  constexpr auto kSlots = std::array{Slot{0x8000u, 0x8000u}, Slot{0x10000u, 0x10000u}};
  UartBootloaderEngine engine(transport, flash, actions, kSlots, 1u);
  EXPECT_EQ(engine.target_base(), kFlashXipBase + 0x10000u);

  UartBootloaderEngine fallback(transport, flash, actions, kSlots, 9u);  // out of range: slot 0
  EXPECT_EQ(fallback.target_base(), kFlashXipBase + 0x8000u);
}

}  // namespace

// ---- slot table ---------------------------------------------------------------------------------------------------

namespace {

constexpr auto kTableSlots = std::array{Slot{0x10000u, 0x10000u}, Slot{0x20000u, 0x10000u}};
using TableFlash = SimulatedFlash<256u * 1024u>;

struct TableRig {
  MockTransport transport;
  TableFlash flash;
  SlotBootActions actions;
  std::optional<SlotTableStore<TableFlash>> store{std::in_place, flash};
  std::uint8_t seq = 1u;

  TableRig() { EXPECT_TRUE(store->load_or_format(kTableSlots)); }

  // A power cycle: the table is read again from flash and a new engine decides what to boot.
  template <typename Fn>
  void reboot(Fn&& with_engine, bool boot_other = false) {
    store.emplace(flash);
    ASSERT_TRUE(store->load());
    UartBootloaderEngine engine(transport, flash, actions, *store, boot_other);
    with_engine(engine);
  }

  template <typename EngineT>
  DecodedResponse send(EngineT& engine, Command cmd, std::span<const std::uint8_t> payload = {}) {
    return send_and_recv(engine, transport, cmd, seq++, payload);
  }
};

// Erases, writes and verifies a one-page image (valid vector table) into the engine's target slot.
template <typename EngineT>
void install(TableRig& rig, EngineT& engine, std::uint32_t slot_base) {
  auto erase = std::array<std::uint8_t, 8>{};
  write_u32_le(&erase[0], 0u);
  write_u32_le(&erase[4], 4096u);
  ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);
  auto page = std::vector<std::uint8_t>(4u + 256u, 0x11u);
  write_u32_le(&page[0], 0u);
  write_u32_le(&page[4], 0x20040000u);
  write_u32_le(&page[8], static_cast<std::uint32_t>(kFlashXipBase + slot_base + 0x101u));
  ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);
  auto verify = std::array<std::uint8_t, 8>{};
  write_u32_le(&verify[0], 256u);
  write_u32_le(&verify[4], crc32({&page[4], 256u}));
  ASSERT_EQ(rig.send(engine, Command::Verify, verify).status, Status::Ok);
}

template <typename EngineT>
void pick_slot(TableRig& rig, EngineT& engine, std::uint8_t index) {
  const std::array<std::uint8_t, 1> payload{index};
  ASSERT_EQ(rig.send(engine, Command::Slot, payload).status, Status::Ok);
}

struct TableView {
  std::uint8_t active, fallback, count;
  std::uint32_t seq;
  struct Entry {
    SlotState state;
    std::uint8_t boots_left;
    std::uint32_t offset, size, image_size, image_crc;
  };
  std::vector<Entry> slots;
};

template <typename EngineT>
TableView read_table(TableRig& rig, EngineT& engine) {
  const auto reply = rig.send(engine, Command::Table);
  EXPECT_EQ(reply.status, Status::Ok);
  auto view = TableView{reply.payload[0], reply.payload[1], reply.payload[2], read_u32_le(&reply.payload[4]), {}};
  EXPECT_EQ(reply.payload.size(), kTableReplyHeaderBytes + view.count * kTableReplyEntryBytes);
  for (auto i = 0u; i < view.count; ++i) {
    const auto* p = &reply.payload[kTableReplyHeaderBytes + i * kTableReplyEntryBytes];
    view.slots.push_back({static_cast<SlotState>(p[0]), p[1], read_u32_le(p + 4), read_u32_le(p + 8),
                          read_u32_le(p + 12), read_u32_le(p + 16)});
  }
  return view;
}

std::array<std::uint8_t, 2> activate_payload(std::uint8_t slot, bool trial) {
  return {slot, static_cast<std::uint8_t>(trial ? 1u : 0u)};
}

TEST(UartBootloaderTable, BlankDeviceStaysInTheBootloaderAndReportsTheTable) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    EXPECT_FALSE(engine.auto_boot_ready());
    const auto table = read_table(rig, engine);
    EXPECT_EQ(table.active, 0u);
    EXPECT_EQ(table.fallback, kNoSlot);
    ASSERT_EQ(table.count, 2u);
    EXPECT_EQ(table.slots[0].state, SlotState::Empty);
    EXPECT_EQ(table.slots[1].offset, 0x20000u);
    EXPECT_EQ(table.slots[1].size, 0x10000u);
  });
}

TEST(UartBootloaderTable, WriteVerifyActivateThenPowerUpBootsTheSlot) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    EXPECT_EQ(read_table(rig, engine).slots[0].state, SlotState::Written);
    EXPECT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
    const auto table = read_table(rig, engine);
    EXPECT_EQ(table.slots[0].state, SlotState::Confirmed);
    EXPECT_EQ(table.slots[0].image_size, 256u);
  });
  rig.reboot([&](auto& engine) {
    ASSERT_TRUE(engine.auto_boot_ready());
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
  });
}

TEST(UartBootloaderTable, AWrittenButNeverActivatedImageDoesNotBootByItself) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
  });
  rig.reboot([&](auto& engine) {
    EXPECT_FALSE(engine.auto_boot_ready());
  });
}

TEST(UartBootloaderTable, TheRunningSlotCannotBeErasedOrWrittenWithoutForce) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);

    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    EXPECT_EQ(rig.send(engine, Command::Erase, erase).status, Status::SlotBusy);
    EXPECT_EQ(rig.flash.read_view(0x10004u, 4u)[0], 0x01u) << "the image must still be there";
    auto page = std::vector<std::uint8_t>(4u + 256u, 0u);
    EXPECT_EQ(rig.send(engine, Command::Write, page).status, Status::SlotBusy);

    auto forced = std::array<std::uint8_t, 9>{};
    write_u32_le(&forced[4], 4096u);
    forced[8] = 0x01u;
    EXPECT_EQ(rig.send(engine, Command::Erase, forced).status, Status::Ok);
    EXPECT_EQ(read_table(rig, engine).slots[0].state, SlotState::Empty);
    EXPECT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);  // Empty slots are writable again
  });
}

TEST(UartBootloaderTable, ForceErasingTheRunningSlotDoesNotExposeTheFallback) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
    pick_slot(rig, engine, 1u);
    install(rig, engine, 0x20000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(1u, true)).status, Status::Ok);

    auto forced = std::array<std::uint8_t, 9>{};
    write_u32_le(&forced[4], 4096u);
    forced[8] = 0x01u;
    ASSERT_EQ(rig.send(engine, Command::Erase, forced).status, Status::Ok);  // the running trial slot, forced
    pick_slot(rig, engine, 0u);
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    EXPECT_EQ(rig.send(engine, Command::Erase, erase).status, Status::SlotBusy);  // slot 0 is all that can boot
    EXPECT_EQ(rig.send(engine, Command::Write, std::vector<std::uint8_t>(260u, 0u)).status, Status::SlotBusy);
  });
  rig.reboot([&](auto& engine) {
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
  });
}

TEST(UartBootloaderTable, ANormalInstallCommitsNoTableRecordPerPage) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 8192u);
    ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);
    const auto seq = rig.store->record().seq;
    for (auto page_index = 0u; page_index < 4u; ++page_index) {
      auto page = std::vector<std::uint8_t>(4u + 256u, 0x11u);
      write_u32_le(&page[0], page_index * 256u);
      ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);
    }
    EXPECT_EQ(rig.store->record().seq, seq);
  });
}

TEST(UartBootloaderTable, WritingOverAnInstalledImageEmptiesTheSlotFirst) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(read_table(rig, engine).slots[0].state, SlotState::Written);
    // A host that skips the erase: the table must stop calling the slot Written before its bytes change.
    auto page = std::vector<std::uint8_t>(4u + 256u, 0x5Au);
    write_u32_le(&page[0], 0u);
    ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);
    EXPECT_EQ(read_table(rig, engine).slots[0].state, SlotState::Empty);
    EXPECT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::InvalidApp);
  });
}

TEST(UartBootloaderTable, EngineOnAnUnformattedTableRefusesInsteadOfGuessing) {
  MockTransport transport;
  TableFlash flash;
  SlotBootActions actions;
  auto store = SlotTableStore<TableFlash>{flash};  // never loaded or formatted: no slots
  UartBootloaderEngine engine(transport, flash, actions, store, /*boot_other=*/true);
  EXPECT_FALSE(engine.auto_boot_ready());
  auto erase = std::array<std::uint8_t, 8>{};
  write_u32_le(&erase[4], 4096u);
  EXPECT_NE(send_and_recv(engine, transport, Command::Erase, 1u, erase).status, Status::Ok);
  EXPECT_NE(send_and_recv(engine, transport, Command::Activate, 2u, activate_payload(0u, false)).status, Status::Ok);
  EXPECT_EQ(flash.erase_count(), 0u);
}

TEST(UartBootloaderTable, TrialUpdateOfTheOtherSlotConfirmsOrRollsBack) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {  // slot 0 is the confirmed v1
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
    pick_slot(rig, engine, 1u);
    install(rig, engine, 0x20000u);  // the update goes to the inactive slot
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(1u, true)).status, Status::Ok);
    const auto table = read_table(rig, engine);
    EXPECT_EQ(table.active, 1u);
    EXPECT_EQ(table.fallback, 0u);
    EXPECT_EQ(table.slots[1].state, SlotState::Trial);
    EXPECT_EQ(table.slots[1].boots_left, kDefaultTrialBoots);
    // The old image is the only way back during the trial.
    pick_slot(rig, engine, 0u);
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    EXPECT_EQ(rig.send(engine, Command::Erase, erase).status, Status::SlotBusy);
  });

  for (auto expected_left : {2u, 1u, 0u}) {  // three boots that never confirm
    rig.reboot([&](auto& engine) {
      ASSERT_TRUE(engine.auto_boot_ready());
      EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x20000u);
      EXPECT_EQ(read_table(rig, engine).slots[1].boots_left, expected_left);
    });
  }
  rig.reboot([&](auto& engine) {  // the fourth: back to the old image, the update is marked Bad
    ASSERT_TRUE(engine.auto_boot_ready());
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
    const auto table = read_table(rig, engine);
    EXPECT_EQ(table.active, 0u);
    EXPECT_EQ(table.slots[1].state, SlotState::Bad);
  });
  rig.reboot([&](auto& engine) {  // and it stays rolled back
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
    EXPECT_EQ(read_table(rig, engine).slots[1].state, SlotState::Bad);
  });
}

TEST(UartBootloaderTable, ConfirmEndsTheTrialAndRollbackSwitchesBack) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
    pick_slot(rig, engine, 1u);
    install(rig, engine, 0x20000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(1u, true)).status, Status::Ok);
  });
  rig.reboot([&](auto& engine) {
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x20000u);
    EXPECT_EQ(rig.send(engine, Command::Confirm).status, Status::Ok);
    EXPECT_EQ(read_table(rig, engine).slots[1].state, SlotState::Confirmed);
    EXPECT_EQ(rig.send(engine, Command::Confirm).status, Status::Ok);  // nothing left to confirm: still fine
    // Instant rollback: one table record, no copy, and rolling back again returns to the update.
    EXPECT_EQ(rig.send(engine, Command::Rollback).status, Status::Ok);
    EXPECT_EQ(read_table(rig, engine).active, 0u);
    EXPECT_EQ(read_table(rig, engine).fallback, 1u);
    EXPECT_EQ(rig.send(engine, Command::Rollback).status, Status::Ok);
    EXPECT_EQ(read_table(rig, engine).active, 1u);
  });
}

TEST(UartBootloaderTable, RefusesToActivateWhatIsNotAnInstalledImage) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    EXPECT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::InvalidApp);
    EXPECT_EQ(rig.send(engine, Command::Activate, activate_payload(5u, false)).status, Status::OutOfBounds);
    EXPECT_EQ(rig.send(engine, Command::Activate, std::array<std::uint8_t, 1>{0u}).status, Status::InvalidLength);
    EXPECT_EQ(rig.send(engine, Command::Rollback).status, Status::NoFallback);
    EXPECT_EQ(rig.send(engine, Command::Confirm).status, Status::BadState);
    install(rig, engine, 0x10000u);
    // Written, but its vector table is destroyed afterwards (an erase would reset the state, so damage it in place).
    auto zero = std::array<std::uint8_t, 256>{};
    ASSERT_TRUE(rig.flash.program(0x10000u, zero).has_value());
    EXPECT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::InvalidApp);
  });
}

TEST(UartBootloaderTable, SlotOverrideBootsTheOtherSlotOnceWithoutTouchingTheTable) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
    pick_slot(rig, engine, 1u);
    install(rig, engine, 0x20000u);
  });
  const auto seq_before = rig.store->record().seq;
  rig.reboot(
      [&](auto& engine) {
        ASSERT_TRUE(engine.auto_boot_ready());
        EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x20000u);
      },
      /*boot_other=*/true);
  EXPECT_EQ(rig.store->record().seq, seq_before);
  rig.reboot([&](auto& engine) {
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
  });
}

namespace {

// Slot 0 holds a confirmed image and is active; slot 1 holds an installed image that was never activated.
void install_both(TableRig& rig) {
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
    pick_slot(rig, engine, 1u);
    install(rig, engine, 0x20000u);
  });
}

}  // namespace

TEST(UartBootloaderTable, TheOverrideCanBeTakenAfterPowerUpAndBootsTheOtherSlotWithoutTouchingTheTable) {
  auto rig = TableRig{};
  install_both(rig);
  const auto seq_before = rig.store->record().seq;
  rig.reboot([&](auto& engine) {
    ASSERT_TRUE(engine.auto_boot_ready());
    EXPECT_FALSE(engine.other_slot_selected());
    engine.use_other_slot();  // GP15 went low while the boot window was open
    EXPECT_TRUE(engine.other_slot_selected());
    ASSERT_TRUE(engine.auto_boot_ready());
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x20000u);
  });
  EXPECT_EQ(rig.store->record().seq, seq_before);
  rig.reboot([&](auto& engine) {
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
  });
}

TEST(UartBootloaderTable, ALateOverrideSpendsNoTrialBootAndTheTrialStillRunsNextTime) {
  auto rig = TableRig{};
  install_both(rig);
  rig.reboot([&](auto& engine) {
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(1u, true)).status, Status::Ok);
  });
  const auto trial_before = rig.store->record();
  rig.reboot([&](auto& engine) {  // the trial slot is active; GP15 asks for the other one (the confirmed fallback)
    engine.use_other_slot();
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x10000u);
  });
  EXPECT_EQ(rig.store->record().seq, trial_before.seq);
  EXPECT_EQ(rig.store->record().slots[1].boots_left, trial_before.slots[1].boots_left);
  rig.reboot([&](auto& engine) {  // without the override the trial boots and spends one of its boots
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x20000u);
    EXPECT_EQ(read_table(rig, engine).slots[1].boots_left, kDefaultTrialBoots - 1u);
  });
}

TEST(UartBootloaderTable, ALateOverrideOnAnEmptySlotLeavesNothingToBootSoTheCallerStaysInTheBootloader) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, false)).status, Status::Ok);
  });
  rig.reboot([&](auto& engine) {
    ASSERT_TRUE(engine.auto_boot_ready());
    engine.use_other_slot();
    EXPECT_TRUE(engine.other_slot_selected());
    EXPECT_FALSE(engine.auto_boot_ready());
  });
}

TEST(UartBootloaderTable, TakingTheOverrideTwiceChangesNothingFurther) {
  auto rig = TableRig{};
  install_both(rig);
  rig.reboot([&](auto& engine) {
    engine.use_other_slot();
    engine.use_other_slot();
    EXPECT_EQ(engine.commit_auto_boot(), kFlashXipBase + 0x20000u);  // not flipped back to the active slot
  });
}

TEST(UartBootloaderTable, TheOverrideDoesNothingWithoutATableOrASecondSlot) {
  MockTransport transport;
  SimulatedFlash<256u * 1024u> flash;
  SlotBootActions actions;
  UartBootloaderEngine engine(transport, flash, actions, std::span<const Slot>{kTableSlots}, 0u);
  engine.use_other_slot();  // no table: the slots are fixed by the caller
  EXPECT_FALSE(engine.other_slot_selected());
}

TEST(UartBootloaderTable, ABootCommandSpendsATrialBoot) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(0u, true)).status, Status::Ok);
    EXPECT_EQ(read_table(rig, engine).slots[0].boots_left, kDefaultTrialBoots);
    EXPECT_EQ(rig.send(engine, Command::Boot).status, Status::Ok);
    EXPECT_EQ(rig.actions.booted_base, kFlashXipBase + 0x10000u);
    EXPECT_EQ(read_table(rig, engine).slots[0].boots_left, kDefaultTrialBoots - 1u);
  });
}

TEST(UartBootloaderTable, WithoutATableTheNewCommandsAreUnknown) {
  MockTransport transport;
  SimulatedFlash<128u * 1024u> flash;
  MockBootActions actions;
  UartBootloaderEngine engine(transport, flash, actions, kLegacyAppOffset);
  for (const auto cmd : {Command::Table, Command::Activate, Command::Confirm, Command::Rollback}) {
    EXPECT_EQ(send_and_recv(engine, transport, cmd, 1u).status, Status::UnknownCommand);
  }
}

}  // namespace

// ---- relocatable images -------------------------------------------------------------------------------------------

namespace {

TEST(Relocate, AddsTheDeltaToEachListedWordAndNothingElse) {
  auto page = std::array<std::uint8_t, 256>{};
  write_u32_le(&page[0], 0x10010101u);
  write_u32_le(&page[8], 0x10010200u);
  write_u32_le(&page[252], 0x10010FFFu);
  write_u32_le(&page[4], 0x11111111u);
  const auto offsets = std::array<std::uint16_t, 3>{0u, 8u, 252u};
  ASSERT_TRUE(relocate_page(page, offsets, 0x000F8000u));
  EXPECT_EQ(read_u32_le(&page[0]), 0x10108101u);
  EXPECT_EQ(read_u32_le(&page[8]), 0x10108200u);
  EXPECT_EQ(read_u32_le(&page[252]), 0x10108FFFu);
  EXPECT_EQ(read_u32_le(&page[4]), 0x11111111u);
}

TEST(Relocate, AnInvalidOffsetChangesNothing) {
  auto page = std::array<std::uint8_t, 256>{};
  write_u32_le(&page[0], 5u);
  for (const auto bad : {std::uint16_t{2u}, std::uint16_t{253u}, std::uint16_t{256u}, std::uint16_t{1000u}}) {
    const auto offsets = std::array<std::uint16_t, 2>{0u, bad};
    EXPECT_FALSE(relocate_page(page, offsets, 100u));
    EXPECT_EQ(read_u32_le(&page[0]), 5u) << bad;
  }
}

TEST(Relocate, WrapsLikeThe32BitHardwareAndHandlesNegativeDeltas) {
  auto page = std::array<std::uint8_t, 256>{};
  write_u32_le(&page[0], 0x10108000u);
  ASSERT_TRUE(relocate_page(page, std::array<std::uint16_t, 1>{0u}, static_cast<std::uint32_t>(-0xF8000)));
  EXPECT_EQ(read_u32_le(&page[0]), 0x10010000u);
}

// One 256-byte page of "image" linked for slot 0's address: a Thumb pointer, a data pointer and a constant.
std::vector<std::uint8_t> relocs_request(std::uint32_t link_base, std::initializer_list<std::uint16_t> offsets) {
  auto payload = std::vector<std::uint8_t>(4u + 2u * offsets.size());
  write_u32_le(&payload[0], link_base);
  auto i = std::size_t{0u};
  for (const auto offset : offsets) {
    write_u16_le(&payload[4u + 2u * i++], offset);
  }
  return payload;
}

TEST(UartBootloaderTable, ARelocatedInstallLandsInTheOtherSlotWithItsAddressesMoved) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    pick_slot(rig, engine, 1u);  // slot B at 0x20000; the image below is linked for slot A at 0x10000
    constexpr auto kLinkBase = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);

    auto page = std::vector<std::uint8_t>(4u + 256u, 0x11u);
    write_u32_le(&page[0], 0u);
    write_u32_le(&page[4], 0x20040000u);         // initial SP: not an address in flash, not relocated
    write_u32_le(&page[8], kLinkBase + 0x101u);  // reset vector (Thumb): relocated
    write_u32_le(&page[12], kLinkBase + 0x80u);  // a pointer into the image: relocated
    ASSERT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase, {4u, 8u})).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);

    const auto stored = rig.flash.read_view(0x20000u, 256u);
    EXPECT_EQ(read_u32_le(&stored[0]), 0x20040000u);
    EXPECT_EQ(read_u32_le(&stored[4]), kFlashXipBase + 0x20000u + 0x101u);
    EXPECT_EQ(read_u32_le(&stored[8]), kFlashXipBase + 0x20000u + 0x80u);
  });
}

TEST(UartBootloaderTable, TheRelocationListAppliesToTheNextWriteOnly) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    pick_slot(rig, engine, 1u);
    constexpr auto kLinkBase = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);
    auto page = std::vector<std::uint8_t>(4u + 256u, 0u);
    write_u32_le(&page[4], kLinkBase + 0x40u);

    ASSERT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase, {0u})).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);  // consumes the list
    write_u32_le(&page[0], 256u);
    ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);  // second page: unrelocated
    EXPECT_EQ(read_u32_le(rig.flash.read_view(0x20000u + 256u, 4u).data()), kLinkBase + 0x40u);

    // Any other command in between drops the list.
    write_u32_le(&page[0], 512u);
    ASSERT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase, {0u})).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Ping).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);
    EXPECT_EQ(read_u32_le(rig.flash.read_view(0x20000u + 512u, 4u).data()), kLinkBase + 0x40u);
  });
}

TEST(UartBootloaderTable, BadRelocationRequestsAreRefusedBeforeAnythingIsProgrammed) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    pick_slot(rig, engine, 1u);
    constexpr auto kLinkBase = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
    EXPECT_EQ(rig.send(engine, Command::Relocs, std::vector<std::uint8_t>{1u, 2u}).status, Status::InvalidLength);
    EXPECT_EQ(rig.send(engine, Command::Relocs, std::vector<std::uint8_t>(4u + 3u, 0u)).status,
              Status::InvalidLength);  // an odd number of offset bytes
    EXPECT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase + 4u, {0u})).status,
              Status::InvalidAlignment);  // a link base that is not sector aligned
    // An offset outside the page is only noticed at the Write, which then programs nothing.
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase, {254u})).status, Status::Ok);
    const auto programs = rig.flash.program_count();
    EXPECT_EQ(rig.send(engine, Command::Write, std::vector<std::uint8_t>(4u + 256u, 0u)).status,
              Status::InvalidAlignment);
    EXPECT_EQ(rig.flash.program_count(), programs);
  });
}

TEST(UartBootloaderTable, ARejectedWriteStillConsumesTheRelocationList) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    pick_slot(rig, engine, 1u);
    constexpr auto kLinkBase = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);

    ASSERT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase, {0u})).status, Status::Ok);
    EXPECT_EQ(rig.send(engine, Command::Write, std::vector<std::uint8_t>{1u, 2u}).status, Status::InvalidLength);
    auto page = std::vector<std::uint8_t>(4u + 256u, 0u);
    write_u32_le(&page[4], kLinkBase + 0x40u);
    ASSERT_EQ(rig.send(engine, Command::Write, page).status, Status::Ok);
    // The list was dropped with the rejected Write, so the pointer is stored as sent.
    EXPECT_EQ(read_u32_le(rig.flash.read_view(0x20000u, 4u).data()), kLinkBase + 0x40u);
  });
}

TEST(UartBootloaderTable, RelocationOffsetsInsideThePaddingOfAShortPageAreRefused) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    pick_slot(rig, engine, 1u);
    constexpr auto kLinkBase = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;
    auto erase = std::array<std::uint8_t, 8>{};
    write_u32_le(&erase[4], 4096u);
    ASSERT_EQ(rig.send(engine, Command::Erase, erase).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Relocs, relocs_request(kLinkBase, {64u})).status, Status::Ok);
    auto page = std::vector<std::uint8_t>(4u + 16u, 0u);  // only 16 bytes of image
    const auto programs = rig.flash.program_count();
    EXPECT_EQ(rig.send(engine, Command::Write, page).status, Status::InvalidAlignment);
    EXPECT_EQ(rig.flash.program_count(), programs);
  });
}

TEST(UartBootloaderTable, VerifyRecordsTheLinkBaseAndBuildIdInTheTable) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    install(rig, engine, 0x10000u);  // an 8-byte Verify: no link base known
    EXPECT_EQ(read_table(rig, engine).slots[0].image_size, 256u);
    EXPECT_EQ(rig.store->record().slots[0].link_base, 0u);

    auto verify = std::array<std::uint8_t, 16>{};
    write_u32_le(&verify[0], 256u);
    write_u32_le(&verify[4], crc32(rig.flash.read_view(0x10000u, 256u)));
    write_u32_le(&verify[8], 0x10010000u);
    write_u32_le(&verify[12], 0xB01DFACEu);
    ASSERT_EQ(rig.send(engine, Command::Verify, verify).status, Status::Ok);
    EXPECT_EQ(rig.store->record().slots[0].link_base, 0x10010000u);
    EXPECT_EQ(rig.store->record().slots[0].build_id, 0xB01DFACEu);
    EXPECT_EQ(rig.send(engine, Command::Verify, std::array<std::uint8_t, 12>{}).status, Status::InvalidLength);
  });
}

}  // namespace

// ---- signed installs ----------------------------------------------------------------------------------------------

namespace {

#include "TestSignedFixture.inc"

constexpr auto kSignedPageBytes = std::size_t{256u};

// Drives the host side of a signed install into slot B; `mutate` may break one step. Returns the last reply.
struct SignedInstall {
  TableRig& rig;
  std::vector<std::uint8_t> prefix{kFixturePrefix.begin(), kFixturePrefix.end()};
  std::vector<std::uint8_t> signature{kFixtureSignature.begin(), kFixtureSignature.end()};
  std::vector<std::uint8_t> image{kFixtureImage.begin(), kFixtureImage.end()};

  template <typename EngineT>
  void erase(EngineT& engine) {
    auto request = std::array<std::uint8_t, 8>{};
    write_u32_le(&request[4], 4096u);
    ASSERT_EQ(rig.send(engine, Command::Erase, request).status, Status::Ok);
  }

  template <typename EngineT>
  DecodedResponse page(EngineT& engine, std::size_t index, bool with_relocs = true,
                       std::uint32_t link_base = kFixtureLinkBase) {
    const auto offset = index * kSignedPageBytes;
    const auto length = std::min(kSignedPageBytes, image.size() - offset);
    if (with_relocs) {
      auto list = std::vector<std::uint8_t>(4u);
      write_u32_le(list.data(), link_base);
      for (const auto reloc : kFixtureRelocs) {
        if (reloc >= offset && reloc < offset + kSignedPageBytes) {
          list.resize(list.size() + 2u);
          write_u16_le(&list[list.size() - 2u], static_cast<std::uint16_t>(reloc - offset));
        }
      }
      if (list.size() > 4u) {
        const auto reply = rig.send(engine, Command::Relocs, list);
        if (reply.status != Status::Ok) {
          return reply;
        }
      }
    }
    auto payload = std::vector<std::uint8_t>(4u + length);
    write_u32_le(payload.data(), static_cast<std::uint32_t>(offset));
    std::copy_n(image.begin() + static_cast<std::ptrdiff_t>(offset), length, payload.begin() + 4);
    return rig.send(engine, Command::Write, payload);
  }

  template <typename EngineT>
  DecodedResponse verify(EngineT& engine, std::uint32_t link_base = kFixtureLinkBase,
                         std::uint32_t build_id = kFixtureBuildId, std::size_t size = kFixtureImage.size()) {
    auto request = std::array<std::uint8_t, 16>{};
    write_u32_le(&request[0], static_cast<std::uint32_t>(size));
    // The slot holds the relocated image: slot B is 0x10000 above the link base.
    auto relocated = std::vector<std::uint8_t>{};
    relocated.assign(image.begin(), image.end());
    for (const auto reloc : kFixtureRelocs) {
      write_u32_le(&relocated[reloc], read_u32_le(&relocated[reloc]) + 0x10000u);
    }
    write_u32_le(&request[4], crc32(std::span{relocated}.first(size)));
    write_u32_le(&request[8], link_base);
    write_u32_le(&request[12], build_id);
    return rig.send(engine, Command::Verify, request);
  }

  template <typename EngineT>
  void send_all_pages(EngineT& engine) {
    for (auto i = std::size_t{0u}; i * kSignedPageBytes < image.size(); ++i) {
      ASSERT_EQ(page(engine, i).status, Status::Ok) << i;
    }
  }
};

template <typename Fn>
void with_signing_engine(TableRig& rig, bool require, Fn&& body) {
  rig.reboot([&](auto& engine) {
    engine.set_signing_key(kFixtureKey, require);
    pick_slot(rig, engine, 1u);
    body(engine);
  });
}

TEST(UartBootloaderSigned, AGoodSignedInstallBecomesWrittenInTheRelocatedSlot) {
  auto rig = TableRig{};
  with_signing_engine(rig, true, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.send_all_pages(engine);
    ASSERT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::Ok);
    ASSERT_EQ(job.verify(engine).status, Status::Ok);
    const auto reply = rig.send(engine, Command::Table);
    EXPECT_EQ(reply.payload[kTableReplyHeaderBytes + kTableReplyEntryBytes],
              static_cast<std::uint8_t>(SlotState::Written));
    // The reset vector in flash points into slot B, as sent plus the distance between the slots.
    EXPECT_EQ(read_u32_le(rig.flash.read_view(0x20000u, 8u).data() + 4u), kFlashXipBase + 0x20000u + 0x41u);
  });
}

TEST(UartBootloaderSigned, OldVersionsAreRefusedOnlyWhereNothingUnsignedGetsIn) {
  for (const auto require : {false, true}) {
    auto rig = TableRig{};
    auto next = rig.store->record();
    next.min_version = kFixtureAppVersion + 1u;
    ASSERT_TRUE(rig.store->commit(next));
    with_signing_engine(rig, require, [&](auto& engine) {
      auto job = SignedInstall{rig};
      job.erase(engine);
      EXPECT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, require ? Status::TooOld : Status::Ok);
      EXPECT_EQ(job.page(engine, 0).status, require ? Status::NotSigned : Status::Ok);
    });
  }
}

TEST(UartBootloaderSigned, AVersionConfirmedDuringTheInstallCounts) {
  auto rig = TableRig{};
  auto next = rig.store->record();  // slot A holds a trial of a newer version
  ASSERT_EQ(mark_written(next, 0u, 100u, 1u, 0u, 0u, kFixtureAppVersion + 1u), TableError::None);
  next.slots[0].state = SlotState::Trial;
  next.slots[0].boots_left = 3u;
  ASSERT_TRUE(rig.store->commit(next));
  with_signing_engine(rig, true, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Confirm).status, Status::Ok);
    job.send_all_pages(engine);
    ASSERT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::Ok);
    EXPECT_EQ(job.verify(engine).status, Status::TooOld);
  });
}

TEST(UartBootloaderSigned, OnlyAVerifiedImageHasAVersionAndKeepsIt) {
  const auto version_of_slot_b = [](TableRig& rig, auto& engine) {
    const auto reply = rig.send(engine, Command::Table, std::array<std::uint8_t, 1>{1u});
    return read_u32_le(&reply.payload[kTableReplyHeaderBytes + 2u * kTableReplyEntryBytes + 4u]);
  };
  auto rig = TableRig{};
  with_signing_engine(rig, false, [&](auto& engine) {
    auto job = SignedInstall{rig};
    // A header that nothing was checked against says nothing about the unsigned image after it.
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.erase(engine);
    job.send_all_pages(engine);
    ASSERT_EQ(job.verify(engine).status, Status::Ok);
    EXPECT_EQ(version_of_slot_b(rig, engine), 0u);

    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.send_all_pages(engine);
    ASSERT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::Ok);
    ASSERT_EQ(job.verify(engine).status, Status::Ok);
    EXPECT_EQ(version_of_slot_b(rig, engine), kFixtureAppVersion);
    pick_slot(rig, engine, 1u);  // ends the signed session
    ASSERT_EQ(job.verify(engine).status, Status::Ok);
    EXPECT_EQ(version_of_slot_b(rig, engine), kFixtureAppVersion);
    // Another size is another image, and nobody signed that one.
    ASSERT_EQ(job.verify(engine, kFixtureLinkBase, kFixtureBuildId, kFixtureImage.size() - 4u).status, Status::Ok);
    EXPECT_EQ(version_of_slot_b(rig, engine), 0u);
  });
}

TEST(UartBootloaderSigned, TheTableTellsTheVersionsOnlyToWhoAsks) {
  auto rig = TableRig{};
  with_signing_engine(rig, true, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.send_all_pages(engine);
    ASSERT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::Ok);
    ASSERT_EQ(job.verify(engine).status, Status::Ok);
    ASSERT_EQ(rig.send(engine, Command::Activate, activate_payload(1u, false)).status, Status::Ok);

    const auto old = rig.send(engine, Command::Table);
    const auto old_size = kTableReplyHeaderBytes + 2u * kTableReplyEntryBytes;
    ASSERT_EQ(old.payload.size(), old_size);
    const auto reply = rig.send(engine, Command::Table, std::array<std::uint8_t, 1>{1u});
    ASSERT_EQ(reply.payload.size(), old_size + 3u * kTableReplyVersionBytes);
    EXPECT_EQ(read_u32_le(&reply.payload[old_size]), 0u);
    EXPECT_EQ(read_u32_le(&reply.payload[old_size + 4u]), kFixtureAppVersion);
    EXPECT_EQ(read_u32_le(&reply.payload[old_size + 8u]), kFixtureAppVersion);
  });
}

TEST(UartBootloaderSigned, WithoutAKeyTheSignedCommandsDoNotExist) {
  auto rig = TableRig{};
  rig.reboot([&](auto& engine) {
    EXPECT_EQ(rig.send(engine, Command::SignedBegin, std::vector<std::uint8_t>(64u, 0u)).status,
              Status::UnknownCommand);
    EXPECT_EQ(rig.send(engine, Command::Signature, std::vector<std::uint8_t>(64u, 0u)).status, Status::UnknownCommand);
  });
}

TEST(UartBootloaderSigned, ABootloaderThatRequiresSignaturesWritesNothingElse) {
  auto rig = TableRig{};
  with_signing_engine(rig, true, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    EXPECT_EQ(job.page(engine, 0, false).status, Status::NotSigned);  // no SignedBegin
    auto verify = std::array<std::uint8_t, 8>{};
    write_u32_le(&verify[0], 256u);
    EXPECT_EQ(rig.send(engine, Command::Verify, verify).status, Status::NotSigned);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.send_all_pages(engine);
    ASSERT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::Ok);
    EXPECT_EQ(job.page(engine, 0, false).status, Status::NotSigned);  // the signature no longer vouches for more data
    EXPECT_EQ(job.verify(engine).status, Status::NotSigned);
  });
}

TEST(UartBootloaderSigned, AnImageThatChangedAfterSigningIsRefusedAndNeverBecomesWritten) {
  for (const auto victim : {std::size_t{0u}, std::size_t{9u}, std::size_t{300u}, std::size_t{599u}}) {
    auto rig = TableRig{};
    with_signing_engine(rig, true, [&](auto& engine) {
      auto job = SignedInstall{rig};
      job.image[victim] ^= 0x01u;
      job.erase(engine);
      ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
      job.send_all_pages(engine);
      EXPECT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::BadSignature) << victim;
      EXPECT_NE(job.verify(engine).status, Status::Ok)
          << victim;  // Verify then fails: the CRC differs or it is out of sequence
      const auto reply = rig.send(engine, Command::Table);
      EXPECT_NE(reply.payload[kTableReplyHeaderBytes + kTableReplyEntryBytes],
                static_cast<std::uint8_t>(SlotState::Written));
    });
  }
}

TEST(UartBootloaderSigned, TheHeaderMustNameThisBootloadersKeyAndBeWellFormed) {
  auto rig = TableRig{};
  with_signing_engine(rig, false, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    for (const auto byte :
         {std::size_t{8}, std::size_t{0}, std::size_t{4}, std::size_t{6}, std::size_t{7}, std::size_t{40}}) {
      auto prefix = job.prefix;
      prefix[byte] ^= 0x01u;
      EXPECT_EQ(rig.send(engine, Command::SignedBegin, prefix).status, Status::BadSignature) << byte;
    }
    auto oversized = job.prefix;
    write_u32_le(&oversized[12], 0x20000u);  // image larger than the slot
    EXPECT_EQ(rig.send(engine, Command::SignedBegin, oversized).status, Status::OutOfBounds);
    EXPECT_EQ(rig.send(engine, Command::SignedBegin, std::vector<std::uint8_t>(63u, 0u)).status, Status::InvalidLength);
  });
}

TEST(UartBootloaderSigned, PagesMustArriveInOrderAndWholeExceptTheLast) {
  auto rig = TableRig{};
  with_signing_engine(rig, false, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    EXPECT_EQ(job.page(engine, 1).status, Status::BadState);  // skipping page 0 ends the session
    EXPECT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::NotSigned);

    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    ASSERT_EQ(job.page(engine, 0).status, Status::Ok);
    EXPECT_EQ(job.page(engine, 0).status, Status::BadState);  // the same page twice

    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    auto short_page = std::vector<std::uint8_t>(4u + 100u, 0u);
    EXPECT_EQ(rig.send(engine, Command::Write, short_page).status, Status::BadState);  // short but not last
  });
}

TEST(UartBootloaderSigned, TheRelocationsThatWereSignedAreTheOnesThatMustBeSent) {
  auto rig = TableRig{};
  with_signing_engine(rig, false, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    // Pages sent without their relocation lists: the count does not add up.
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    for (auto i = std::size_t{0u}; i < 3u; ++i) {
      ASSERT_EQ(job.page(engine, i, false).status, Status::Ok);
    }
    EXPECT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::NotSigned);

    // A list for another link base is refused when its page arrives.
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    EXPECT_EQ(job.page(engine, 0, true, kFixtureLinkBase + 0x1000u).status, Status::BadState);
  });
}

TEST(UartBootloaderSigned, VerifyMustDescribeTheImageThatWasSigned) {
  for (auto which = 0; which < 3; ++which) {
    auto rig = TableRig{};
    with_signing_engine(rig, true, [&](auto& engine) {
      auto job = SignedInstall{rig};
      job.erase(engine);
      ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
      job.send_all_pages(engine);
      ASSERT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::Ok);
      const auto reply = which == 0   ? job.verify(engine, kFixtureLinkBase + 0x1000u)
                         : which == 1 ? job.verify(engine, kFixtureLinkBase, kFixtureBuildId + 1u)
                                      : job.verify(engine, kFixtureLinkBase, kFixtureBuildId, 512u);
      EXPECT_EQ(reply.status, Status::BadState) << which;
      EXPECT_EQ(job.verify(engine).status, Status::Ok);  // the right description still works
    });
  }
}

TEST(UartBootloaderSigned, UnsignedCodeCannotBeBootedByHalfStartingAnInstall) {
  auto rig = TableRig{};
  with_signing_engine(rig, true, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    ASSERT_EQ(job.page(engine, 0).status, Status::Ok);  // a page with a sane vector table, signature never checked
    EXPECT_EQ(rig.send(engine, Command::Boot).status, Status::NotSigned);
    EXPECT_EQ(rig.actions.boot_count, 0);
  });
}

TEST(UartBootloaderSigned, FlashThatWasNotErasedCannotHoldAnImageThatDiffersFromTheSignedOne) {
  auto rig = TableRig{};
  with_signing_engine(rig, false, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    auto junk = std::vector<std::uint8_t>(4u + kSignedPageBytes, 0x00u);  // programmed zeros: bits cannot come back
    ASSERT_EQ(rig.send(engine, Command::Write, junk).status, Status::Ok);
    // The genuine signed install, without erasing first: page 0 would read back as (junk AND image).
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    EXPECT_EQ(job.page(engine, 0).status, Status::FlashFailed);
    EXPECT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::NotSigned);
  });
}

TEST(UartBootloaderSigned, AnEraseOrAnotherSlotEndsTheSession) {
  auto rig = TableRig{};
  with_signing_engine(rig, true, [&](auto& engine) {
    auto job = SignedInstall{rig};
    job.erase(engine);
    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.send_all_pages(engine);
    pick_slot(rig, engine, 0u);
    pick_slot(rig, engine, 1u);
    EXPECT_EQ(rig.send(engine, Command::Signature, job.signature).status, Status::NotSigned);

    ASSERT_EQ(rig.send(engine, Command::SignedBegin, job.prefix).status, Status::Ok);
    job.erase(engine);
    EXPECT_EQ(job.page(engine, 0).status, Status::NotSigned);
  });
}

}  // namespace
