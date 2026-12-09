#ifndef PICO_RP2040_PADSBANK0_HPP
#define PICO_RP2040_PADSBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/IoBank0.hpp"

// RP2040 User Bank 0 Pads register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/pads_bank0.h
//   - src/rp2040/hardware_structs/include/hardware/structs/pads_bank0.h

namespace rp2040 {

inline constexpr std::uintptr_t kPadsBank0Base = 0x4001c000u;

enum class PadVoltage : std::uint32_t {
  V3_3 = 0,
  V1_8 = 1,
};

enum class DriveStrength : std::uint32_t {
  Ma2 = 0,
  Ma4 = 1,
  Ma8 = 2,
  Ma12 = 3,
};

enum class SlewRate : std::uint32_t {
  Slow = 0,
  Fast = 1,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct PadsBank0Hw {
  // 0x00: Bank voltage select
  struct VoltageSelect : mmio::Register<VoltageSelect, mmio::access::RW, AtomicOps> {
    using Select = mmio::EnumField<VoltageSelect, 0, 1, PadVoltage>;  // [0] VOLTAGE_SELECT
  };

  // 0x04..0x78: Per-GPIO pad control (reset value: 0x56 -> IE=1, DRIVE=4mA, PDE=1, SCHMITT=1)
  struct PadCtrl : mmio::Register<PadCtrl, mmio::access::RW, AtomicOps> {
    using SlewFast = mmio::EnumField<PadCtrl, 0, 1, SlewRate>;    // [0]   SLEWFAST
    using Schmitt = mmio::FlagField<PadCtrl, 1>;                  // [1]   SCHMITT
    using Pde = mmio::FlagField<PadCtrl, 2>;                      // [2]   PDE (pull-down)
    using Pue = mmio::FlagField<PadCtrl, 3>;                      // [3]   PUE (pull-up)
    using Drive = mmio::EnumField<PadCtrl, 4, 2, DriveStrength>;  // [5:4] DRIVE
    using Ie = mmio::FlagField<PadCtrl, 6>;                       // [6]   IE (input enable)
    using Od = mmio::FlagField<PadCtrl, 7>;                       // [7]   OD (output disable)
  };

  VoltageSelect voltage_select;
  PadCtrl io[kNumBank0Gpios];
};

inline PadsBank0Hw<mmio::Rp2040AtomicOps>& pads_bank0() noexcept {
  return *reinterpret_cast<PadsBank0Hw<mmio::Rp2040AtomicOps>*>(kPadsBank0Base);
}

using HwPadsBank0 = PadsBank0Hw<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPadsBank0>);
static_assert(sizeof(HwPadsBank0) == 0x007c);
static_assert(offsetof(HwPadsBank0, voltage_select) == 0x0000);
static_assert(offsetof(HwPadsBank0, io) == 0x0004);

}  // namespace rp2040

#endif
