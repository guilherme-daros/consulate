#ifndef CONSULATE_RP2040_REGS_SVD_IOQSPI_HPP
#define CONSULATE_RP2040_REGS_SVD_IOQSPI_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: IO_QSPI

namespace rp2040::regs::svd {

enum class IoQspiGpioQspiSclkCtrlFuncsel : std::uint32_t {
  XipSclk = 0x0u,
  Sio30 = 0x5u,
  Null = 0x1fu,
};

enum class IoQspiGpioQspiSclkCtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSclkCtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoQspiGpioQspiSclkCtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSclkCtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSsCtrlFuncsel : std::uint32_t {
  XipSsN = 0x0u,
  Sio31 = 0x5u,
  Null = 0x1fu,
};

enum class IoQspiGpioQspiSsCtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSsCtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoQspiGpioQspiSsCtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSsCtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd0CtrlFuncsel : std::uint32_t {
  XipSd0 = 0x0u,
  Sio32 = 0x5u,
  Null = 0x1fu,
};

enum class IoQspiGpioQspiSd0CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd0CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoQspiGpioQspiSd0CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd0CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd1CtrlFuncsel : std::uint32_t {
  XipSd1 = 0x0u,
  Sio33 = 0x5u,
  Null = 0x1fu,
};

enum class IoQspiGpioQspiSd1CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd1CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoQspiGpioQspiSd1CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd1CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd2CtrlFuncsel : std::uint32_t {
  XipSd2 = 0x0u,
  Sio34 = 0x5u,
  Null = 0x1fu,
};

enum class IoQspiGpioQspiSd2CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd2CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoQspiGpioQspiSd2CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd2CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd3CtrlFuncsel : std::uint32_t {
  XipSd3 = 0x0u,
  Sio35 = 0x5u,
  Null = 0x1fu,
};

enum class IoQspiGpioQspiSd3CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd3CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoQspiGpioQspiSd3CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoQspiGpioQspiSd3CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct IoQspi {
  struct GpioQspiSclkStatus : mmio::Register<GpioQspiSclkStatus, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<GpioQspiSclkStatus, 8>;
    using Outtopad = mmio::FlagField<GpioQspiSclkStatus, 9>;
    using Oefromperi = mmio::FlagField<GpioQspiSclkStatus, 12>;
    using Oetopad = mmio::FlagField<GpioQspiSclkStatus, 13>;
    using Infrompad = mmio::FlagField<GpioQspiSclkStatus, 17>;
    using Intoperi = mmio::FlagField<GpioQspiSclkStatus, 19>;
    using Irqfrompad = mmio::FlagField<GpioQspiSclkStatus, 24>;
    using Irqtoproc = mmio::FlagField<GpioQspiSclkStatus, 26>;
  };
  struct GpioQspiSclkCtrl : mmio::Register<GpioQspiSclkCtrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<GpioQspiSclkCtrl, 0, 5, IoQspiGpioQspiSclkCtrlFuncsel>;
    using Outover = mmio::EnumField<GpioQspiSclkCtrl, 8, 2, IoQspiGpioQspiSclkCtrlOutover>;
    using Oeover = mmio::EnumField<GpioQspiSclkCtrl, 12, 2, IoQspiGpioQspiSclkCtrlOeover>;
    using Inover = mmio::EnumField<GpioQspiSclkCtrl, 16, 2, IoQspiGpioQspiSclkCtrlInover>;
    using Irqover = mmio::EnumField<GpioQspiSclkCtrl, 28, 2, IoQspiGpioQspiSclkCtrlIrqover>;
  };
  struct GpioQspiSsStatus : mmio::Register<GpioQspiSsStatus, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<GpioQspiSsStatus, 8>;
    using Outtopad = mmio::FlagField<GpioQspiSsStatus, 9>;
    using Oefromperi = mmio::FlagField<GpioQspiSsStatus, 12>;
    using Oetopad = mmio::FlagField<GpioQspiSsStatus, 13>;
    using Infrompad = mmio::FlagField<GpioQspiSsStatus, 17>;
    using Intoperi = mmio::FlagField<GpioQspiSsStatus, 19>;
    using Irqfrompad = mmio::FlagField<GpioQspiSsStatus, 24>;
    using Irqtoproc = mmio::FlagField<GpioQspiSsStatus, 26>;
  };
  struct GpioQspiSsCtrl : mmio::Register<GpioQspiSsCtrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<GpioQspiSsCtrl, 0, 5, IoQspiGpioQspiSsCtrlFuncsel>;
    using Outover = mmio::EnumField<GpioQspiSsCtrl, 8, 2, IoQspiGpioQspiSsCtrlOutover>;
    using Oeover = mmio::EnumField<GpioQspiSsCtrl, 12, 2, IoQspiGpioQspiSsCtrlOeover>;
    using Inover = mmio::EnumField<GpioQspiSsCtrl, 16, 2, IoQspiGpioQspiSsCtrlInover>;
    using Irqover = mmio::EnumField<GpioQspiSsCtrl, 28, 2, IoQspiGpioQspiSsCtrlIrqover>;
  };
  struct GpioQspiSd0Status : mmio::Register<GpioQspiSd0Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<GpioQspiSd0Status, 8>;
    using Outtopad = mmio::FlagField<GpioQspiSd0Status, 9>;
    using Oefromperi = mmio::FlagField<GpioQspiSd0Status, 12>;
    using Oetopad = mmio::FlagField<GpioQspiSd0Status, 13>;
    using Infrompad = mmio::FlagField<GpioQspiSd0Status, 17>;
    using Intoperi = mmio::FlagField<GpioQspiSd0Status, 19>;
    using Irqfrompad = mmio::FlagField<GpioQspiSd0Status, 24>;
    using Irqtoproc = mmio::FlagField<GpioQspiSd0Status, 26>;
  };
  struct GpioQspiSd0Ctrl : mmio::Register<GpioQspiSd0Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<GpioQspiSd0Ctrl, 0, 5, IoQspiGpioQspiSd0CtrlFuncsel>;
    using Outover = mmio::EnumField<GpioQspiSd0Ctrl, 8, 2, IoQspiGpioQspiSd0CtrlOutover>;
    using Oeover = mmio::EnumField<GpioQspiSd0Ctrl, 12, 2, IoQspiGpioQspiSd0CtrlOeover>;
    using Inover = mmio::EnumField<GpioQspiSd0Ctrl, 16, 2, IoQspiGpioQspiSd0CtrlInover>;
    using Irqover = mmio::EnumField<GpioQspiSd0Ctrl, 28, 2, IoQspiGpioQspiSd0CtrlIrqover>;
  };
  struct GpioQspiSd1Status : mmio::Register<GpioQspiSd1Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<GpioQspiSd1Status, 8>;
    using Outtopad = mmio::FlagField<GpioQspiSd1Status, 9>;
    using Oefromperi = mmio::FlagField<GpioQspiSd1Status, 12>;
    using Oetopad = mmio::FlagField<GpioQspiSd1Status, 13>;
    using Infrompad = mmio::FlagField<GpioQspiSd1Status, 17>;
    using Intoperi = mmio::FlagField<GpioQspiSd1Status, 19>;
    using Irqfrompad = mmio::FlagField<GpioQspiSd1Status, 24>;
    using Irqtoproc = mmio::FlagField<GpioQspiSd1Status, 26>;
  };
  struct GpioQspiSd1Ctrl : mmio::Register<GpioQspiSd1Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<GpioQspiSd1Ctrl, 0, 5, IoQspiGpioQspiSd1CtrlFuncsel>;
    using Outover = mmio::EnumField<GpioQspiSd1Ctrl, 8, 2, IoQspiGpioQspiSd1CtrlOutover>;
    using Oeover = mmio::EnumField<GpioQspiSd1Ctrl, 12, 2, IoQspiGpioQspiSd1CtrlOeover>;
    using Inover = mmio::EnumField<GpioQspiSd1Ctrl, 16, 2, IoQspiGpioQspiSd1CtrlInover>;
    using Irqover = mmio::EnumField<GpioQspiSd1Ctrl, 28, 2, IoQspiGpioQspiSd1CtrlIrqover>;
  };
  struct GpioQspiSd2Status : mmio::Register<GpioQspiSd2Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<GpioQspiSd2Status, 8>;
    using Outtopad = mmio::FlagField<GpioQspiSd2Status, 9>;
    using Oefromperi = mmio::FlagField<GpioQspiSd2Status, 12>;
    using Oetopad = mmio::FlagField<GpioQspiSd2Status, 13>;
    using Infrompad = mmio::FlagField<GpioQspiSd2Status, 17>;
    using Intoperi = mmio::FlagField<GpioQspiSd2Status, 19>;
    using Irqfrompad = mmio::FlagField<GpioQspiSd2Status, 24>;
    using Irqtoproc = mmio::FlagField<GpioQspiSd2Status, 26>;
  };
  struct GpioQspiSd2Ctrl : mmio::Register<GpioQspiSd2Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<GpioQspiSd2Ctrl, 0, 5, IoQspiGpioQspiSd2CtrlFuncsel>;
    using Outover = mmio::EnumField<GpioQspiSd2Ctrl, 8, 2, IoQspiGpioQspiSd2CtrlOutover>;
    using Oeover = mmio::EnumField<GpioQspiSd2Ctrl, 12, 2, IoQspiGpioQspiSd2CtrlOeover>;
    using Inover = mmio::EnumField<GpioQspiSd2Ctrl, 16, 2, IoQspiGpioQspiSd2CtrlInover>;
    using Irqover = mmio::EnumField<GpioQspiSd2Ctrl, 28, 2, IoQspiGpioQspiSd2CtrlIrqover>;
  };
  struct GpioQspiSd3Status : mmio::Register<GpioQspiSd3Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<GpioQspiSd3Status, 8>;
    using Outtopad = mmio::FlagField<GpioQspiSd3Status, 9>;
    using Oefromperi = mmio::FlagField<GpioQspiSd3Status, 12>;
    using Oetopad = mmio::FlagField<GpioQspiSd3Status, 13>;
    using Infrompad = mmio::FlagField<GpioQspiSd3Status, 17>;
    using Intoperi = mmio::FlagField<GpioQspiSd3Status, 19>;
    using Irqfrompad = mmio::FlagField<GpioQspiSd3Status, 24>;
    using Irqtoproc = mmio::FlagField<GpioQspiSd3Status, 26>;
  };
  struct GpioQspiSd3Ctrl : mmio::Register<GpioQspiSd3Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<GpioQspiSd3Ctrl, 0, 5, IoQspiGpioQspiSd3CtrlFuncsel>;
    using Outover = mmio::EnumField<GpioQspiSd3Ctrl, 8, 2, IoQspiGpioQspiSd3CtrlOutover>;
    using Oeover = mmio::EnumField<GpioQspiSd3Ctrl, 12, 2, IoQspiGpioQspiSd3CtrlOeover>;
    using Inover = mmio::EnumField<GpioQspiSd3Ctrl, 16, 2, IoQspiGpioQspiSd3CtrlInover>;
    using Irqover = mmio::EnumField<GpioQspiSd3Ctrl, 28, 2, IoQspiGpioQspiSd3CtrlIrqover>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RW1C, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Intr, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Intr, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Intr, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Intr, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Intr, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Intr, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Intr, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Intr, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Intr, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Intr, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Intr, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Intr, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Intr, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Intr, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Intr, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Intr, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Intr, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Intr, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Intr, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Intr, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Intr, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Intr, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Intr, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Intr, 23>;
  };
  struct Proc0Inte : mmio::Register<Proc0Inte, mmio::access::RW, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Proc0Inte, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Proc0Inte, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Proc0Inte, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Proc0Inte, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Proc0Inte, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Proc0Inte, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Proc0Inte, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Proc0Inte, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Proc0Inte, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Proc0Inte, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Proc0Inte, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Proc0Inte, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Proc0Inte, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Proc0Inte, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Proc0Inte, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Proc0Inte, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Proc0Inte, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Proc0Inte, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Proc0Inte, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Proc0Inte, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Proc0Inte, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Proc0Inte, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Proc0Inte, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Proc0Inte, 23>;
  };
  struct Proc0Intf : mmio::Register<Proc0Intf, mmio::access::RW, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Proc0Intf, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Proc0Intf, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Proc0Intf, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Proc0Intf, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Proc0Intf, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Proc0Intf, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Proc0Intf, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Proc0Intf, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Proc0Intf, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Proc0Intf, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Proc0Intf, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Proc0Intf, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Proc0Intf, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Proc0Intf, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Proc0Intf, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Proc0Intf, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Proc0Intf, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Proc0Intf, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Proc0Intf, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Proc0Intf, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Proc0Intf, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Proc0Intf, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Proc0Intf, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Proc0Intf, 23>;
  };
  struct Proc0Ints : mmio::Register<Proc0Ints, mmio::access::RO, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Proc0Ints, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Proc0Ints, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Proc0Ints, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Proc0Ints, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Proc0Ints, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Proc0Ints, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Proc0Ints, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Proc0Ints, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Proc0Ints, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Proc0Ints, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Proc0Ints, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Proc0Ints, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Proc0Ints, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Proc0Ints, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Proc0Ints, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Proc0Ints, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Proc0Ints, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Proc0Ints, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Proc0Ints, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Proc0Ints, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Proc0Ints, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Proc0Ints, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Proc0Ints, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Proc0Ints, 23>;
  };
  struct Proc1Inte : mmio::Register<Proc1Inte, mmio::access::RW, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Proc1Inte, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Proc1Inte, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Proc1Inte, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Proc1Inte, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Proc1Inte, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Proc1Inte, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Proc1Inte, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Proc1Inte, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Proc1Inte, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Proc1Inte, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Proc1Inte, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Proc1Inte, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Proc1Inte, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Proc1Inte, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Proc1Inte, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Proc1Inte, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Proc1Inte, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Proc1Inte, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Proc1Inte, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Proc1Inte, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Proc1Inte, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Proc1Inte, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Proc1Inte, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Proc1Inte, 23>;
  };
  struct Proc1Intf : mmio::Register<Proc1Intf, mmio::access::RW, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Proc1Intf, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Proc1Intf, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Proc1Intf, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Proc1Intf, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Proc1Intf, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Proc1Intf, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Proc1Intf, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Proc1Intf, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Proc1Intf, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Proc1Intf, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Proc1Intf, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Proc1Intf, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Proc1Intf, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Proc1Intf, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Proc1Intf, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Proc1Intf, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Proc1Intf, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Proc1Intf, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Proc1Intf, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Proc1Intf, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Proc1Intf, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Proc1Intf, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Proc1Intf, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Proc1Intf, 23>;
  };
  struct Proc1Ints : mmio::Register<Proc1Ints, mmio::access::RO, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<Proc1Ints, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<Proc1Ints, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<Proc1Ints, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<Proc1Ints, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<Proc1Ints, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<Proc1Ints, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<Proc1Ints, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<Proc1Ints, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<Proc1Ints, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<Proc1Ints, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<Proc1Ints, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<Proc1Ints, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<Proc1Ints, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<Proc1Ints, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<Proc1Ints, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<Proc1Ints, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<Proc1Ints, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<Proc1Ints, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<Proc1Ints, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<Proc1Ints, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<Proc1Ints, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<Proc1Ints, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<Proc1Ints, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<Proc1Ints, 23>;
  };
  struct DormantWakeInte : mmio::Register<DormantWakeInte, mmio::access::RW, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<DormantWakeInte, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<DormantWakeInte, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<DormantWakeInte, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<DormantWakeInte, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<DormantWakeInte, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<DormantWakeInte, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<DormantWakeInte, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<DormantWakeInte, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<DormantWakeInte, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<DormantWakeInte, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<DormantWakeInte, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<DormantWakeInte, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<DormantWakeInte, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<DormantWakeInte, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<DormantWakeInte, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<DormantWakeInte, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<DormantWakeInte, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<DormantWakeInte, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<DormantWakeInte, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<DormantWakeInte, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<DormantWakeInte, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<DormantWakeInte, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<DormantWakeInte, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<DormantWakeInte, 23>;
  };
  struct DormantWakeIntf : mmio::Register<DormantWakeIntf, mmio::access::RW, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<DormantWakeIntf, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<DormantWakeIntf, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<DormantWakeIntf, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<DormantWakeIntf, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<DormantWakeIntf, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<DormantWakeIntf, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<DormantWakeIntf, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<DormantWakeIntf, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<DormantWakeIntf, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<DormantWakeIntf, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<DormantWakeIntf, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<DormantWakeIntf, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<DormantWakeIntf, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<DormantWakeIntf, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<DormantWakeIntf, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<DormantWakeIntf, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<DormantWakeIntf, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<DormantWakeIntf, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<DormantWakeIntf, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<DormantWakeIntf, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<DormantWakeIntf, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<DormantWakeIntf, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<DormantWakeIntf, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<DormantWakeIntf, 23>;
  };
  struct DormantWakeInts : mmio::Register<DormantWakeInts, mmio::access::RO, AtomicOps> {
    using GpioQspiSclkLevelLow = mmio::FlagField<DormantWakeInts, 0>;
    using GpioQspiSclkLevelHigh = mmio::FlagField<DormantWakeInts, 1>;
    using GpioQspiSclkEdgeLow = mmio::FlagField<DormantWakeInts, 2>;
    using GpioQspiSclkEdgeHigh = mmio::FlagField<DormantWakeInts, 3>;
    using GpioQspiSsLevelLow = mmio::FlagField<DormantWakeInts, 4>;
    using GpioQspiSsLevelHigh = mmio::FlagField<DormantWakeInts, 5>;
    using GpioQspiSsEdgeLow = mmio::FlagField<DormantWakeInts, 6>;
    using GpioQspiSsEdgeHigh = mmio::FlagField<DormantWakeInts, 7>;
    using GpioQspiSd0LevelLow = mmio::FlagField<DormantWakeInts, 8>;
    using GpioQspiSd0LevelHigh = mmio::FlagField<DormantWakeInts, 9>;
    using GpioQspiSd0EdgeLow = mmio::FlagField<DormantWakeInts, 10>;
    using GpioQspiSd0EdgeHigh = mmio::FlagField<DormantWakeInts, 11>;
    using GpioQspiSd1LevelLow = mmio::FlagField<DormantWakeInts, 12>;
    using GpioQspiSd1LevelHigh = mmio::FlagField<DormantWakeInts, 13>;
    using GpioQspiSd1EdgeLow = mmio::FlagField<DormantWakeInts, 14>;
    using GpioQspiSd1EdgeHigh = mmio::FlagField<DormantWakeInts, 15>;
    using GpioQspiSd2LevelLow = mmio::FlagField<DormantWakeInts, 16>;
    using GpioQspiSd2LevelHigh = mmio::FlagField<DormantWakeInts, 17>;
    using GpioQspiSd2EdgeLow = mmio::FlagField<DormantWakeInts, 18>;
    using GpioQspiSd2EdgeHigh = mmio::FlagField<DormantWakeInts, 19>;
    using GpioQspiSd3LevelLow = mmio::FlagField<DormantWakeInts, 20>;
    using GpioQspiSd3LevelHigh = mmio::FlagField<DormantWakeInts, 21>;
    using GpioQspiSd3EdgeLow = mmio::FlagField<DormantWakeInts, 22>;
    using GpioQspiSd3EdgeHigh = mmio::FlagField<DormantWakeInts, 23>;
  };

  GpioQspiSclkStatus gpio_qspi_sclk_status;  // 0x0000
  GpioQspiSclkCtrl gpio_qspi_sclk_ctrl;  // 0x0004
  GpioQspiSsStatus gpio_qspi_ss_status;  // 0x0008
  GpioQspiSsCtrl gpio_qspi_ss_ctrl;  // 0x000c
  GpioQspiSd0Status gpio_qspi_sd0_status;  // 0x0010
  GpioQspiSd0Ctrl gpio_qspi_sd0_ctrl;  // 0x0014
  GpioQspiSd1Status gpio_qspi_sd1_status;  // 0x0018
  GpioQspiSd1Ctrl gpio_qspi_sd1_ctrl;  // 0x001c
  GpioQspiSd2Status gpio_qspi_sd2_status;  // 0x0020
  GpioQspiSd2Ctrl gpio_qspi_sd2_ctrl;  // 0x0024
  GpioQspiSd3Status gpio_qspi_sd3_status;  // 0x0028
  GpioQspiSd3Ctrl gpio_qspi_sd3_ctrl;  // 0x002c
  Intr intr;  // 0x0030
  Proc0Inte proc0_inte;  // 0x0034
  Proc0Intf proc0_intf;  // 0x0038
  Proc0Ints proc0_ints;  // 0x003c
  Proc1Inte proc1_inte;  // 0x0040
  Proc1Intf proc1_intf;  // 0x0044
  Proc1Ints proc1_ints;  // 0x0048
  DormantWakeInte dormant_wake_inte;  // 0x004c
  DormantWakeIntf dormant_wake_intf;  // 0x0050
  DormantWakeInts dormant_wake_ints;  // 0x0054
};

inline constexpr std::uintptr_t kIoQspiBase = 0x40018000u;
inline IoQspi<mmio::Rp2040AtomicOps>& ioqspi() noexcept {
  return addr::mmio_at<IoQspi<mmio::Rp2040AtomicOps>, kIoQspiBase>();
}

using HwIoQspi = IoQspi<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwIoQspi>);
static_assert(sizeof(HwIoQspi) == 0x0058);
static_assert(offsetof(HwIoQspi, gpio_qspi_sclk_status) == 0x0000);
static_assert(offsetof(HwIoQspi, gpio_qspi_sclk_ctrl) == 0x0004);
static_assert(offsetof(HwIoQspi, gpio_qspi_ss_status) == 0x0008);
static_assert(offsetof(HwIoQspi, gpio_qspi_ss_ctrl) == 0x000c);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd0_status) == 0x0010);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd0_ctrl) == 0x0014);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd1_status) == 0x0018);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd1_ctrl) == 0x001c);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd2_status) == 0x0020);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd2_ctrl) == 0x0024);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd3_status) == 0x0028);
static_assert(offsetof(HwIoQspi, gpio_qspi_sd3_ctrl) == 0x002c);
static_assert(offsetof(HwIoQspi, intr) == 0x0030);
static_assert(offsetof(HwIoQspi, proc0_inte) == 0x0034);
static_assert(offsetof(HwIoQspi, proc0_intf) == 0x0038);
static_assert(offsetof(HwIoQspi, proc0_ints) == 0x003c);
static_assert(offsetof(HwIoQspi, proc1_inte) == 0x0040);
static_assert(offsetof(HwIoQspi, proc1_intf) == 0x0044);
static_assert(offsetof(HwIoQspi, proc1_ints) == 0x0048);
static_assert(offsetof(HwIoQspi, dormant_wake_inte) == 0x004c);
static_assert(offsetof(HwIoQspi, dormant_wake_intf) == 0x0050);
static_assert(offsetof(HwIoQspi, dormant_wake_ints) == 0x0054);

}  // namespace rp2040::regs::svd

#endif
