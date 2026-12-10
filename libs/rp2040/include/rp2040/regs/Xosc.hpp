#ifndef CONSULATE_RP2040_REGS_XOSC_HPP
#define CONSULATE_RP2040_REGS_XOSC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// RP2040 Crystal Oscillator (XOSC) register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/xosc.h
//   - src/rp2040/hardware_structs/include/hardware/structs/xosc.h

namespace rp2040::regs {

enum class XoscEnable : std::uint32_t {
  Disable = 0xd1eu,
  Enable = 0xfabu,
};

enum class XoscFreqRange : std::uint32_t {
  Range1To15MHz = 0xaa0u,
};

enum class XoscDormantMode : std::uint32_t {
  Dormant = 0x636f6d61u,
  Wake = 0x77616b65u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Xosc {
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using FreqRange = mmio::EnumField<Ctrl, 0, 12, XoscFreqRange>;
    using Enable = mmio::EnumField<Ctrl, 12, 12, XoscEnable>;
  };

  struct Status : mmio::Register<Status, mmio::access::RW, AtomicOps> {
    using FreqRange = mmio::Field<Status, 0, 2>;
    using Enabled = mmio::FlagField<Status, 12>;
    using BadWrite = mmio::FlagField<Status, 24>;  // W1C in silicon
    using Stable = mmio::FlagField<Status, 31>;
  };

  struct Dormant : mmio::Register<Dormant, mmio::access::RW, AtomicOps> {
    using Mode = mmio::EnumField<Dormant, 0, 32, XoscDormantMode>;
  };

  struct Startup : mmio::Register<Startup, mmio::access::RW, AtomicOps> {
    using Delay = mmio::Field<Startup, 0, 14>;
    using X4 = mmio::FlagField<Startup, 20>;
  };

  struct Count : mmio::Register<Count, mmio::access::RW, AtomicOps> {
    using Value = mmio::Field<Count, 0, 8>;
  };

  Ctrl ctrl;               // 0x00
  Status status;           // 0x04
  Dormant dormant;         // 0x08
  Startup startup;         // 0x0c
  std::uint32_t _pad0[3];  // 0x10..0x18
  Count count;             // 0x1c
};

inline Xosc<mmio::Rp2040AtomicOps>& xosc() noexcept {
  return addr::mmio_at<Xosc<mmio::Rp2040AtomicOps>, addr::kXosc>();
}

using HwXosc = Xosc<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwXosc>);
static_assert(sizeof(HwXosc) == 0x0020);
static_assert(offsetof(HwXosc, ctrl) == 0x0000);
static_assert(offsetof(HwXosc, status) == 0x0004);
static_assert(offsetof(HwXosc, dormant) == 0x0008);
static_assert(offsetof(HwXosc, startup) == 0x000c);
static_assert(offsetof(HwXosc, count) == 0x001c);

}  // namespace rp2040::regs

#endif
