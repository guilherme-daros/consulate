#ifndef CONSULATE_RP2040_HAL_BOOTROM_HPP
#define CONSULATE_RP2040_HAL_BOOTROM_HPP

#include <cstddef>
#include <cstdint>

// Standalone C++23 interface to the RP2040 Mask Bootrom (datasheet §2.8.3).
// Provides constexpr two-character ROM table codes and strongly typed inline
// lookups safe for SRAM-resident (.time_critical) flash programming routines.

namespace rp2040::hal::bootrom {

inline constexpr std::uintptr_t kFuncTablePtrAddr = 0x00000014u;
inline constexpr std::uintptr_t kDataTablePtrAddr = 0x00000016u;
inline constexpr std::uintptr_t kTableLookupPtrAddr = 0x00000018u;

[[nodiscard]] constexpr std::uint32_t table_code(char c1, char c2) noexcept {
  return (static_cast<std::uint32_t>(static_cast<std::uint8_t>(c2)) << 8u) |
         static_cast<std::uint32_t>(static_cast<std::uint8_t>(c1));
}

inline constexpr std::uint32_t kCodeConnectInternalFlash = table_code('I', 'F');
inline constexpr std::uint32_t kCodeFlashExitXip = table_code('E', 'X');
inline constexpr std::uint32_t kCodeFlashRangeErase = table_code('R', 'E');
inline constexpr std::uint32_t kCodeFlashRangeProgram = table_code('R', 'P');
inline constexpr std::uint32_t kCodeFlashFlushCache = table_code('F', 'C');
inline constexpr std::uint32_t kCodeFlashEnterCmdXip = table_code('C', 'X');
inline constexpr std::uint32_t kCodeResetUsbBoot = table_code('U', 'B');

using TableLookupFn = void* (*)(std::uint16_t* table, std::uint32_t code);
using ConnectInternalFlashFn = void (*)();
using FlashExitXipFn = void (*)();
using FlashRangeEraseFn = void (*)(std::uint32_t addr, std::size_t count, std::uint32_t block_size,
                                   std::uint8_t block_cmd);
using FlashRangeProgramFn = void (*)(std::uint32_t addr, const std::uint8_t* data, std::size_t count);
using FlashFlushCacheFn = void (*)();
using FlashEnterCmdXipFn = void (*)();
using ResetUsbBootFn = void (*)(std::uint32_t usb_activity_gpio_pin_mask, std::uint32_t disable_interface_mask);

namespace detail {

[[gnu::always_inline]] inline void* rom_hword_as_ptr(std::uintptr_t rom_offset) noexcept {
#if defined(__arm__) || defined(__thumb__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
  const auto raw = *reinterpret_cast<const volatile std::uint16_t*>(rom_offset);
#pragma GCC diagnostic pop
  return reinterpret_cast<void*>(static_cast<std::uintptr_t>(raw));
#else
  (void)rom_offset;
  return nullptr;
#endif
}

}  // namespace detail

template <typename FnT>
[[gnu::always_inline]] inline FnT lookup_func(std::uint32_t code) noexcept {
#if defined(__arm__) || defined(__thumb__)
  auto lookup = reinterpret_cast<TableLookupFn>(detail::rom_hword_as_ptr(kTableLookupPtrAddr));
  auto* table = static_cast<std::uint16_t*>(detail::rom_hword_as_ptr(kFuncTablePtrAddr));
  return reinterpret_cast<FnT>(lookup(table, code));
#else
  (void)code;
  return nullptr;
#endif
}

// Reboots into the RP2040 USB Mass Storage (UF2 BOOTSEL) bootloader.
[[noreturn]] inline void reset_usb_boot(std::uint32_t activity_gpio_mask = 0u,
                                        std::uint32_t disable_interface_mask = 0u) noexcept {
#if defined(__arm__) || defined(__thumb__)
  auto fn = lookup_func<ResetUsbBootFn>(kCodeResetUsbBoot);
  if (fn != nullptr) {
    fn(activity_gpio_mask, disable_interface_mask);
  }
#else
  (void)activity_gpio_mask;
  (void)disable_interface_mask;
#endif
  while (true) {
  }
}

}  // namespace rp2040::hal::bootrom

#endif
