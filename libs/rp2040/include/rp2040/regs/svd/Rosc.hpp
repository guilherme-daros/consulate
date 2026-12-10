#ifndef CONSULATE_RP2040_REGS_SVD_ROSC_HPP
#define CONSULATE_RP2040_REGS_SVD_ROSC_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: ROSC

namespace rp2040::regs::svd {

enum class RoscCtrlFreqRange : std::uint32_t {
  Low = 0xfa4u,
  Medium = 0xfa5u,
  High = 0xfa7u,
  Toohigh = 0xfa6u,
};

enum class RoscCtrlEnable : std::uint32_t {
  Disable = 0xd1eu,
  Enable = 0xfabu,
};

enum class RoscFreqaPasswd : std::uint32_t {
  Pass = 0x9696u,
};

enum class RoscFreqbPasswd : std::uint32_t {
  Pass = 0x9696u,
};

enum class RoscDormantDormant : std::uint32_t {
  Dormant = 0x636f6d61u,
  Wake = 0x77616b65u,
};

enum class RoscDivDiv : std::uint32_t {
  Pass = 0xaa0u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Rosc {
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using FreqRange = mmio::EnumField<Ctrl, 0, 12, RoscCtrlFreqRange>;
    using Enable = mmio::EnumField<Ctrl, 12, 12, RoscCtrlEnable>;
  };
  struct Freqa : mmio::Register<Freqa, mmio::access::RW, AtomicOps> {
    using Ds0 = mmio::Field<Freqa, 0, 3>;
    using Ds1 = mmio::Field<Freqa, 4, 3>;
    using Ds2 = mmio::Field<Freqa, 8, 3>;
    using Ds3 = mmio::Field<Freqa, 12, 3>;
    using Passwd = mmio::EnumField<Freqa, 16, 16, RoscFreqaPasswd>;
  };
  struct Freqb : mmio::Register<Freqb, mmio::access::RW, AtomicOps> {
    using Ds4 = mmio::Field<Freqb, 0, 3>;
    using Ds5 = mmio::Field<Freqb, 4, 3>;
    using Ds6 = mmio::Field<Freqb, 8, 3>;
    using Ds7 = mmio::Field<Freqb, 12, 3>;
    using Passwd = mmio::EnumField<Freqb, 16, 16, RoscFreqbPasswd>;
  };
  struct Dormant : mmio::Register<Dormant, mmio::access::RW, AtomicOps> {
    using DormantField = mmio::EnumField<Dormant, 0, 32, RoscDormantDormant>;
  };
  struct Div : mmio::Register<Div, mmio::access::RW, AtomicOps> {
    using DivField = mmio::EnumField<Div, 0, 12, RoscDivDiv>;
  };
  struct Phase : mmio::Register<Phase, mmio::access::RW, AtomicOps> {
    using Shift = mmio::Field<Phase, 0, 2>;
    using Flip = mmio::FlagField<Phase, 2>;
    using Enable = mmio::FlagField<Phase, 3>;
    using Passwd = mmio::Field<Phase, 4, 8>;
  };
  struct Status : mmio::Register<Status, mmio::access::RW1C, AtomicOps> {
    using Enabled = mmio::FlagField<Status, 12>;
    using DivRunning = mmio::FlagField<Status, 16>;
    using Badwrite = mmio::FlagField<Status, 24>;
    using Stable = mmio::FlagField<Status, 31>;
  };
  struct Randombit : mmio::Register<Randombit, mmio::access::RO, AtomicOps> {
    using RandombitField = mmio::FlagField<Randombit, 0>;
  };
  struct Count : mmio::Register<Count, mmio::access::RW, AtomicOps> {
    using CountField = mmio::Field<Count, 0, 8>;
  };

  Ctrl ctrl;  // 0x0000
  Freqa freqa;  // 0x0004
  Freqb freqb;  // 0x0008
  Dormant dormant;  // 0x000c
  Div div;  // 0x0010
  Phase phase;  // 0x0014
  Status status;  // 0x0018
  Randombit randombit;  // 0x001c
  Count count;  // 0x0020
};

inline constexpr std::uintptr_t kRoscBase = 0x40060000u;
inline Rosc<mmio::Rp2040AtomicOps>& rosc() noexcept {
  return addr::mmio_at<Rosc<mmio::Rp2040AtomicOps>, kRoscBase>();
}

using HwRosc = Rosc<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwRosc>);
static_assert(sizeof(HwRosc) == 0x0024);
static_assert(offsetof(HwRosc, ctrl) == 0x0000);
static_assert(offsetof(HwRosc, freqa) == 0x0004);
static_assert(offsetof(HwRosc, freqb) == 0x0008);
static_assert(offsetof(HwRosc, dormant) == 0x000c);
static_assert(offsetof(HwRosc, div) == 0x0010);
static_assert(offsetof(HwRosc, phase) == 0x0014);
static_assert(offsetof(HwRosc, status) == 0x0018);
static_assert(offsetof(HwRosc, randombit) == 0x001c);
static_assert(offsetof(HwRosc, count) == 0x0020);

}  // namespace rp2040::regs::svd

#endif
