#ifndef CONSULATE_RP2040_HAL_FLASH_HPP
#define CONSULATE_RP2040_HAL_FLASH_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "rp2040/hal/Bootrom.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/regs/svd/IoQspi.hpp"
#include "rp2040/regs/svd/PadsQspi.hpp"
#include "rp2040/regs/svd/Ssi.hpp"
#include "rp2040/regs/svd/XipCtrl.hpp"

// Safe SRAM-resident RP2040 QSPI Flash erase & program HAL (zero pico-sdk).
//
// All code that executes while XIP is disabled lives in `.time_critical.flash.<function>` (copied to SRAM by
// Startup.cpp) and runs with interrupts masked via ScopedIrqDisable. Each function needs a section of its own, or the
// linker can drop one and turn calls to it into no-ops (tests/scripts/test_ram_sections.py). Before exiting XIP, the
// 256-byte boot2 at 0x10000000 is snapshotted into SRAM and invoked afterward to restore Quad Continuous XIP.
// A second core that runs from flash must be held still meanwhile: see CoreLockout.

namespace rp2040::hal {

inline constexpr std::uintptr_t kFlashXipBase = 0x10000000u;
inline constexpr std::uint32_t kFlashSizeBytes = 2u * 1024u * 1024u;  // 2 MB W25Q16 on Raspberry Pi Pico
inline constexpr std::uint32_t kFlashSectorSize = 4096u;
inline constexpr std::uint32_t kFlashPageSize = 256u;
inline constexpr std::uint32_t kFlashBlockSize = 65536u;
inline constexpr std::uint8_t kFlashBlockEraseCmd = 0xD8u;
inline constexpr std::uint8_t kFlashReadUniqueIdCmd = 0x4Bu;

using FlashUniqueId = std::array<std::uint8_t, 8>;

enum class FlashError : std::uint8_t {
  UnalignedOffset,
  UnalignedSize,
  OutOfBounds,
  RomLookupFailed,
};

namespace flash_detail {

struct SavedQspiState {
  std::uint32_t pads[6]{};
  std::uint32_t xip_ctrl = 0u;
};

#if defined(__arm__) || defined(__thumb__)

inline std::uint32_t g_boot2_copy[64]{};
inline bool g_boot2_cached = false;

[[gnu::noinline, gnu::section(".time_critical.flash.cache_boot2")]] inline void cache_boot2() noexcept {
  if (g_boot2_cached) {
    return;
  }
  const auto* src = reinterpret_cast<const volatile std::uint32_t*>(kFlashXipBase);
  for (std::size_t i = 0u; i < 64u; ++i) {
    g_boot2_copy[i] = src[i];
  }
  asm volatile("" ::: "memory");
  g_boot2_cached = true;
}

[[gnu::noinline, gnu::section(".time_critical.flash.save_qspi_state")]] inline void save_qspi_state(
    SavedQspiState& state) noexcept {
  const auto* pads = reinterpret_cast<const volatile std::uint32_t*>(regs::svd::kPadsQspiBase + 0x04u);
  for (std::size_t i = 0u; i < 6u; ++i) {
    state.pads[i] = pads[i];
  }
  state.xip_ctrl = *reinterpret_cast<const volatile std::uint32_t*>(regs::svd::kXipCtrlBase);
}

[[gnu::noinline, gnu::section(".time_critical.flash.restore_qspi_state")]] inline void restore_qspi_state(
    const SavedQspiState& state) noexcept {
  auto* pads = reinterpret_cast<volatile std::uint32_t*>(regs::svd::kPadsQspiBase + 0x04u);
  for (std::size_t i = 0u; i < 6u; ++i) {
    pads[i] = state.pads[i];
  }
  *reinterpret_cast<volatile std::uint32_t*>(regs::svd::kXipCtrlBase) = state.xip_ctrl;
}

[[gnu::noinline, gnu::section(".time_critical.flash.reenter_xip_via_boot2")]] inline void
reenter_xip_via_boot2() noexcept {
  // Set Thumb bit (+1) and invoke our SRAM copy of boot2_w25q080, which returns to LR when LR != 0.
  auto fn = reinterpret_cast<void (*)()>(reinterpret_cast<std::uintptr_t>(g_boot2_copy) | 1u);
  fn();
}

[[gnu::noinline, gnu::section(".time_critical.flash.erase_in_sram")]] inline bool erase_in_sram(
    std::uint32_t offset, std::size_t count) noexcept {
  auto connect_fn = bootrom::lookup_func<bootrom::ConnectInternalFlashFn>(bootrom::kCodeConnectInternalFlash);
  auto exit_xip_fn = bootrom::lookup_func<bootrom::FlashExitXipFn>(bootrom::kCodeFlashExitXip);
  auto erase_fn = bootrom::lookup_func<bootrom::FlashRangeEraseFn>(bootrom::kCodeFlashRangeErase);
  auto flush_fn = bootrom::lookup_func<bootrom::FlashFlushCacheFn>(bootrom::kCodeFlashFlushCache);
  if (connect_fn == nullptr || exit_xip_fn == nullptr || erase_fn == nullptr || flush_fn == nullptr) {
    return false;
  }

  cache_boot2();
  SavedQspiState saved{};
  save_qspi_state(saved);
  asm volatile("" ::: "memory");

  connect_fn();
  exit_xip_fn();
  erase_fn(offset, count, kFlashBlockSize, kFlashBlockEraseCmd);
  flush_fn();
  reenter_xip_via_boot2();
  restore_qspi_state(saved);
  return true;
}

[[gnu::noinline, gnu::section(".time_critical.flash.program_in_sram")]] inline bool program_in_sram(
    std::uint32_t offset, const std::uint8_t* data, std::size_t count) noexcept {
  auto connect_fn = bootrom::lookup_func<bootrom::ConnectInternalFlashFn>(bootrom::kCodeConnectInternalFlash);
  auto exit_xip_fn = bootrom::lookup_func<bootrom::FlashExitXipFn>(bootrom::kCodeFlashExitXip);
  auto program_fn = bootrom::lookup_func<bootrom::FlashRangeProgramFn>(bootrom::kCodeFlashRangeProgram);
  auto flush_fn = bootrom::lookup_func<bootrom::FlashFlushCacheFn>(bootrom::kCodeFlashFlushCache);
  if (connect_fn == nullptr || exit_xip_fn == nullptr || program_fn == nullptr || flush_fn == nullptr) {
    return false;
  }

  cache_boot2();
  SavedQspiState saved{};
  save_qspi_state(saved);
  asm volatile("" ::: "memory");

  connect_fn();
  exit_xip_fn();
  program_fn(offset, data, count);
  flush_fn();
  reenter_xip_via_boot2();
  restore_qspi_state(saved);
  return true;
}

// Sends 0x4B, four dummy bytes and clocks in the flash chip's 64-bit ID over the SSI in serial mode, with chip select
// held low by hand. Every byte sent brings one back; the last eight are the ID. Once XIP is off nothing may call
// into flash, memcpy/memset included (the initialiser of `saved` may, but it runs before).
[[gnu::noinline, gnu::section(".time_critical.flash.unique_id_in_sram")]] inline bool unique_id_in_sram(
    volatile std::uint8_t* id) noexcept {
  auto connect_fn = bootrom::lookup_func<bootrom::ConnectInternalFlashFn>(bootrom::kCodeConnectInternalFlash);
  auto exit_xip_fn = bootrom::lookup_func<bootrom::FlashExitXipFn>(bootrom::kCodeFlashExitXip);
  auto flush_fn = bootrom::lookup_func<bootrom::FlashFlushCacheFn>(bootrom::kCodeFlashFlushCache);
  if (connect_fn == nullptr || exit_xip_fn == nullptr || flush_fn == nullptr) {
    return false;
  }

  auto* cs_ctrl = reinterpret_cast<volatile std::uint32_t*>(regs::svd::kIoQspiBase + 0x0cu);
  auto* status = reinterpret_cast<const volatile std::uint32_t*>(regs::svd::kSsiBase + 0x28u);
  auto* data = reinterpret_cast<volatile std::uint32_t*>(regs::svd::kSsiBase + 0x60u);
  constexpr auto kOutoverMask = std::uint32_t{0x3u} << 8u;
  constexpr auto kOutoverLow = std::uint32_t{0x2u} << 8u;
  constexpr auto kTxNotFull = std::uint32_t{1u} << 1u;
  constexpr auto kRxNotEmpty = std::uint32_t{1u} << 3u;
  constexpr auto kHeader = 5u;  // command + 4 dummy bytes
  constexpr auto kTotal = kHeader + 8u;

  cache_boot2();
  SavedQspiState saved{};
  save_qspi_state(saved);
  asm volatile("" ::: "memory");

  connect_fn();
  exit_xip_fn();
  *cs_ctrl = (*cs_ctrl & ~kOutoverMask) | kOutoverLow;
  // 13 bytes fit in the 16-entry FIFOs, so sending cannot overrun the receive side.
  auto sent = 0u;
  auto received = 0u;
  while (received < kTotal) {
    if (sent < kTotal && (*status & kTxNotFull) != 0u) {
      *data = sent == 0u ? kFlashReadUniqueIdCmd : 0u;
      ++sent;
    }
    if ((*status & kRxNotEmpty) != 0u) {
      const auto byte = static_cast<std::uint8_t>(*data);
      if (received >= kHeader) {
        id[received - kHeader] = byte;
      }
      ++received;
    }
  }
  *cs_ctrl = *cs_ctrl & ~kOutoverMask;  // chip select back to the SSI
  flush_fn();
  reenter_xip_via_boot2();
  restore_qspi_state(saved);
  return true;
}

#endif

}  // namespace flash_detail

// Hardware RP2040 QSPI Flash driver. Offsets are relative to kFlashXipBase (0x10000000).
class Flash {
 public:
  static constexpr std::uint32_t kTotalSize = kFlashSizeBytes;
  static constexpr std::uint32_t kSectorSize = kFlashSectorSize;
  static constexpr std::uint32_t kPageSize = kFlashPageSize;

  [[nodiscard]] std::expected<void, FlashError> erase(std::uint32_t offset, std::uint32_t size) const noexcept {
    if ((offset & (kSectorSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedOffset);
    }
    if (size == 0u || (size & (kSectorSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedSize);
    }
    if (offset > kTotalSize || size > (kTotalSize - offset)) {
      return std::unexpected(FlashError::OutOfBounds);
    }

#if defined(__arm__) || defined(__thumb__)
    ScopedIrqDisable irq_guard;
    if (!flash_detail::erase_in_sram(offset, size)) {
      return std::unexpected(FlashError::RomLookupFailed);
    }
    return {};
#else
    return std::unexpected(FlashError::RomLookupFailed);
#endif
  }

  // `data` MUST reside in SRAM (never in XIP Flash) because XIP is disabled during programming.
  [[nodiscard]] std::expected<void, FlashError> program(std::uint32_t offset,
                                                        std::span<const std::uint8_t> data) const noexcept {
    if ((offset & (kPageSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedOffset);
    }
    if (data.empty() || (data.size() & (kPageSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedSize);
    }
    if (offset > kTotalSize || data.size() > (kTotalSize - offset)) {
      return std::unexpected(FlashError::OutOfBounds);
    }

#if defined(__arm__) || defined(__thumb__)
    ScopedIrqDisable irq_guard;
    if (!flash_detail::program_in_sram(offset, data.data(), data.size())) {
      return std::unexpected(FlashError::RomLookupFailed);
    }
    return {};
#else
    return std::unexpected(FlashError::RomLookupFailed);
#endif
  }

  // The flash chip's factory-programmed 64-bit ID, the usual stand-in for a board serial number (the RP2040 has none).
  // Stops XIP like erase/program: core 1 must not be running from flash.
  [[nodiscard]] std::expected<FlashUniqueId, FlashError> read_unique_id() const noexcept {
#if defined(__arm__) || defined(__thumb__)
    auto id = FlashUniqueId{};
    ScopedIrqDisable irq_guard;
    if (!flash_detail::unique_id_in_sram(id.data())) {
      return std::unexpected(FlashError::RomLookupFailed);
    }
    return id;
#else
    return std::unexpected(FlashError::RomLookupFailed);
#endif
  }

  [[nodiscard]] std::span<const std::uint8_t> read_view(std::uint32_t offset, std::uint32_t size) const noexcept {
    if (offset > kTotalSize || size > (kTotalSize - offset)) {
      return {};
    }
    return {reinterpret_cast<const std::uint8_t*>(kFlashXipBase + offset), size};
  }
};

// Host-testable NOR Flash simulator (erased bytes = 0xFF, programming clears bits via &=).
template <std::uint32_t TotalSize = 64u * 1024u>
class SimulatedFlash {
 public:
  static constexpr std::uint32_t kTotalSize = TotalSize;
  static constexpr std::uint32_t kSectorSize = kFlashSectorSize;
  static constexpr std::uint32_t kPageSize = kFlashPageSize;

  SimulatedFlash() { storage_.fill(0xFFu); }

  [[nodiscard]] std::expected<void, FlashError> erase(std::uint32_t offset, std::uint32_t size) noexcept {
    if ((offset & (kSectorSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedOffset);
    }
    if (size == 0u || (size & (kSectorSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedSize);
    }
    if (offset > kTotalSize || size > (kTotalSize - offset)) {
      return std::unexpected(FlashError::OutOfBounds);
    }
    for (std::uint32_t i = 0u; i < size; ++i) {
      storage_[offset + i] = 0xFFu;
    }
    ++erase_count_;
    return {};
  }

  [[nodiscard]] std::expected<void, FlashError> program(std::uint32_t offset,
                                                        std::span<const std::uint8_t> data) noexcept {
    if ((offset & (kPageSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedOffset);
    }
    if (data.empty() || (data.size() & (kPageSize - 1u)) != 0u) {
      return std::unexpected(FlashError::UnalignedSize);
    }
    if (offset > kTotalSize || data.size() > (kTotalSize - offset)) {
      return std::unexpected(FlashError::OutOfBounds);
    }
    for (std::size_t i = 0u; i < data.size(); ++i) {
      storage_[offset + i] &= data[i];  // NOR flash can only transition 1 -> 0 without erasing.
    }
    ++program_count_;
    return {};
  }

  [[nodiscard]] std::span<const std::uint8_t> read_view(std::uint32_t offset, std::uint32_t size) const noexcept {
    if (offset > kTotalSize || size > (kTotalSize - offset)) {
      return {};
    }
    return {&storage_[offset], size};
  }

  [[nodiscard]] std::uint32_t erase_count() const noexcept { return erase_count_; }
  [[nodiscard]] std::uint32_t program_count() const noexcept { return program_count_; }

 private:
  std::array<std::uint8_t, TotalSize> storage_{};
  std::uint32_t erase_count_ = 0u;
  std::uint32_t program_count_ = 0u;
};

}  // namespace rp2040::hal

#endif
