#ifndef CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP
#define CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP

#include <algorithm>
#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/boot/Layout.hpp"
#include "rp2040/boot/Relocate.hpp"
#include "rp2040/boot/Sha256.hpp"
#include "rp2040/boot/Signing.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Bootrom.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Scb.hpp"

// Framed binary UART bootloader protocol & engine for RP2040.
//
// Flash layout: see rp2040/boot/Layout.hpp (bootloader, slot table, application slots A and B).
//
// Frame format (all multi-byte fields little-endian):
//   [0x52, 0x50, cmd_or_status(u8), seq(u8), len(u16), payload(len bytes), crc32(u32)]
//   crc32 is standard IEEE 802.3 CRC32 (poly 0xEDB88320, matches Python zlib.crc32)
//   computed over [cmd_or_status, seq, len_lo, len_hi, payload...].

namespace rp2040::boot {

inline constexpr std::uint8_t kFrameMagic0 = 0x52u;    // 'R'
inline constexpr std::uint8_t kFrameMagic1 = 0x50u;    // 'P'
inline constexpr std::uint32_t kProtocolVersion = 2u;  // 2: slot table commands (Table, Activate, Confirm, Rollback)

inline constexpr std::uintptr_t kAppXipBase = hal::kFlashXipBase + kAppFlashOffset;
inline constexpr std::uint32_t kAppMaxSize = hal::kFlashSizeBytes - kAppFlashOffset;

inline constexpr std::uintptr_t kSramBase = 0x20000000u;
inline constexpr std::uintptr_t kSramEnd = 0x20042000u;

// The Table reply: a fixed header and one entry per table slot.
inline constexpr std::size_t kTableReplyHeaderBytes = 8u;
inline constexpr std::size_t kTableReplyEntryBytes = 28u;
inline constexpr std::size_t kTableReplyVersionBytes = 4u;  // per slot, and once more for min_version
inline constexpr std::size_t kTableReplyBytes = kTableReplyHeaderBytes +
                                                kTableMaxSlots * (kTableReplyEntryBytes + kTableReplyVersionBytes) +
                                                kTableReplyVersionBytes;

// Largest response payload (the Table reply or the fault report).
inline constexpr std::size_t kMaxResponsePayloadSize =
    kTableReplyBytes > kFaultReportBytes ? kTableReplyBytes : kFaultReportBytes;

// Maximum payload: WRITE carries 4-byte offset + 256-byte flash page = 260 bytes.
inline constexpr std::size_t kMaxPayloadSize = 4u + hal::kFlashPageSize;

enum class Command : std::uint8_t {
  Ping = 0x01u,
  Erase = 0x02u,  // payload: [offset u32, size u32] and an optional flags byte (0x01: allow erasing a protected slot)
  Write = 0x03u,
  Verify = 0x04u,
  Boot = 0x05u,
  Bootsel = 0x06u,
  Fault = 0x07u,  // reply payload: the last HardFault (kFaultReportBytes bytes), or empty if there is none
  Slot = 0x08u,   // payload: slot index (u8). Makes it the target of Ping/Erase/Write/Verify/Boot and replies
                  // [slot count, slot base, slot size] (u32 each); an index past the last slot is OutOfBounds.

  // Slot table commands (a bootloader built with a slot table; others answer UnknownCommand).
  // Table, reply: [active u8, fallback u8 (0xFF none), slot count u8, 0, seq u32], then per slot [state u8,
  // boots_left u8, 0, 0, offset, size, image_size, image_crc, link_base, build_id (u32 each)]. With the payload [1] the
  // reply goes on with the version of each slot's image and the highest confirmed version (u32 each). A bootloader that
  // knows no versions ignores the payload.
  Table = 0x09u,
  Activate = 0x0Au,  // payload: [slot u8, trial u8]. A Written or Confirmed slot becomes the one to boot.
  Confirm = 0x0Bu,   // the active Trial slot becomes Confirmed
  Rollback = 0x0Cu,  // the Confirmed fallback becomes active again

  // Relocatable images (.rpimg): payload [link_base u32][word offsets u16 x n, n <= 64]. The offsets are byte offsets
  // of the address words inside the NEXT Write's page; that page gets (slot base - link_base) added to each of them
  // before it is programmed. The list applies to one Write only (any other command drops it).
  Relocs = 0x0Du,

  // Signed images (a bootloader given a key with set_signing_key; others answer UnknownCommand). The host sends
  //   SignedBegin  the first 64 bytes of the .rpimg header (magic, sizes, link base, key id ...)
  //   Write / Relocs  the image page by page, in order, as for any relocatable install
  //   Signature    the 64-byte Ed25519 signature
  //   Verify       as always; it needs the same size, link base and build id as the header
  // The device hashes what it receives (the pages as sent, the relocation offsets as absolute image offsets) and checks
  // SHA-256(header prefix || SHA-256(image) || SHA-256(relocation offsets)) against the signature. A slot only becomes
  // Written through a Verify that follows a good Signature, and a bootloader that requires signatures refuses to write
  // anything else.
  SignedBegin = 0x0Eu,
  Signature = 0x0Fu,
};

enum class Status : std::uint8_t {
  Ok = 0x00u,
  BadCrc = 0x01u,
  UnknownCommand = 0x02u,
  InvalidLength = 0x03u,
  InvalidAlignment = 0x04u,
  OutOfBounds = 0x05u,
  FlashFailed = 0x06u,
  CrcMismatch = 0x07u,
  InvalidApp = 0x08u,
  SlotBusy = 0x09u,     // the slot is the running image / the only rollback target (Erase flag 0x01 forces it)
  BadState = 0x0Au,     // the slot is not in a state that allows this (Activate of an Empty slot, Confirm of a Bad one)
  NoFallback = 0x0Bu,   // Rollback with no Confirmed slot to return to
  TableFailed = 0x0Cu,  // the slot table could not be written
  NotSigned = 0x0Du,    // this bootloader only installs signed images (or a signed install is out of sequence)
  BadSignature = 0x0Eu,  // wrong key id, malformed header, or the signature does not verify
  TooOld = 0x0Fu,        // a newer version has been confirmed, and this bootloader only installs signed images
};

// Validates the Cortex-M0+ initial vector table entries [MSP, Reset_Handler] of an app slot.
[[nodiscard]] constexpr bool is_valid_app_header(std::uint32_t initial_sp, std::uint32_t reset_handler,
                                                 std::uintptr_t app_xip_base = kAppXipBase,
                                                 std::uint32_t app_max_size = kAppMaxSize) noexcept {
  if (initial_sp < kSramBase || initial_sp > kSramEnd || (initial_sp & 0x7u) != 0u) {
    return false;
  }
  if ((reset_handler & 1u) == 0u) {
    return false;  // Cortex-M0+ requires Thumb bit set.
  }
  const std::uintptr_t entry = reset_handler & ~std::uintptr_t{1u};
  return (entry >= app_xip_base) && (entry < (app_xip_base + app_max_size));
}

// Tears down NVIC/SysTick, sets SCB.VTOR to `app_xip_base`, loads MSP, and branches to Reset_Handler.
[[noreturn]] inline void chainload_app(std::uintptr_t app_xip_base = kAppXipBase) noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("cpsid i" ::: "memory");

  // Disable and clear all NVIC interrupts so the app starts in a clean hardware state.
  auto& nvic = regs::svd::nvic();
  nvic.clear_enable_mask(0xffffffffu);
  nvic.clear_pending_mask(0xffffffffu);

  // Stop SysTick if active (PPB SYST_CSR at 0xE000E010).
  *reinterpret_cast<volatile std::uint32_t*>(0xE000E010u) = 0u;

  // Point VTOR at the application vector table.
  regs::svd::scb().vtor.write_raw(static_cast<std::uint32_t>(app_xip_base));
  asm volatile("dsb\n\tisb" ::: "memory");

  const auto* vec = reinterpret_cast<const volatile std::uint32_t*>(app_xip_base);
  const std::uint32_t app_sp = vec[0];
  const std::uint32_t app_reset = vec[1];

  asm volatile(
      "msr msp, %0\n\t"
      "cpsie i\n\t"
      "bx %1\n\t"
      :
      : "r"(app_sp), "r"(app_reset)
      : "memory");
#else
  (void)app_xip_base;
#endif
  while (true) {
  }
}

struct HardwareBootActions {
  [[noreturn]] void boot_app(std::uintptr_t app_xip_base) const noexcept { chainload_app(app_xip_base); }
  [[noreturn]] void enter_bootsel() const noexcept { hal::bootrom::reset_usb_boot(); }
};

// Streaming UART bootloader protocol state machine (powered by boost::ext::sml).
// Parameterized over:
//   - Transport: provides `void write_bytes(std::span<const std::uint8_t>)` and `void flush()`
//   - FlashBackend: provides `erase(offset, size)`, `program(offset, span)`, `read_view(offset, size)`, `kTotalSize`
//   - Actions: provides `void boot_app(std::uintptr_t app_xip_base)` (or `void boot_app()` for a single slot) and
//     `void enter_bootsel()`
template <typename Transport, typename FlashBackend, typename Actions = HardwareBootActions>
class UartBootloaderEngine {
 public:
  // One slot: from `app_flash_offset` to the end of flash.
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions,
                       std::uint32_t app_flash_offset = kAppFlashOffset) noexcept
      : ctx_{transport, flash, actions, app_flash_offset,
             (FlashBackend::kTotalSize > app_flash_offset) ? (FlashBackend::kTotalSize - app_flash_offset) : 0u},
        sm_{ctx_} {
    ctx_.slots[0] = Slot{ctx_.app_offset, ctx_.app_max_size};
  }

  // Several slots (at most kMaxSlots, ignoring the rest); `initial` is the one the host talks to until it picks another
  // with the Slot command (an index past the last slot falls back to slot 0).
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions, std::span<const Slot> slots,
                       std::size_t initial = 0u) noexcept
      : ctx_{transport, flash, actions, 0u, 0u}, sm_{ctx_} {
    ctx_.slot_count = slots.size() < kMaxSlots ? slots.size() : kMaxSlots;
    for (auto i = std::size_t{0u}; i < ctx_.slot_count; ++i) {
      ctx_.slots[i] = slots[i];
    }
    select_slot(ctx_, initial < ctx_.slot_count ? initial : 0u);
  }

  // With a slot table: geometry and states come from `table` (already loaded or formatted). The engine boots what the
  // table says (see plan_boot): `boot_other` instead targets the slot that is not active, once, without touching the
  // table (the GP15 override; use_other_slot() does the same later, while the boot window is still open). Host commands
  // then keep the table up to date (Erase empties a slot, Verify marks it Written, Activate / Confirm / Rollback change
  // the state machine) and refuse to overwrite the running image.
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions, SlotTableStore<FlashBackend>& table,
                       bool boot_other = false) noexcept
      : ctx_{transport, flash, actions, 0u, 0u}, sm_{ctx_} {
    ctx_.table = &table;
    const auto& rec = table.record();
    ctx_.slot_count = rec.slot_count < kMaxSlots ? rec.slot_count : kMaxSlots;
    for (auto i = std::size_t{0u}; i < ctx_.slot_count; ++i) {
      ctx_.slots[i] = Slot{rec.slots[i].offset, rec.slots[i].size};
    }
    select_slot(ctx_, rec.active);
    if (boot_other && ctx_.slot_count > 1u) {
      use_other_slot();
      return;
    }
    ctx_.plan = plan_boot(rec, [this](std::size_t index) noexcept { return image_ok(ctx_, index); });
    ctx_.plan_applies = true;
    ctx_.auto_ready = ctx_.plan.slot != kNoSlot;
    if (ctx_.auto_ready) {
      select_slot(ctx_, ctx_.plan.slot);
    }
  }

  // The GP15 override: the slot that is not active becomes the one that boots, once, without touching the table (no
  // trial boot is spent and nothing is rolled back). Callable at any point before the automatic boot, and again with no
  // further effect; it does nothing without a table or a second slot. Whether the other slot holds an image that can
  // boot shows in auto_boot_ready(): when it does not, the caller should stay in the bootloader, as it does at
  // power-up.
  void use_other_slot() noexcept {
    if (ctx_.table == nullptr || ctx_.slot_count < 2u) {
      return;
    }
    const auto other = (static_cast<std::size_t>(ctx_.table->record().active) + 1u) % ctx_.slot_count;
    select_slot(ctx_, other);
    ctx_.plan_applies = false;
    ctx_.auto_ready = image_ok(ctx_, other);
    ctx_.other_slot = true;
  }

  // Whether the override is in effect (use_other_slot() was called, or the engine was built with `boot_other`).
  [[nodiscard]] bool other_slot_selected() const noexcept { return ctx_.other_slot; }

  // Makes this bootloader check signed images (SignedBegin / Signature) against `key`. With `require_signed` it
  // refuses to write anything that is not signed with it. The key is copied.
  void set_signing_key(std::span<const std::uint8_t, ed25519::kPublicKeyBytes> key, bool require_signed) noexcept {
    for (auto i = std::size_t{0u}; i < key.size(); ++i) {
      ctx_.signing_key[i] = key[i];
    }
    ctx_.key_id = key_id_of(key);
    ctx_.signing = true;
    ctx_.require_signed = require_signed;
  }

  // Whether power-up should boot on its own: the table's choice has a bootable image (without a table: the target
  // slot has one).
  [[nodiscard]] bool auto_boot_ready() const noexcept {
    return ctx_.table != nullptr ? ctx_.auto_ready : has_valid_app_in(ctx_);
  }

  // Applies the table's decision for an automatic boot (spends a trial boot, or records a rollback) and returns the
  // address to boot. A table that cannot be written does not stop the boot.
  [[nodiscard]] std::uintptr_t commit_auto_boot() noexcept {
    if (ctx_.table != nullptr && ctx_.plan_applies && ctx_.plan.changed) {
      // If the record cannot be written the boot goes ahead anyway: refusing would turn a flash fault into a brick.
      (void)ctx_.table->commit(ctx_.plan.next);
      ctx_.plan.changed = false;
    }
    return target_base();
  }

  // Whether the target slot holds a bootable image.
  [[nodiscard]] bool has_valid_app() const noexcept { return has_valid_app_in(ctx_); }

  // Flash address (XIP) of the target slot, i.e. what `Boot` would start.
  [[nodiscard]] std::uintptr_t target_base() const noexcept { return hal::kFlashXipBase + ctx_.app_offset; }

  // True once at least one valid authenticated frame has been received from the host.
  [[nodiscard]] bool host_synced() const noexcept { return ctx_.host_synced; }

  // Feeds one received UART byte into the frame parser. Returns true when a full frame was processed.
  bool feed_byte(std::uint8_t byte) noexcept {
    ctx_.frame_done = false;
    sm_.process_event(RxByte{byte});
    return ctx_.frame_done;
  }

 private:
  struct WaitMagic0 {};
  struct WaitMagic1 {};
  struct ReadHeader {};
  struct ReadBodyAndCrc {};

  struct RxByte {
    std::uint8_t byte = 0u;
  };

  struct Context {
    Transport& transport;
    FlashBackend& flash;
    Actions& actions;
    std::uint32_t app_offset = kAppFlashOffset;  // the target slot
    std::uint32_t app_max_size = kAppMaxSize;
    std::array<Slot, kMaxSlots> slots{};
    std::size_t slot_count = 1u;
    std::size_t target = 0u;
    SlotTableStore<FlashBackend>* table = nullptr;
    BootPlan plan{};
    bool plan_applies = false;  // `plan` is the table's decision for an automatic boot (not the GP15 override)
    bool auto_ready = false;
    bool other_slot = false;  // the GP15 override is in effect

    bool host_synced = false;
    bool frame_done = false;
    std::uint16_t rx_payload_len = 0u;
    std::size_t rx_expected_total = 0u;
    std::size_t rx_pos = 0u;
    std::array<std::uint8_t, 4u + kMaxPayloadSize + 4u> rx_body{};

    // Pending relocation list for the next Write (see Command::Relocs).
    bool relocs_pending = false;
    std::uint32_t reloc_link_base = 0u;
    std::size_t reloc_count = 0u;
    std::array<std::uint16_t, kMaxPageRelocs> relocs{};

    // Signed installs (see Command::SignedBegin).
    bool signing = false;
    bool require_signed = false;
    std::array<std::uint8_t, ed25519::kPublicKeyBytes> signing_key{};
    std::uint32_t key_id = 0u;
    enum class Auth : std::uint8_t { None, Hashing, Verified };
    Auth auth = Auth::None;
    std::array<std::uint8_t, 64> auth_prefix{};  // the header bytes the digest covers
    std::uint32_t auth_size = 0u;
    std::uint32_t auth_reloc_count = 0u;
    std::uint32_t auth_link_base = 0u;
    std::uint32_t auth_build_id = 0u;
    std::uint32_t auth_app_version = 0u;
    std::uint32_t hashed_bytes = 0u;
    std::uint32_t hashed_relocs = 0u;
    std::uint32_t next_reloc_min = 0u;  // the next relocation offset must be at least this (strictly ascending)
    Sha256 image_hash{};
    Sha256 reloc_hash{};
  };

  static Status map_flash_error(hal::FlashError err) noexcept {
    switch (err) {
      case hal::FlashError::UnalignedOffset:
      case hal::FlashError::UnalignedSize:
        return Status::InvalidAlignment;
      case hal::FlashError::OutOfBounds:
        return Status::OutOfBounds;
      case hal::FlashError::RomLookupFailed:
        return Status::FlashFailed;
    }
    return Status::FlashFailed;
  }

  static Status map_table_error(TableError err) noexcept {
    switch (err) {
      case TableError::None:
        return Status::Ok;
      case TableError::BadSlot:
        return Status::OutOfBounds;
      case TableError::Busy:
        return Status::SlotBusy;
      case TableError::BadState:
        return Status::BadState;
      case TableError::NoFallback:
        return Status::NoFallback;
    }
    return Status::BadState;
  }

  static void send_response(Context& ctx, Status status, std::uint8_t seq,
                            std::span<const std::uint8_t> payload) noexcept {
    auto frame = std::array<std::uint8_t, 2u + 4u + kMaxResponsePayloadSize + 4u>{};
    const auto len = payload.size();
    frame[0] = kFrameMagic0;
    frame[1] = kFrameMagic1;
    frame[2] = static_cast<std::uint8_t>(status);
    frame[3] = seq;
    write_u16_le(&frame[4], static_cast<std::uint16_t>(len));
    for (std::size_t i = 0u; i < len; ++i) {
      frame[6u + i] = payload[i];
    }
    const auto computed_crc = crc32({&frame[2], 4u + len});
    write_u32_le(&frame[6u + len], computed_crc);
    ctx.transport.write_bytes({frame.data(), 10u + len});
  }

  static void process_frame(Context& ctx) noexcept {
    const auto data_len = 4u + static_cast<std::size_t>(ctx.rx_payload_len);
    const auto expected_crc = read_u32_le(&ctx.rx_body[data_len]);
    const auto actual_crc = crc32({ctx.rx_body.data(), data_len});
    const auto seq = ctx.rx_body[1];

    if (actual_crc != expected_crc) {
      send_response(ctx, Status::BadCrc, seq, {});
      return;
    }

    ctx.host_synced = true;
    const auto cmd = static_cast<Command>(ctx.rx_body[0]);
    if (cmd != Command::Relocs && cmd != Command::Write) {
      ctx.relocs_pending = false;  // a relocation list belongs to the Write that follows it, nothing else
    }
    const auto payload = std::span<const std::uint8_t>{&ctx.rx_body[4], ctx.rx_payload_len};

    switch (cmd) {
      case Command::Ping:
        handle_ping(ctx, seq);
        return;
      case Command::Erase:
        handle_erase(ctx, seq, payload);
        return;
      case Command::Write:
        handle_write(ctx, seq, payload);
        return;
      case Command::Verify:
        handle_verify(ctx, seq, payload);
        return;
      case Command::Boot:
        handle_boot(ctx, seq);
        return;
      case Command::Bootsel:
        handle_bootsel(ctx, seq);
        return;
      case Command::Fault:
        handle_fault(ctx, seq);
        return;
      case Command::Slot:
        handle_slot(ctx, seq, payload);
        return;
      case Command::Relocs:
        handle_relocs(ctx, seq, payload);
        return;
      case Command::SignedBegin:
        if (ctx.signing) {
          handle_signed_begin(ctx, seq, payload);
          return;
        }
        break;
      case Command::Signature:
        if (ctx.signing) {
          handle_signature(ctx, seq, payload);
          return;
        }
        break;
      case Command::Table:
      case Command::Activate:
      case Command::Confirm:
      case Command::Rollback:
        if (ctx.table != nullptr) {
          handle_table_command(ctx, cmd, seq, payload);
          return;
        }
        break;
    }
    send_response(ctx, Status::UnknownCommand, seq, {});
  }

  static void handle_ping(Context& ctx, std::uint8_t seq) noexcept {
    auto info = std::array<std::uint8_t, 20>{};
    write_u32_le(&info[0], kProtocolVersion);
    write_u32_le(&info[4], static_cast<std::uint32_t>(hal::kFlashXipBase + ctx.app_offset));
    write_u32_le(&info[8], ctx.app_max_size);
    write_u32_le(&info[12], hal::kFlashPageSize);
    write_u32_le(&info[16], hal::kFlashSectorSize);
    send_response(ctx, Status::Ok, seq, info);
  }

  static void select_slot(Context& ctx, std::size_t index) noexcept {
    ctx.auth = Context::Auth::None;  // a signed install belongs to the slot it began in
    ctx.target = index;
    ctx.app_offset = ctx.slots[index].offset;
    ctx.app_max_size = ctx.slots[index].size;
  }

  static void handle_slot(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 1u) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    if (payload[0] >= ctx.slot_count) {
      send_response(ctx, Status::OutOfBounds, seq, {});
      return;
    }
    select_slot(ctx, payload[0]);
    auto info = std::array<std::uint8_t, 12>{};
    write_u32_le(&info[0], static_cast<std::uint32_t>(ctx.slot_count));
    write_u32_le(&info[4], static_cast<std::uint32_t>(hal::kFlashXipBase + ctx.app_offset));
    write_u32_le(&info[8], ctx.app_max_size);
    send_response(ctx, Status::Ok, seq, info);
  }

  // Reports the HardFault the previous application ended in, if `Actions` can tell (`fault_report()`); empty if none.
  static void handle_fault(Context& ctx, std::uint8_t seq) noexcept {
    auto bytes = std::array<std::uint8_t, kFaultReportBytes>{};
    if constexpr (requires(Actions& actions) { actions.fault_report(); }) {
      if (const auto report = ctx.actions.fault_report(); report.has_value()) {
        write_fault_bytes(*report, bytes);
        send_response(ctx, Status::Ok, seq, bytes);
        return;
      }
    }
    send_response(ctx, Status::Ok, seq, {});
  }

  static void handle_erase(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    ctx.auth = Context::Auth::None;
    if (payload.size() != 8u && payload.size() != 9u) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto rel_offset = read_u32_le(&payload[0]);
    const auto size = read_u32_le(&payload[4]);
    const auto force = payload.size() == 9u && (payload[8] & 0x01u) != 0u;
    if (rel_offset > ctx.app_max_size || size > (ctx.app_max_size - rel_offset)) {
      send_response(ctx, Status::OutOfBounds, seq, {});
      return;
    }
    // The slot stops being a valid image before its first sector is erased, so a power cut mid-erase never leaves a
    // Written / Confirmed slot with half an image.
    if (const auto status = empty_target(ctx, force); status != Status::Ok) {
      send_response(ctx, status, seq, {});
      return;
    }
    // A new image makes the old crash report meaningless (only once the request is known to be in range).
    if constexpr (requires(Actions& actions) { actions.clear_fault(); }) {
      ctx.actions.clear_fault();
    }
    const auto res = ctx.flash.erase(ctx.app_offset + rel_offset, size);
    if (!res) {
      send_response(ctx, map_flash_error(res.error()), seq, {});
      return;
    }
    send_response(ctx, Status::Ok, seq, {});
  }

  static void handle_relocs(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    ctx.relocs_pending = false;
    if (payload.size() < 4u || (payload.size() - 4u) % 2u != 0u || (payload.size() - 4u) / 2u > kMaxPageRelocs) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto link_base = read_u32_le(&payload[0]);
    if ((link_base % hal::kFlashSectorSize) != 0u) {
      send_response(ctx, Status::InvalidAlignment, seq, {});
      return;
    }
    ctx.reloc_link_base = link_base;
    ctx.reloc_count = (payload.size() - 4u) / 2u;
    for (auto i = std::size_t{0u}; i < ctx.reloc_count; ++i) {
      ctx.relocs[i] = read_u16_le(&payload[4u + 2u * i]);
    }
    ctx.relocs_pending = true;
    send_response(ctx, Status::Ok, seq, {});
  }

  // SignedBegin: the first 64 bytes of the .rpimg header. Everything the device will hash and apply is pinned down here
  // (size, relocation count, link base, build id), so the pages that follow can be checked as they arrive.
  [[nodiscard]] static bool fits(const SignedHeader& header, std::uint32_t max_size) noexcept {
    return header.image_size != 0u && header.image_size <= max_size && header.reloc_count <= header.image_size / 4u &&
           (header.link_base % hal::kFlashSectorSize) == 0u;
  }

  static void handle_signed_begin(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    ctx.auth = Context::Auth::None;
    if (payload.size() != ctx.auth_prefix.size()) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto header = parse_signed_header(std::span<const std::uint8_t, kSignedPrefixBytes>{payload});
    if (!header.has_value() || header->key_id != ctx.key_id) {
      send_response(ctx, Status::BadSignature, seq, {});
      return;
    }
    if (!fits(*header, ctx.app_max_size)) {
      send_response(ctx, Status::OutOfBounds, seq, {});
      return;
    }
    // Without require_signed anything can be installed unsigned, so refusing an old image would protect nothing.
    if (ctx.require_signed && ctx.table != nullptr && !is_new_enough(ctx.table->record(), header->app_version)) {
      send_response(ctx, Status::TooOld, seq, {});
      return;
    }
    for (auto i = std::size_t{0u}; i < payload.size(); ++i) {
      ctx.auth_prefix[i] = payload[i];
    }
    ctx.auth_size = header->image_size;
    ctx.auth_reloc_count = header->reloc_count;
    ctx.auth_link_base = header->link_base;
    ctx.auth_build_id = header->build_id;
    ctx.auth_app_version = header->app_version;
    ctx.hashed_bytes = 0u;
    ctx.hashed_relocs = 0u;
    ctx.next_reloc_min = 0u;
    ctx.image_hash = Sha256{};
    ctx.reloc_hash = Sha256{};
    ctx.auth = Context::Auth::Hashing;
    send_response(ctx, Status::Ok, seq, {});
  }

  // Whether a Write fits the signed install in progress: the next page in order, whole unless it is the last, and its
  // relocations (if any) are for the link base the header names and ascend across the whole image.
  [[nodiscard]] static bool auth_accepts_write(const Context& ctx, std::uint32_t rel_offset, std::size_t chunk_len,
                                               bool relocate) noexcept {
    if (rel_offset != ctx.hashed_bytes || chunk_len > ctx.auth_size - rel_offset) {
      return false;
    }
    if (chunk_len != hal::kFlashPageSize && chunk_len != ctx.auth_size - rel_offset) {
      return false;  // only the last page may be short
    }
    if (!relocate) {
      return true;
    }
    if (ctx.reloc_link_base != ctx.auth_link_base || ctx.reloc_count > ctx.auth_reloc_count - ctx.hashed_relocs) {
      return false;
    }
    auto minimum = static_cast<std::uint64_t>(ctx.next_reloc_min);
    for (auto i = std::size_t{0u}; i < ctx.reloc_count; ++i) {
      const auto offset = static_cast<std::uint64_t>(rel_offset) + ctx.relocs[i];
      if (offset < minimum) {
        return false;
      }
      minimum = offset + 1u;
    }
    return true;
  }

  static void hash_write(Context& ctx, std::uint32_t rel_offset, std::span<const std::uint8_t> chunk,
                         bool relocate) noexcept {
    ctx.image_hash.update(chunk);
    ctx.hashed_bytes += static_cast<std::uint32_t>(chunk.size());
    if (!relocate) {
      return;
    }
    for (auto i = std::size_t{0u}; i < ctx.reloc_count; ++i) {
      auto word = std::array<std::uint8_t, 4>{};
      const auto offset = rel_offset + ctx.relocs[i];
      write_u32_le(word.data(), offset);
      ctx.reloc_hash.update(word);
      ctx.next_reloc_min = offset + 1u;
    }
    ctx.hashed_relocs += static_cast<std::uint32_t>(ctx.reloc_count);
  }

  // Signature: the whole image has arrived; check the signature over what the device hashed on the way.
  static void handle_signature(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != ed25519::kSignatureBytes) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    if (ctx.auth != Context::Auth::Hashing || ctx.hashed_bytes != ctx.auth_size ||
        ctx.hashed_relocs != ctx.auth_reloc_count) {
      ctx.auth = Context::Auth::None;
      send_response(ctx, Status::NotSigned, seq, {});  // out of sequence, or not all of the image was sent
      return;
    }
    auto outer = Sha256{};
    outer.update(ctx.auth_prefix);
    outer.update(ctx.image_hash.finish());
    outer.update(ctx.reloc_hash.finish());
    const auto digest = outer.finish();
    const auto good = ed25519::verify(ctx.signing_key, digest, std::span<const std::uint8_t, 64>{payload});
    ctx.auth = good ? Context::Auth::Verified : Context::Auth::None;
    send_response(ctx, good ? Status::Ok : Status::BadSignature, seq, {});
  }

  static void handle_write(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    const auto relocate = ctx.relocs_pending;
    ctx.relocs_pending = false;  // the list belongs to this Write, whether or not it succeeds
    if (payload.size() < 5u || payload.size() > (4u + hal::kFlashPageSize)) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto rel_offset = read_u32_le(&payload[0]);
    const auto data = payload.subspan(4u);
    auto status = admit_write(ctx, rel_offset, data.size(), relocate);
    if (status == Status::Ok) {
      status = program_page(ctx, rel_offset, data, relocate);
      if (status != Status::Ok) {
        ctx.auth = Context::Auth::None;
      }
    }
    send_response(ctx, status, seq, {});
  }

  // Ok if a Write there can go ahead: inside the slot, part of a signed install if it has to be, and the slot Empty.
  [[nodiscard]] static Status admit_write(Context& ctx, std::uint32_t rel_offset, std::size_t chunk_len,
                                          bool relocate) noexcept {
    if ((rel_offset & (hal::kFlashPageSize - 1u)) != 0u) {
      return Status::InvalidAlignment;
    }
    if (rel_offset > ctx.app_max_size || hal::kFlashPageSize > (ctx.app_max_size - rel_offset)) {
      return Status::OutOfBounds;
    }
    if (ctx.require_signed && ctx.auth != Context::Auth::Hashing) {
      ctx.auth = Context::Auth::None;
      return Status::NotSigned;
    }
    if (ctx.auth == Context::Auth::Verified) {
      ctx.auth = Context::Auth::None;  // more data after the signature was checked: it no longer vouches for the slot
    }
    if (ctx.auth == Context::Auth::Hashing && !auth_accepts_write(ctx, rel_offset, chunk_len, relocate)) {
      ctx.auth = Context::Auth::None;
      return Status::BadState;
    }
    return empty_target(ctx, false);
  }

  // Programming over a slot that holds an image would AND the new bits into it while the table still calls it
  // Written / Confirmed: the slot becomes Empty first (a normal install erases first, so this is already so).
  [[nodiscard]] static Status empty_target(Context& ctx, bool force) noexcept {
    if (ctx.table == nullptr) {
      return Status::Ok;
    }
    auto next = ctx.table->record();
    if (const auto err = begin_rewrite(next, static_cast<std::uint8_t>(ctx.target), force); err != TableError::None) {
      return map_table_error(err);
    }
    if (!(next == ctx.table->record()) && !ctx.table->commit(next)) {
      return Status::TableFailed;
    }
    return Status::Ok;
  }

  [[nodiscard]] static Status program_page(Context& ctx, std::uint32_t rel_offset, std::span<const std::uint8_t> data,
                                           bool relocate) noexcept {
    // Copy into an SRAM page buffer padded with 0xFF (unprogrammed NOR flash state).
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    page.fill(0xFFu);
    for (std::size_t i = 0u; i < data.size(); ++i) {
      page[i] = data[i];
    }

    if (relocate) {
      const auto delta = static_cast<std::uint32_t>(hal::kFlashXipBase + ctx.app_offset) - ctx.reloc_link_base;
      if (!relocate_page(std::span{page}.first(data.size()), {ctx.relocs.data(), ctx.reloc_count}, delta)) {
        return Status::InvalidAlignment;
      }
    }
    if (ctx.auth == Context::Auth::Hashing) {
      hash_write(ctx, rel_offset, data, relocate);
    }

    const auto res = ctx.flash.program(ctx.app_offset + rel_offset, page);
    if (!res) {
      return map_flash_error(res.error());
    }
    if (ctx.auth == Context::Auth::Hashing) {
      // Programming only clears bits: over a page that was not erased the flash holds (old AND new), which is not what
      // was signed. Read the page back so the slot provably holds exactly the signed (relocated) bytes.
      const auto stored = ctx.flash.read_view(ctx.app_offset + rel_offset, data.size());
      if (stored.size() != data.size() || !std::equal(stored.begin(), stored.end(), page.begin())) {
        return Status::FlashFailed;
      }
    }
    return Status::Ok;
  }

  // Records the image in the slot table, if there is one. False if the table could not be written.
  [[nodiscard]] static bool remember_written(Context& ctx, std::uint32_t size, std::uint32_t crc,
                                             std::uint32_t link_base, std::uint32_t build_id) noexcept {
    if (ctx.table == nullptr) {
      return true;
    }
    auto next = ctx.table->record();
    // Verifying an image that is Written already does not make it another one.
    const auto& now = next.slots[ctx.target];
    const auto same = now.state == SlotState::Written && now.image_size == size && now.image_crc == crc;
    const auto is_signed = ctx.auth == Context::Auth::Verified;
    const auto app_version = is_signed ? ctx.auth_app_version : same ? now.app_version : 0u;
    const auto marked =
        mark_written(next, static_cast<std::uint8_t>(ctx.target), size, crc, link_base, build_id, app_version);
    return marked != TableError::None || next == ctx.table->record() || ctx.table->commit(next);
  }

  // [size, crc] and optionally [link_base, build_id], which the slot table remembers for the image.
  struct VerifyRequest {
    std::uint32_t size;
    std::uint32_t crc;
    std::uint32_t link_base;
    std::uint32_t build_id;
    bool is_long;
  };

  [[nodiscard]] static VerifyRequest read_verify_request(std::span<const std::uint8_t> payload) noexcept {
    const auto is_long = payload.size() == 16u;
    return {.size = read_u32_le(&payload[0]),
            .crc = read_u32_le(&payload[4]),
            .link_base = is_long ? read_u32_le(&payload[8]) : 0u,
            .build_id = is_long ? read_u32_le(&payload[12]) : 0u,
            .is_long = is_long};
  }

  [[nodiscard]] static bool is_signed_image(const Context& ctx, const VerifyRequest& request) noexcept {
    return request.is_long && request.size == ctx.auth_size && request.link_base == ctx.auth_link_base &&
           request.build_id == ctx.auth_build_id;
  }

  // Ok if the image may be taken, should its CRC be right.
  [[nodiscard]] static Status admit_verify(const Context& ctx, const VerifyRequest& request) noexcept {
    if (request.size == 0u || request.size > ctx.app_max_size) {
      return Status::OutOfBounds;
    }
    if (ctx.require_signed && ctx.auth != Context::Auth::Verified) {
      return Status::NotSigned;
    }
    if (ctx.auth == Context::Auth::Verified && !is_signed_image(ctx, request)) {
      return Status::BadState;
    }
    // Checked again: a Confirm or an Activate since SignedBegin may have raised min_version.
    if (ctx.require_signed && ctx.table != nullptr && !is_new_enough(ctx.table->record(), ctx.auth_app_version)) {
      return Status::TooOld;
    }
    return Status::Ok;
  }

  static void handle_verify(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 8u && payload.size() != 16u) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto request = read_verify_request(payload);
    if (const auto status = admit_verify(ctx, request); status != Status::Ok) {
      send_response(ctx, status, seq, {});
      return;
    }
    const auto actual_crc = crc32(ctx.flash.read_view(ctx.app_offset, request.size));
    auto crc_reply = std::array<std::uint8_t, 4>{};
    write_u32_le(crc_reply.data(), actual_crc);
    if (actual_crc != request.crc) {
      send_response(ctx, Status::CrcMismatch, seq, crc_reply);
      return;
    }
    if (!remember_written(ctx, request.size, actual_crc, request.link_base, request.build_id)) {
      send_response(ctx, Status::TableFailed, seq, {});
      return;
    }
    send_response(ctx, Status::Ok, seq, crc_reply);
  }

  // Only a slot the table calls installed (Verify makes it Written, and only after a good signature): a half written
  // one is Empty, whatever its vector table looks like.
  [[nodiscard]] static bool target_is_installed(const Context& ctx) noexcept {
    return ctx.table != nullptr && ctx.table->record().slots[ctx.target].state != SlotState::Empty &&
           ctx.table->record().slots[ctx.target].state != SlotState::Bad;
  }

  // Booting the active Trial slot by hand spends a trial boot like a power-up would.
  static void spend_trial_boot(Context& ctx) noexcept {
    if (ctx.table == nullptr) {
      return;
    }
    auto next = ctx.table->record();
    auto& entry = next.slots[ctx.target];
    if (ctx.target == next.active && entry.state == SlotState::Trial && entry.boots_left > 0u) {
      --entry.boots_left;
      (void)ctx.table->commit(next);
    }
  }

  static void handle_boot(Context& ctx, std::uint8_t seq) noexcept {
    if (ctx.require_signed && !target_is_installed(ctx)) {
      send_response(ctx, Status::NotSigned, seq, {});
      return;
    }
    if (!has_valid_app_in(ctx)) {
      send_response(ctx, Status::InvalidApp, seq, {});
      return;
    }
    spend_trial_boot(ctx);
    send_response(ctx, Status::Ok, seq, {});
    ctx.transport.flush();
    if constexpr (requires(Actions& actions, std::uintptr_t base) { actions.boot_app(base); }) {
      ctx.actions.boot_app(static_cast<std::uintptr_t>(hal::kFlashXipBase + ctx.app_offset));
    } else {
      ctx.actions.boot_app();
    }
  }

  static void handle_bootsel(Context& ctx, std::uint8_t seq) noexcept {
    send_response(ctx, Status::Ok, seq, {});
    ctx.transport.flush();
    ctx.actions.enter_bootsel();
  }

  [[nodiscard]] static bool has_valid_app_in(const Context& ctx) noexcept { return image_ok(ctx, ctx.target); }

  // Whether slot `index` starts with a sane vector table (initial SP in SRAM, Thumb reset vector inside the slot).
  [[nodiscard]] static bool image_ok(const Context& ctx, std::size_t index) noexcept {
    if (index >= ctx.slot_count) {
      return false;
    }
    const auto& slot = ctx.slots[index];
    const auto hdr = ctx.flash.read_view(slot.offset, 8u);
    if (hdr.size() < 8u) {
      return false;
    }
    const auto sp = read_u32_le(&hdr[0]);
    const auto reset_vec = read_u32_le(&hdr[4]);
    return is_valid_app_header(sp, reset_vec, hal::kFlashXipBase + slot.offset, slot.size);
  }

  [[nodiscard]] static Status activate_slot(const Context& ctx, TableRecord& next,
                                            std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 2u) {
      return Status::InvalidLength;
    }
    if (payload[1] > 1u) {
      return Status::BadState;
    }
    if (!image_ok(ctx, payload[0])) {
      return payload[0] >= ctx.slot_count ? Status::OutOfBounds : Status::InvalidApp;
    }
    return map_table_error(activate(next, payload[0], payload[1] == 1u));
  }

  static void handle_table_command(Context& ctx, Command cmd, std::uint8_t seq,
                                   std::span<const std::uint8_t> payload) noexcept {
    auto next = ctx.table->record();
    auto status = Status::Ok;
    switch (cmd) {
      case Command::Table:
        send_table(ctx, seq, payload.size() == 1u && payload[0] == 1u);
        return;
      case Command::Activate:
        status = activate_slot(ctx, next, payload);
        break;
      case Command::Confirm:
        status = map_table_error(confirm(next));
        break;
      default:  // Rollback
        status = map_table_error(rollback(next));
        break;
    }
    if (status != Status::Ok) {
      send_response(ctx, status, seq, {});
      return;
    }
    if (!(next == ctx.table->record()) && !ctx.table->commit(next)) {
      send_response(ctx, Status::TableFailed, seq, {});
      return;
    }
    send_response(ctx, Status::Ok, seq, {});
  }

  static void send_table(Context& ctx, std::uint8_t seq, bool with_versions) noexcept {
    const auto& rec = ctx.table->record();
    auto reply = std::array<std::uint8_t, kTableReplyBytes>{};
    reply[0] = rec.active;
    reply[1] = rec.fallback;
    reply[2] = rec.slot_count;
    write_u32_le(&reply[4], rec.seq);
    for (auto i = std::size_t{0u}; i < rec.slot_count; ++i) {
      auto* p = &reply[kTableReplyHeaderBytes + i * kTableReplyEntryBytes];
      const auto& slot = rec.slots[i];
      p[0] = static_cast<std::uint8_t>(slot.state);
      p[1] = slot.boots_left;
      write_u32_le(p + 4, slot.offset);
      write_u32_le(p + 8, slot.size);
      write_u32_le(p + 12, slot.image_size);
      write_u32_le(p + 16, slot.image_crc);
      write_u32_le(p + 20, slot.link_base);
      write_u32_le(p + 24, slot.build_id);
    }
    auto size = kTableReplyHeaderBytes + rec.slot_count * kTableReplyEntryBytes;
    if (with_versions) {
      for (auto i = std::size_t{0u}; i < rec.slot_count; ++i, size += kTableReplyVersionBytes) {
        write_u32_le(&reply[size], rec.slots[i].app_version);
      }
      write_u32_le(&reply[size], rec.min_version);
      size += kTableReplyVersionBytes;
    }
    send_response(ctx, Status::Ok, seq, std::span<const std::uint8_t>{reply.data(), size});
  }

  struct RxTransitionTable {
    auto operator()() const noexcept {
      using namespace boost::sml;

      constexpr auto wait_magic0 = state<WaitMagic0>;
      constexpr auto wait_magic1 = state<WaitMagic1>;
      constexpr auto read_header = state<ReadHeader>;
      constexpr auto read_body = state<ReadBodyAndCrc>;

      constexpr auto is_magic0 = [](const RxByte& ev) noexcept { return ev.byte == kFrameMagic0; };
      constexpr auto is_magic1 = [](const RxByte& ev) noexcept { return ev.byte == kFrameMagic1; };
      constexpr auto need_more_header = [](const Context& ctx) noexcept { return ctx.rx_pos < 3u; };
      constexpr auto header_len_invalid = [](const Context& ctx, const RxByte& ev) noexcept {
        if (ctx.rx_pos != 3u) {
          return false;
        }
        const auto len = static_cast<std::size_t>(ctx.rx_body[2]) | (static_cast<std::size_t>(ev.byte) << 8u);
        return len > kMaxPayloadSize;
      };
      constexpr auto need_more_body = [](const Context& ctx) noexcept {
        return (ctx.rx_pos + 1u) < ctx.rx_expected_total;
      };

      constexpr auto start_frame = [](Context& ctx) noexcept { ctx.rx_pos = 0u; };
      constexpr auto append_byte = [](Context& ctx, const RxByte& ev) noexcept { ctx.rx_body[ctx.rx_pos++] = ev.byte; };
      constexpr auto reject_invalid_len = [](Context& ctx, const RxByte& ev) noexcept {
        ctx.rx_body[ctx.rx_pos++] = ev.byte;
        send_response(ctx, Status::InvalidLength, ctx.rx_body[1], {});
        ctx.frame_done = true;
      };
      constexpr auto prepare_body = [](Context& ctx, const RxByte& ev) noexcept {
        ctx.rx_body[ctx.rx_pos++] = ev.byte;
        ctx.rx_payload_len = read_u16_le(&ctx.rx_body[2]);
        ctx.rx_expected_total = 4u + static_cast<std::size_t>(ctx.rx_payload_len) + 4u;
      };
      constexpr auto finish_frame = [](Context& ctx, const RxByte& ev) noexcept {
        ctx.rx_body[ctx.rx_pos++] = ev.byte;
        process_frame(ctx);
        ctx.frame_done = true;
      };

      // clang-format off
      return make_transition_table(
          *wait_magic0 + event<RxByte> [is_magic0]                                   = wait_magic1,

           wait_magic1 + event<RxByte> [is_magic1]             / start_frame         = read_header,
           wait_magic1 + event<RxByte> [is_magic0]                                   = wait_magic1,
           wait_magic1 + event<RxByte> [!is_magic0 && !is_magic1]                    = wait_magic0,

           read_header + event<RxByte> [need_more_header]      / append_byte,
           read_header + event<RxByte> [header_len_invalid]    / reject_invalid_len  = wait_magic0,
           read_header + event<RxByte>                         / prepare_body        = read_body,

           read_body   + event<RxByte> [need_more_body]        / append_byte,
           read_body   + event<RxByte>                         / finish_frame        = wait_magic0
      );
      // clang-format on
    }
  };

  Context ctx_;
  boost::sml::sm<RxTransitionTable> sm_;
};

}  // namespace rp2040::boot

#endif
