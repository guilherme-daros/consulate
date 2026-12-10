#ifndef CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP
#define CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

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

inline constexpr std::uintptr_t kSramBase = 0x20000000u;
inline constexpr std::uintptr_t kSramEnd = 0x20042000u;

// Maximum payload: WRITE carries 4-byte offset + 256-byte flash page = 260 bytes.
inline constexpr std::size_t kMaxPayloadSize = 4u + hal::kFlashPageSize;

enum class Command : std::uint8_t {
  Ping = 0x01u,
  Erase = 0x02u,
  Write = 0x03u,
  Verify = 0x04u,
  Boot = 0x05u,
  Bootsel = 0x06u,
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
  [[noreturn]] void boot_app() const noexcept { chainload_app(kAppXipBase); }
  [[noreturn]] void enter_bootsel() const noexcept { hal::bootrom::reset_usb_boot(); }
};

// Streaming UART bootloader protocol state machine.
// Parameterized over:
//   - Transport: provides `void write_bytes(std::span<const std::uint8_t>)` and `void flush()`
//   - FlashBackend: provides `erase(offset, size)`, `program(offset, span)`, `read_view(offset, size)`, `kTotalSize`
//   - Actions: provides `void boot_app()` and `void enter_bootsel()`
template <typename Transport, typename FlashBackend, typename Actions = HardwareBootActions>
class UartBootloaderEngine {
 public:
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions,
                       std::uint32_t app_flash_offset = kAppFlashOffset) noexcept
      : transport_(transport),
        flash_(flash),
        actions_(actions),
        app_offset_(app_flash_offset),
        app_max_size_((FlashBackend::kTotalSize > app_flash_offset) ? (FlashBackend::kTotalSize - app_flash_offset)
                                                                    : 0u) {}

  [[nodiscard]] bool has_valid_app() const noexcept {
    const auto hdr = flash_.read_view(app_offset_, 8u);
    if (hdr.size() < 8u) {
      return false;
    }
    const std::uint32_t sp = read_u32_le(&hdr[0]);
    const std::uint32_t reset_vec = read_u32_le(&hdr[4]);
    return is_valid_app_header(sp, reset_vec, hal::kFlashXipBase + app_offset_, app_max_size_);
  }

  // True once at least one valid authenticated frame has been received from the host.
  [[nodiscard]] bool host_synced() const noexcept { return host_synced_; }

  // Feeds one received UART byte into the frame parser. Returns true when a full frame was processed.
  bool feed_byte(std::uint8_t byte) noexcept {
    switch (rx_state_) {
      case RxState::WaitMagic0:
        if (byte == kFrameMagic0) {
          rx_state_ = RxState::WaitMagic1;
        }
        return false;

      case RxState::WaitMagic1:
        if (byte == kFrameMagic1) {
          rx_pos_ = 0u;
          rx_state_ = RxState::ReadHeader;
        } else if (byte != kFrameMagic0) {
          rx_state_ = RxState::WaitMagic0;
        }
        return false;

      case RxState::ReadHeader:
        rx_body_[rx_pos_++] = byte;
        if (rx_pos_ == 4u) {
          rx_payload_len_ = read_u16_le(&rx_body_[2]);
          if (rx_payload_len_ > kMaxPayloadSize) {
            send_response(Status::InvalidLength, rx_body_[1], {});
            rx_state_ = RxState::WaitMagic0;
            return true;
          }
          rx_expected_total_ = 4u + static_cast<std::size_t>(rx_payload_len_) + 4u;
          rx_state_ = RxState::ReadBodyAndCrc;
        }
        return false;

      case RxState::ReadBodyAndCrc:
        rx_body_[rx_pos_++] = byte;
        if (rx_pos_ == rx_expected_total_) {
          process_frame();
          rx_state_ = RxState::WaitMagic0;
          return true;
        }
        return false;
    }
    return false;
  }

 private:
  enum class RxState : std::uint8_t {
    WaitMagic0,
    WaitMagic1,
    ReadHeader,
    ReadBodyAndCrc,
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

  void send_response(Status status, std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    std::array<std::uint8_t, 2u + 4u + 32u + 4u> frame{};
    const std::size_t len = payload.size();
    frame[0] = kFrameMagic0;
    frame[1] = kFrameMagic1;
    frame[2] = static_cast<std::uint8_t>(status);
    frame[3] = seq;
    write_u16_le(&frame[4], static_cast<std::uint16_t>(len));
    for (std::size_t i = 0u; i < len; ++i) {
      frame[6u + i] = payload[i];
    }
    const std::uint32_t computed_crc = crc32({&frame[2], 4u + len});
    write_u32_le(&frame[6u + len], computed_crc);
    transport_.write_bytes({frame.data(), 10u + len});
  }

  void process_frame() noexcept {
    const std::size_t data_len = 4u + static_cast<std::size_t>(rx_payload_len_);
    const std::uint32_t expected_crc = read_u32_le(&rx_body_[data_len]);
    const std::uint32_t actual_crc = crc32({rx_body_.data(), data_len});
    const std::uint8_t seq = rx_body_[1];

    if (actual_crc != expected_crc) {
      send_response(Status::BadCrc, seq, {});
      return;
    }

    host_synced_ = true;
    const auto cmd = static_cast<Command>(rx_body_[0]);
    const std::span<const std::uint8_t> payload{&rx_body_[4], rx_payload_len_};

    switch (cmd) {
      case Command::Ping:
        handle_ping(seq);
        return;
      case Command::Erase:
        handle_erase(seq, payload);
        return;
      case Command::Write:
        handle_write(seq, payload);
        return;
      case Command::Verify:
        handle_verify(seq, payload);
        return;
      case Command::Boot:
        handle_boot(seq);
        return;
      case Command::Bootsel:
        handle_bootsel(seq);
        return;
    }
    send_response(Status::UnknownCommand, seq, {});
  }

  void handle_ping(std::uint8_t seq) noexcept {
    std::array<std::uint8_t, 20> info{};
    write_u32_le(&info[0], kProtocolVersion);
    write_u32_le(&info[4], static_cast<std::uint32_t>(hal::kFlashXipBase + app_offset_));
    write_u32_le(&info[8], app_max_size_);
    write_u32_le(&info[12], hal::kFlashPageSize);
    write_u32_le(&info[16], hal::kFlashSectorSize);
    send_response(Status::Ok, seq, info);
  }

  void handle_erase(std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 8u) {
      send_response(Status::InvalidLength, seq, {});
      return;
    }
    const std::uint32_t rel_offset = read_u32_le(&payload[0]);
    const std::uint32_t size = read_u32_le(&payload[4]);
    if (rel_offset > app_max_size_ || size > (app_max_size_ - rel_offset)) {
      send_response(Status::OutOfBounds, seq, {});
      return;
    }
    const auto res = flash_.erase(app_offset_ + rel_offset, size);
    if (!res) {
      send_response(map_flash_error(res.error()), seq, {});
      return;
    }
    send_response(Status::Ok, seq, {});
  }

  void handle_write(std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() < 5u || payload.size() > (4u + hal::kFlashPageSize)) {
      send_response(Status::InvalidLength, seq, {});
      return;
    }
    const std::uint32_t rel_offset = read_u32_le(&payload[0]);
    const std::size_t chunk_len = payload.size() - 4u;
    if ((rel_offset & (hal::kFlashPageSize - 1u)) != 0u) {
      send_response(Status::InvalidAlignment, seq, {});
      return;
    }
    if (rel_offset > app_max_size_ || hal::kFlashPageSize > (app_max_size_ - rel_offset)) {
      send_response(Status::OutOfBounds, seq, {});
      return;
    }

    // Copy into an SRAM page buffer padded with 0xFF (unprogrammed NOR flash state).
    std::array<std::uint8_t, hal::kFlashPageSize> page{};
    page.fill(0xFFu);
    for (std::size_t i = 0u; i < chunk_len; ++i) {
      page[i] = payload[4u + i];
    }

    const auto res = flash_.program(app_offset_ + rel_offset, page);
    if (!res) {
      send_response(map_flash_error(res.error()), seq, {});
      return;
    }
    send_response(Status::Ok, seq, {});
  }

  void handle_verify(std::uint8_t seq, std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 8u) {
      send_response(Status::InvalidLength, seq, {});
      return;
    }
    const std::uint32_t size = read_u32_le(&payload[0]);
    const std::uint32_t expected_crc = read_u32_le(&payload[4]);
    if (size == 0u || size > app_max_size_) {
      send_response(Status::OutOfBounds, seq, {});
      return;
    }
    const auto view = flash_.read_view(app_offset_, size);
    const std::uint32_t actual_crc = crc32(view);
    std::array<std::uint8_t, 4> crc_reply{};
    write_u32_le(crc_reply.data(), actual_crc);
    if (actual_crc != expected_crc) {
      send_response(Status::CrcMismatch, seq, crc_reply);
      return;
    }
    send_response(Status::Ok, seq, crc_reply);
  }

  void handle_boot(std::uint8_t seq) noexcept {
    if (!has_valid_app()) {
      send_response(Status::InvalidApp, seq, {});
      return;
    }
    send_response(Status::Ok, seq, {});
    transport_.flush();
    actions_.boot_app();
  }

  void handle_bootsel(std::uint8_t seq) noexcept {
    send_response(Status::Ok, seq, {});
    transport_.flush();
    actions_.enter_bootsel();
  }

  Transport& transport_;
  FlashBackend& flash_;
  Actions& actions_;
  std::uint32_t app_offset_ = kAppFlashOffset;
  std::uint32_t app_max_size_ = kAppMaxSize;

  RxState rx_state_ = RxState::WaitMagic0;
  bool host_synced_ = false;
  std::uint16_t rx_payload_len_ = 0u;
  std::size_t rx_expected_total_ = 0u;
  std::size_t rx_pos_ = 0u;
  std::array<std::uint8_t, 4u + kMaxPayloadSize + 4u> rx_body_{};
};

}  // namespace rp2040::boot

#endif
