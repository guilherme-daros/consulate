#ifndef CONSULATE_RP2040_REGS_SVD_BUSCTRL_HPP
#define CONSULATE_RP2040_REGS_SVD_BUSCTRL_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: BUSCTRL (Register block for busfabric control signals and performance counters)

namespace rp2040::regs::svd {

enum class BusctrlPerfsel0Perfsel0 : std::uint32_t {
  ApbContested = 0x0u,
  Apb = 0x1u,
  FastperiContested = 0x2u,
  Fastperi = 0x3u,
  Sram5Contested = 0x4u,
  Sram5 = 0x5u,
  Sram4Contested = 0x6u,
  Sram4 = 0x7u,
  Sram3Contested = 0x8u,
  Sram3 = 0x9u,
  Sram2Contested = 0xau,
  Sram2 = 0xbu,
  Sram1Contested = 0xcu,
  Sram1 = 0xdu,
  Sram0Contested = 0xeu,
  Sram0 = 0xfu,
  XipMainContested = 0x10u,
  XipMain = 0x11u,
  RomContested = 0x12u,
  Rom = 0x13u,
};

enum class BusctrlPerfsel1Perfsel1 : std::uint32_t {
  ApbContested = 0x0u,
  Apb = 0x1u,
  FastperiContested = 0x2u,
  Fastperi = 0x3u,
  Sram5Contested = 0x4u,
  Sram5 = 0x5u,
  Sram4Contested = 0x6u,
  Sram4 = 0x7u,
  Sram3Contested = 0x8u,
  Sram3 = 0x9u,
  Sram2Contested = 0xau,
  Sram2 = 0xbu,
  Sram1Contested = 0xcu,
  Sram1 = 0xdu,
  Sram0Contested = 0xeu,
  Sram0 = 0xfu,
  XipMainContested = 0x10u,
  XipMain = 0x11u,
  RomContested = 0x12u,
  Rom = 0x13u,
};

enum class BusctrlPerfsel2Perfsel2 : std::uint32_t {
  ApbContested = 0x0u,
  Apb = 0x1u,
  FastperiContested = 0x2u,
  Fastperi = 0x3u,
  Sram5Contested = 0x4u,
  Sram5 = 0x5u,
  Sram4Contested = 0x6u,
  Sram4 = 0x7u,
  Sram3Contested = 0x8u,
  Sram3 = 0x9u,
  Sram2Contested = 0xau,
  Sram2 = 0xbu,
  Sram1Contested = 0xcu,
  Sram1 = 0xdu,
  Sram0Contested = 0xeu,
  Sram0 = 0xfu,
  XipMainContested = 0x10u,
  XipMain = 0x11u,
  RomContested = 0x12u,
  Rom = 0x13u,
};

enum class BusctrlPerfsel3Perfsel3 : std::uint32_t {
  ApbContested = 0x0u,
  Apb = 0x1u,
  FastperiContested = 0x2u,
  Fastperi = 0x3u,
  Sram5Contested = 0x4u,
  Sram5 = 0x5u,
  Sram4Contested = 0x6u,
  Sram4 = 0x7u,
  Sram3Contested = 0x8u,
  Sram3 = 0x9u,
  Sram2Contested = 0xau,
  Sram2 = 0xbu,
  Sram1Contested = 0xcu,
  Sram1 = 0xdu,
  Sram0Contested = 0xeu,
  Sram0 = 0xfu,
  XipMainContested = 0x10u,
  XipMain = 0x11u,
  RomContested = 0x12u,
  Rom = 0x13u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Busctrl {
  struct BusPriority : mmio::Register<BusPriority, mmio::access::RW, AtomicOps> {
    using Proc0 = mmio::FlagField<BusPriority, 0>;
    using Proc1 = mmio::FlagField<BusPriority, 4>;
    using DmaR = mmio::FlagField<BusPriority, 8>;
    using DmaW = mmio::FlagField<BusPriority, 12>;
  };
  struct BusPriorityAck : mmio::Register<BusPriorityAck, mmio::access::RO, AtomicOps> {
    using BusPriorityAckField = mmio::FlagField<BusPriorityAck, 0>;
  };
  struct Perfctr0 : mmio::Register<Perfctr0, mmio::access::RW1C, AtomicOps> {
    using Perfctr0Field = mmio::Field<Perfctr0, 0, 24>;
  };
  struct Perfsel0 : mmio::Register<Perfsel0, mmio::access::RW, AtomicOps> {
    using Perfsel0Field = mmio::EnumField<Perfsel0, 0, 5, BusctrlPerfsel0Perfsel0>;
  };
  struct Perfctr1 : mmio::Register<Perfctr1, mmio::access::RW1C, AtomicOps> {
    using Perfctr1Field = mmio::Field<Perfctr1, 0, 24>;
  };
  struct Perfsel1 : mmio::Register<Perfsel1, mmio::access::RW, AtomicOps> {
    using Perfsel1Field = mmio::EnumField<Perfsel1, 0, 5, BusctrlPerfsel1Perfsel1>;
  };
  struct Perfctr2 : mmio::Register<Perfctr2, mmio::access::RW1C, AtomicOps> {
    using Perfctr2Field = mmio::Field<Perfctr2, 0, 24>;
  };
  struct Perfsel2 : mmio::Register<Perfsel2, mmio::access::RW, AtomicOps> {
    using Perfsel2Field = mmio::EnumField<Perfsel2, 0, 5, BusctrlPerfsel2Perfsel2>;
  };
  struct Perfctr3 : mmio::Register<Perfctr3, mmio::access::RW1C, AtomicOps> {
    using Perfctr3Field = mmio::Field<Perfctr3, 0, 24>;
  };
  struct Perfsel3 : mmio::Register<Perfsel3, mmio::access::RW, AtomicOps> {
    using Perfsel3Field = mmio::EnumField<Perfsel3, 0, 5, BusctrlPerfsel3Perfsel3>;
  };

  BusPriority bus_priority;  // 0x0000
  BusPriorityAck bus_priority_ack;  // 0x0004
  Perfctr0 perfctr0;  // 0x0008
  Perfsel0 perfsel0;  // 0x000c
  Perfctr1 perfctr1;  // 0x0010
  Perfsel1 perfsel1;  // 0x0014
  Perfctr2 perfctr2;  // 0x0018
  Perfsel2 perfsel2;  // 0x001c
  Perfctr3 perfctr3;  // 0x0020
  Perfsel3 perfsel3;  // 0x0024
};

inline constexpr std::uintptr_t kBusctrlBase = 0x40030000u;
inline Busctrl<mmio::Rp2040AtomicOps>& busctrl() noexcept {
  return addr::mmio_at<Busctrl<mmio::Rp2040AtomicOps>, kBusctrlBase>();
}

using HwBusctrl = Busctrl<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwBusctrl>);
static_assert(sizeof(HwBusctrl) == 0x0028);
static_assert(offsetof(HwBusctrl, bus_priority) == 0x0000);
static_assert(offsetof(HwBusctrl, bus_priority_ack) == 0x0004);
static_assert(offsetof(HwBusctrl, perfctr0) == 0x0008);
static_assert(offsetof(HwBusctrl, perfsel0) == 0x000c);
static_assert(offsetof(HwBusctrl, perfctr1) == 0x0010);
static_assert(offsetof(HwBusctrl, perfsel1) == 0x0014);
static_assert(offsetof(HwBusctrl, perfctr2) == 0x0018);
static_assert(offsetof(HwBusctrl, perfsel2) == 0x001c);
static_assert(offsetof(HwBusctrl, perfctr3) == 0x0020);
static_assert(offsetof(HwBusctrl, perfsel3) == 0x0024);

}  // namespace rp2040::regs::svd

#endif
