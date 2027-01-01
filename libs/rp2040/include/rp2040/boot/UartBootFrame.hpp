#ifndef CONSULATE_RP2040_BOOT_UART_BOOT_FRAME_HPP
#define CONSULATE_RP2040_BOOT_UART_BOOT_FRAME_HPP

#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Flash.hpp"

// The frames of the UART bootloader protocol: the commands, the replies, and the reader that finds frames in a byte
// stream.
//
// Frame format (all multi-byte fields little-endian):
//   [0x52, 0x50, cmd_or_status(u8), seq(u8), len(u16), payload(len bytes), crc32(u32)]
//   crc32 is standard IEEE 802.3 CRC32 (poly 0xEDB88320, matches Python zlib.crc32)
//   computed over [cmd_or_status, seq, len_lo, len_hi, payload...].

namespace rp2040::boot {

inline constexpr std::uint8_t kFrameMagic0 = 0x52u;    // 'R'
inline constexpr std::uint8_t kFrameMagic1 = 0x50u;    // 'P'
inline constexpr std::uint32_t kProtocolVersion = 2u;  // 2: slot table commands (Table, Activate, Confirm, Rollback)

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

// Sends one reply frame.
template <typename Transport>
void send_frame(Transport& transport, Status status, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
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
  transport.write_bytes({frame.data(), 10u + len});
}

enum class FrameResult : std::uint8_t {
  Incomplete,
  Frame,      // the reader's command(), seq() and payload() are those of a whole frame; see is_intact()
  BadLength,  // a header with an impossible length; only seq() can be told
};

namespace detail {

struct WaitMagic0 {};
struct WaitMagic1 {};
struct ReadHeader {};
struct ReadBodyAndCrc {};

struct RxByte {
  std::uint8_t byte = 0u;
};

struct FrameContext {
  FrameResult result = FrameResult::Incomplete;
  std::uint16_t payload_len = 0u;
  std::size_t expected_total = 0u;
  std::size_t pos = 0u;
  std::array<std::uint8_t, 4u + kMaxPayloadSize + 4u> body{};
};

struct FrameTransitionTable {
  auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto wait_magic0 = state<WaitMagic0>;
    constexpr auto wait_magic1 = state<WaitMagic1>;
    constexpr auto read_header = state<ReadHeader>;
    constexpr auto read_body = state<ReadBodyAndCrc>;

    constexpr auto is_magic0 = [](const RxByte& ev) noexcept {
      return ev.byte == kFrameMagic0;
    };
    constexpr auto is_magic1 = [](const RxByte& ev) noexcept {
      return ev.byte == kFrameMagic1;
    };
    constexpr auto need_more_header = [](const FrameContext& ctx) noexcept {
      return ctx.pos < 3u;
    };
    constexpr auto header_len_invalid = [](const FrameContext& ctx, const RxByte& ev) noexcept {
      if (ctx.pos != 3u) {
        return false;
      }
      const auto len = static_cast<std::size_t>(ctx.body[2]) | (static_cast<std::size_t>(ev.byte) << 8u);
      return len > kMaxPayloadSize;
    };
    constexpr auto need_more_body = [](const FrameContext& ctx) noexcept {
      return (ctx.pos + 1u) < ctx.expected_total;
    };

    constexpr auto start_frame = [](FrameContext& ctx) noexcept {
      ctx.pos = 0u;
    };
    constexpr auto append_byte = [](FrameContext& ctx, const RxByte& ev) noexcept {
      ctx.body[ctx.pos++] = ev.byte;
    };
    constexpr auto reject_invalid_len = [](FrameContext& ctx, const RxByte& ev) noexcept {
      ctx.body[ctx.pos++] = ev.byte;
      ctx.result = FrameResult::BadLength;
    };
    constexpr auto prepare_body = [](FrameContext& ctx, const RxByte& ev) noexcept {
      ctx.body[ctx.pos++] = ev.byte;
      ctx.payload_len = read_u16_le(&ctx.body[2]);
      ctx.expected_total = 4u + static_cast<std::size_t>(ctx.payload_len) + 4u;
    };
    constexpr auto finish_frame = [](FrameContext& ctx, const RxByte& ev) noexcept {
      ctx.body[ctx.pos++] = ev.byte;
      ctx.result = FrameResult::Frame;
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

}  // namespace detail

// Finds the host's frames in the bytes that arrive (powered by boost::ext::sml).
class FrameReader {
 public:
  FrameReader() noexcept : sm_{ctx_} {}
  FrameReader(const FrameReader&) = delete;  // the state machine refers to ctx_
  FrameReader& operator=(const FrameReader&) = delete;

  FrameResult feed(std::uint8_t byte) noexcept {
    ctx_.result = FrameResult::Incomplete;
    sm_.process_event(detail::RxByte{byte});
    return ctx_.result;
  }

  // Whether the frame's CRC is right.
  [[nodiscard]] bool is_intact() const noexcept {
    const auto data_len = 4u + static_cast<std::size_t>(ctx_.payload_len);
    return crc32({ctx_.body.data(), data_len}) == read_u32_le(&ctx_.body[data_len]);
  }

  [[nodiscard]] Command command() const noexcept { return static_cast<Command>(ctx_.body[0]); }
  [[nodiscard]] std::uint8_t seq() const noexcept { return ctx_.body[1]; }
  [[nodiscard]] std::span<const std::uint8_t> payload() const noexcept { return {&ctx_.body[4], ctx_.payload_len}; }

 private:
  detail::FrameContext ctx_;
  boost::sml::sm<detail::FrameTransitionTable> sm_;
};

}  // namespace rp2040::boot

#endif
