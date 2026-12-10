#ifndef CONSULATE_RP2040_ADDRESSMAP_HPP
#define CONSULATE_RP2040_ADDRESSMAP_HPP

#include <cstdint>

// RP2040 peripheral MMIO base addresses matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/addressmap.h

namespace rp2040::addr {

inline constexpr std::uintptr_t kClocks = 0x40008000u;
inline constexpr std::uintptr_t kResets = 0x4000c000u;
inline constexpr std::uintptr_t kIoBank0 = 0x40014000u;
inline constexpr std::uintptr_t kPadsBank0 = 0x4001c000u;
inline constexpr std::uintptr_t kXosc = 0x40024000u;
inline constexpr std::uintptr_t kPllSys = 0x40028000u;
inline constexpr std::uintptr_t kPllUsb = 0x4002c000u;
inline constexpr std::uintptr_t kUart0 = 0x40034000u;
inline constexpr std::uintptr_t kUart1 = 0x40038000u;
inline constexpr std::uintptr_t kAdc = 0x4004c000u;
inline constexpr std::uintptr_t kPwm = 0x40050000u;
inline constexpr std::uintptr_t kTimer = 0x40054000u;
inline constexpr std::uintptr_t kWatchdog = 0x40058000u;
inline constexpr std::uintptr_t kSio = 0xd0000000u;
inline constexpr std::uintptr_t kPpb = 0xe0000000u;
inline constexpr std::uintptr_t kNvic = kPpb + 0xe100u;
inline constexpr std::uintptr_t kScb = kPpb + 0xed00u;

// Centralized zero-overhead MMIO binding helper so register headers don't repeat casts.
template <typename RegBlock, std::uintptr_t Base>
inline RegBlock& mmio_at() noexcept {
  return *reinterpret_cast<RegBlock*>(Base);
}

}  // namespace rp2040::addr

#endif
