#ifndef CONSULATE_RP2040_HAL_SYSTEM_HPP
#define CONSULATE_RP2040_HAL_SYSTEM_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/regs/svd/Rosc.hpp"
#include "rp2040/regs/svd/Sysinfo.hpp"
#include "rp2040/regs/svd/VregAndChipReset.hpp"

// RP2040 chip identity, chip-level reset cause, ring-oscillator random numbers and double-tap detection (zero
// pico-sdk).

namespace rp2040::hal {

struct ChipInfo {
  std::uint16_t manufacturer;  // JEDEC JEP-106 code, 0x927 for Raspberry Pi
  std::uint16_t part;          // 2 for the RP2040
  std::uint8_t revision;       // 1 = B0/B1, 2 = B2
  bool fpga;
  std::uint32_t git_ref;  // revision of the chip's source
};

// What last reset the whole chip. A watchdog reboot leaves these as they were; ask Watchdog for that.
struct ChipResetCause {
  bool power_on;     // power-on or brown-out
  bool run_pin;      // the RUN pin was pulled low
  bool psm_restart;  // restarted through the debug port
};

template <typename AtomicOps = rp2040::HwAtomicOps>
class System {
 public:
  using SysinfoRegs = regs::svd::Sysinfo<AtomicOps>;
  using ResetRegs = regs::svd::VregAndChipReset<AtomicOps>;
  using RoscRegs = regs::svd::Rosc<AtomicOps>;

  // ROSC reads folded into each random bit, and the idle loop before each one (about 1 us at 125 MHz), so that
  // consecutive reads are less alike.
  static constexpr unsigned kSamplesPerBit = 9u;
  static constexpr unsigned kSampleSpacingLoops = 32u;

  constexpr System() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : sysinfo_(regs::svd::sysinfo()), reset_(regs::svd::vregandchipreset()), rosc_(regs::svd::rosc()) {}

  constexpr System(SysinfoRegs& sysinfo, ResetRegs& reset, RoscRegs& rosc) noexcept
      : sysinfo_(sysinfo), reset_(reset), rosc_(rosc) {}

  [[nodiscard]] ChipInfo chip_info() const noexcept {
    using ChipId = typename SysinfoRegs::ChipId;
    return {
        .manufacturer = static_cast<std::uint16_t>(sysinfo_.chip_id.template read<typename ChipId::Manufacturer>()),
        .part = static_cast<std::uint16_t>(sysinfo_.chip_id.template read<typename ChipId::Part>()),
        .revision = static_cast<std::uint8_t>(sysinfo_.chip_id.template read<typename ChipId::Revision>()),
        .fpga = sysinfo_.platform.template read<typename SysinfoRegs::Platform::Fpga>(),
        .git_ref = sysinfo_.gitref_rp2040.read(),
    };
  }

  [[nodiscard]] ChipResetCause reset_cause() const noexcept {
    using ChipReset = typename ResetRegs::ChipReset;
    return {
        .power_on = reset_.chip_reset.template read<typename ChipReset::HadPor>(),
        .run_pin = reset_.chip_reset.template read<typename ChipReset::HadRun>(),
        .psm_restart = reset_.chip_reset.template read<typename ChipReset::HadPsmRestart>(),
    };
  }

  // 32 bits sampled from the ring oscillator, which must be running (it is after reset). Takes about 0.3 ms. They are
  // not perfectly random (libs/rp2040/README.md has a measurement), and this is NOT a cryptographic random number
  // generator.
  [[nodiscard]] std::uint32_t random_u32() const noexcept {
    auto value = std::uint32_t{0u};
    for (auto bit = 0u; bit < 32u; ++bit) {
      auto sample = false;
      for (auto i = 0u; i < kSamplesPerBit; ++i) {
        for (auto spin = 0u; spin < kSampleSpacingLoops; ++spin) {
          asm volatile("nop");
        }
        sample ^= rosc_.randombit.template read<typename RoscRegs::Randombit::RandombitField>();
      }
      value = (value << 1u) | (sample ? 1u : 0u);
    }
    return value;
  }

  // Such bits, to seed a generator with. False if the oscillator is stuck, which is all that this notices: two equal
  // numbers in a row come once in four billion times otherwise.
  [[nodiscard]] bool random_bytes(std::span<std::uint8_t> out) const noexcept {
    auto last = random_u32();
    while (!out.empty()) {
      const auto word = random_u32();
      if (word == last) {
        return false;
      }
      last = word;
      const auto part = out.first(std::min(sizeof word, out.size()));
      for (auto i = std::size_t{0u}; i < part.size(); ++i) {
        part[i] = static_cast<std::uint8_t>(word >> (8u * i));
      }
      out = out.subspan(part.size());
    }
    return true;
  }

 private:
  SysinfoRegs& sysinfo_;
  ResetRegs& reset_;
  RoscRegs& rosc_;
};

// --- Double tap ---

// Two words of SRAM that keep their contents across a RUN-pin reset. The linker scripts reserve them at
// `__double_tap_slot`, outside .data/.bss and the stack.
struct DoubleTapSlot {
  std::uint32_t magic;
  std::uint32_t check;
};

inline constexpr std::uint32_t kDoubleTapMagic = 0xd0b1e7a9u;

extern "C" volatile DoubleTapSlot __double_tap_slot;

// How long after a reset a second one counts as a double tap.
inline constexpr std::uint32_t kDoubleTapWindowUs = 500'000u;

inline void arm_double_tap(volatile DoubleTapSlot& slot) noexcept {
  slot.magic = kDoubleTapMagic;
  slot.check = ~kDoubleTapMagic;
}

inline void disarm_double_tap(volatile DoubleTapSlot& slot) noexcept {
  slot.magic = 0u;
  slot.check = 0u;
}

// Was the slot still armed by the boot before this one? Disarms it.
[[nodiscard]] inline bool take_double_tap(volatile DoubleTapSlot& slot) noexcept {
  const auto armed = slot.magic == kDoubleTapMagic && slot.check == ~kDoubleTapMagic;
  disarm_double_tap(slot);
  return armed;
}

// Returns true when the previous boot was still inside its window, i.e. this is the second of two quick resets.
// Otherwise arms the slot, runs `wait_for_window` (a reset during it is the second tap), disarms and returns false.
// A caller that has other work during the window uses the three functions above instead (the UART bootloader does).
// A watchdog reboot inside the window looks the same as a tap: check Watchdog::caused_reboot() to rule it out.
[[nodiscard]] inline bool detect_double_tap(volatile DoubleTapSlot& slot, auto&& wait_for_window) noexcept {
  if (take_double_tap(slot)) {
    return true;
  }
  arm_double_tap(slot);
  wait_for_window();
  disarm_double_tap(slot);
  return false;
}

}  // namespace rp2040::hal

#endif
