#ifndef CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP
#define CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP

#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/hal/Bootrom.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/regs/Nvic.hpp"

// Framed binary UART bootloader protocol & engine for RP2040.
//
// Flash layout (2 MB Pico Flash):
//   0x10000000 .. 0x10007FFF  (32 KB)   : UART Bootloader (boot2 + vectors + bootloader)
//   0x10008000 .. 0x101FFFFF  (2016 KB) : Application Slot (starts directly at app .vectors)
//
// Frame format (all multi-byte fields little-endian):
//   [0x52, 0x50, cmd_or_status(u8), seq(u8), len(u16), payload(len bytes), crc32(u32)]
//   crc32 is standard IEEE 802.3 CRC32 (poly 0xEDB88320, matches Python zlib.crc32)
//   computed over [cmd_or_status, seq, len_lo, len_hi, payload...].

namespace rp2040::boot {

inline constexpr std::uint8_t kFrameMagic0 = 0x52u;  // 'R'
inline constexpr std::uint8_t kFrameMagic1 = 0x50u;  // 'P'
inline constexpr std::uint32_t kProtocolVersion = 1u;

inline constexpr std::uint32_t kBootloaderSlotSize = 32u * 1024u;
inline constexpr std::uint32_t kAppFlashOffset = kBootloaderSlotSize;  // 0x00008000
inline constexpr std::uintptr_t kAppXipBase = hal::kFlashXipBase + kAppFlashOffset;
inline constexpr std::uint32_t kAppMaxSize = hal::kFlashSizeBytes - kAppFlashOffset;

// An application slot: where it starts in flash (offset from the XIP base) and how much room it has. Apps run in place
// from flash and are not position-independent, so an image is linked for exactly one slot (see rp2040_app.ld).
struct Slot {
  std::uint32_t offset = 0u;
  std::uint32_t size = 0u;
};

// The two default slots: A directly after the bootloader, B in the second megabyte. Both start on a sector boundary.
inline constexpr Slot kSlotA{kAppFlashOffset, 992u * 1024u};  // 0x10008000 .. 0x100FFFFF
inline constexpr Slot kSlotB{1024u * 1024u, 1024u * 1024u};   // 0x10100000 .. 0x101FFFFF
inline constexpr std::array<Slot, 2> kDefaultSlots{kSlotA, kSlotB};
inline constexpr std::size_t kMaxSlots = 4u;

inline constexpr std::uintptr_t kSramBase = 0x20000000u;
inline constexpr std::uintptr_t kSramEnd = 0x20042000u;

// Largest response payload (the fault report is the longest).
inline constexpr std::size_t kMaxResponsePayloadSize = kFaultReportBytes;

// Maximum payload: WRITE carries 4-byte offset + 256-byte flash page = 260 bytes.
inline constexpr std::size_t kMaxPayloadSize = 4u + hal::kFlashPageSize;

enum class Command : std::uint8_t {
  Ping = 0x01u,
  Erase = 0x02u,
  Write = 0x03u,
  Verify = 0x04u,
  Boot = 0x05u,
  Bootsel = 0x06u,
  Fault = 0x07u,  // reply payload: the last HardFault (kFaultReportBytes bytes), or empty if there is none
  Slot = 0x08u,   // payload: slot index (u8). Makes it the target of Ping/Erase/Write/Verify/Boot and replies
                  // [slot count, slot base, slot size] (u32 each); an index past the last slot is OutOfBounds.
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
};

// Standard IEEE 802.3 CRC32 (matches Python zlib.crc32 & Ethernet/ZIP).
[[nodiscard]] constexpr std::uint32_t crc32_update(std::uint32_t crc, std::span<const std::uint8_t> data) noexcept {
  crc = ~crc;
  for (const std::uint8_t byte : data) {
    crc ^= static_cast<std::uint32_t>(byte);
    for (int bit = 0; bit < 8; ++bit) {
      const std::uint32_t mask = -(crc & 1u);
      crc = (crc >> 1u) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

[[nodiscard]] constexpr std::uint32_t crc32(std::span<const std::uint8_t> data) noexcept {
  return crc32_update(0u, data);
}

[[nodiscard]] constexpr std::uint16_t read_u16_le(const std::uint8_t* p) noexcept {
  return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8u);
}

[[nodiscard]] constexpr std::uint32_t read_u32_le(const std::uint8_t* p) noexcept {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8u) |
         (static_cast<std::uint32_t>(p[2]) << 16u) | (static_cast<std::uint32_t>(p[3]) << 24u);
}

constexpr void write_u16_le(std::uint8_t* p, std::uint16_t v) noexcept {
  p[0] = static_cast<std::uint8_t>(v & 0xffu);
  p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
}

constexpr void write_u32_le(std::uint8_t* p, std::uint32_t v) noexcept {
  p[0] = static_cast<std::uint8_t>(v & 0xffu);
  p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
  p[2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
  p[3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
}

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
  auto& nvic = regs::nvic();
  nvic.clear_enable_mask(0xffffffffu);
  nvic.clear_pending_mask(0xffffffffu);

  // Stop SysTick if active (PPB SYST_CSR at 0xE000E010).
  *reinterpret_cast<volatile std::uint32_t*>(0xE000E010u) = 0u;

  // Point VTOR at the application vector table.
  regs::scb().vtor.write_raw(static_cast<std::uint32_t>(app_xip_base));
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

    bool host_synced = false;
    bool frame_done = false;
    std::uint16_t rx_payload_len = 0u;
    std::size_t rx_expected_total = 0u;
    std::size_t rx_pos = 0u;
    std::array<std::uint8_t, 4u + kMaxPayloadSize + 4u> rx_body{};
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
    if (payload.size() != 8u) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto rel_offset = read_u32_le(&payload[0]);
    const auto size = read_u32_le(&payload[4]);
    if (rel_offset > ctx.app_max_size || size > (ctx.app_max_size - rel_offset)) {
      send_response(ctx, Status::OutOfBounds, seq, {});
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

  static void handle_write(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() < 5u || payload.size() > (4u + hal::kFlashPageSize)) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto rel_offset = read_u32_le(&payload[0]);
    const auto chunk_len = payload.size() - 4u;
    if ((rel_offset & (hal::kFlashPageSize - 1u)) != 0u) {
      send_response(ctx, Status::InvalidAlignment, seq, {});
      return;
    }
    if (rel_offset > ctx.app_max_size || hal::kFlashPageSize > (ctx.app_max_size - rel_offset)) {
      send_response(ctx, Status::OutOfBounds, seq, {});
      return;
    }

    // Copy into an SRAM page buffer padded with 0xFF (unprogrammed NOR flash state).
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    page.fill(0xFFu);
    for (std::size_t i = 0u; i < chunk_len; ++i) {
      page[i] = payload[4u + i];
    }

    const auto res = ctx.flash.program(ctx.app_offset + rel_offset, page);
    if (!res) {
      send_response(ctx, map_flash_error(res.error()), seq, {});
      return;
    }
    send_response(ctx, Status::Ok, seq, {});
  }

  static void handle_verify(Context& ctx, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 8u) {
      send_response(ctx, Status::InvalidLength, seq, {});
      return;
    }
    const auto size = read_u32_le(&payload[0]);
    const auto expected_crc = read_u32_le(&payload[4]);
    if (size == 0u || size > ctx.app_max_size) {
      send_response(ctx, Status::OutOfBounds, seq, {});
      return;
    }
    const auto view = ctx.flash.read_view(ctx.app_offset, size);
    const auto actual_crc = crc32(view);
    auto crc_reply = std::array<std::uint8_t, 4>{};
    write_u32_le(crc_reply.data(), actual_crc);
    if (actual_crc != expected_crc) {
      send_response(ctx, Status::CrcMismatch, seq, crc_reply);
      return;
    }
    send_response(ctx, Status::Ok, seq, crc_reply);
  }

  static void handle_boot(Context& ctx, std::uint8_t seq) noexcept {
    if (!has_valid_app_in(ctx)) {
      send_response(ctx, Status::InvalidApp, seq, {});
      return;
    }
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

  [[nodiscard]] static bool has_valid_app_in(const Context& ctx) noexcept {
    const auto hdr = ctx.flash.read_view(ctx.app_offset, 8u);
    if (hdr.size() < 8u) {
      return false;
    }
    const auto sp = read_u32_le(&hdr[0]);
    const auto reset_vec = read_u32_le(&hdr[4]);
    return is_valid_app_header(sp, reset_vec, hal::kFlashXipBase + ctx.app_offset, ctx.app_max_size);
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
