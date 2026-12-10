#ifndef CONSULATE_RP2040_REGS_SVD_CLOCKS_HPP
#define CONSULATE_RP2040_REGS_SVD_CLOCKS_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: CLOCKS

namespace rp2040::regs::svd {

enum class ClocksClkGpout0CtrlAuxsrc : std::uint32_t {
  ClksrcPllSys = 0x0u,
  ClksrcGpin0 = 0x1u,
  ClksrcGpin1 = 0x2u,
  ClksrcPllUsb = 0x3u,
  RoscClksrc = 0x4u,
  XoscClksrc = 0x5u,
  ClkSys = 0x6u,
  ClkUsb = 0x7u,
  ClkAdc = 0x8u,
  ClkRtc = 0x9u,
  ClkRef = 0xau,
};

enum class ClocksClkGpout1CtrlAuxsrc : std::uint32_t {
  ClksrcPllSys = 0x0u,
  ClksrcGpin0 = 0x1u,
  ClksrcGpin1 = 0x2u,
  ClksrcPllUsb = 0x3u,
  RoscClksrc = 0x4u,
  XoscClksrc = 0x5u,
  ClkSys = 0x6u,
  ClkUsb = 0x7u,
  ClkAdc = 0x8u,
  ClkRtc = 0x9u,
  ClkRef = 0xau,
};

enum class ClocksClkGpout2CtrlAuxsrc : std::uint32_t {
  ClksrcPllSys = 0x0u,
  ClksrcGpin0 = 0x1u,
  ClksrcGpin1 = 0x2u,
  ClksrcPllUsb = 0x3u,
  RoscClksrcPh = 0x4u,
  XoscClksrc = 0x5u,
  ClkSys = 0x6u,
  ClkUsb = 0x7u,
  ClkAdc = 0x8u,
  ClkRtc = 0x9u,
  ClkRef = 0xau,
};

enum class ClocksClkGpout3CtrlAuxsrc : std::uint32_t {
  ClksrcPllSys = 0x0u,
  ClksrcGpin0 = 0x1u,
  ClksrcGpin1 = 0x2u,
  ClksrcPllUsb = 0x3u,
  RoscClksrcPh = 0x4u,
  XoscClksrc = 0x5u,
  ClkSys = 0x6u,
  ClkUsb = 0x7u,
  ClkAdc = 0x8u,
  ClkRtc = 0x9u,
  ClkRef = 0xau,
};

enum class ClocksClkRefCtrlSrc : std::uint32_t {
  RoscClksrcPh = 0x0u,
  ClksrcClkRefAux = 0x1u,
  XoscClksrc = 0x2u,
};

enum class ClocksClkRefCtrlAuxsrc : std::uint32_t {
  ClksrcPllUsb = 0x0u,
  ClksrcGpin0 = 0x1u,
  ClksrcGpin1 = 0x2u,
};

enum class ClocksClkSysCtrlAuxsrc : std::uint32_t {
  ClksrcPllSys = 0x0u,
  ClksrcPllUsb = 0x1u,
  RoscClksrc = 0x2u,
  XoscClksrc = 0x3u,
  ClksrcGpin0 = 0x4u,
  ClksrcGpin1 = 0x5u,
};

enum class ClocksClkPeriCtrlAuxsrc : std::uint32_t {
  ClkSys = 0x0u,
  ClksrcPllSys = 0x1u,
  ClksrcPllUsb = 0x2u,
  RoscClksrcPh = 0x3u,
  XoscClksrc = 0x4u,
  ClksrcGpin0 = 0x5u,
  ClksrcGpin1 = 0x6u,
};

enum class ClocksClkUsbCtrlAuxsrc : std::uint32_t {
  ClksrcPllUsb = 0x0u,
  ClksrcPllSys = 0x1u,
  RoscClksrcPh = 0x2u,
  XoscClksrc = 0x3u,
  ClksrcGpin0 = 0x4u,
  ClksrcGpin1 = 0x5u,
};

enum class ClocksClkAdcCtrlAuxsrc : std::uint32_t {
  ClksrcPllUsb = 0x0u,
  ClksrcPllSys = 0x1u,
  RoscClksrcPh = 0x2u,
  XoscClksrc = 0x3u,
  ClksrcGpin0 = 0x4u,
  ClksrcGpin1 = 0x5u,
};

enum class ClocksClkRtcCtrlAuxsrc : std::uint32_t {
  ClksrcPllUsb = 0x0u,
  ClksrcPllSys = 0x1u,
  RoscClksrcPh = 0x2u,
  XoscClksrc = 0x3u,
  ClksrcGpin0 = 0x4u,
  ClksrcGpin1 = 0x5u,
};

enum class ClocksFc0SrcFc0Src : std::uint32_t {
  Null = 0x0u,
  PllSysClksrcPrimary = 0x1u,
  PllUsbClksrcPrimary = 0x2u,
  RoscClksrc = 0x3u,
  RoscClksrcPh = 0x4u,
  XoscClksrc = 0x5u,
  ClksrcGpin0 = 0x6u,
  ClksrcGpin1 = 0x7u,
  ClkRef = 0x8u,
  ClkSys = 0x9u,
  ClkPeri = 0xau,
  ClkUsb = 0xbu,
  ClkAdc = 0xcu,
  ClkRtc = 0xdu,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Clocks {
  struct ClkGpout0Ctrl : mmio::Register<ClkGpout0Ctrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkGpout0Ctrl, 5, 4, ClocksClkGpout0CtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkGpout0Ctrl, 10>;
    using Enable = mmio::FlagField<ClkGpout0Ctrl, 11>;
    using Dc50 = mmio::FlagField<ClkGpout0Ctrl, 12>;
    using Phase = mmio::Field<ClkGpout0Ctrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkGpout0Ctrl, 20>;
  };
  struct ClkGpout0Div : mmio::Register<ClkGpout0Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<ClkGpout0Div, 0, 8>;
    using Int_ = mmio::Field<ClkGpout0Div, 8, 24>;
  };
  struct ClkGpout0Selected : mmio::Register<ClkGpout0Selected, mmio::access::RO, AtomicOps> {
    using ClkGpout0SelectedField = mmio::Field<ClkGpout0Selected, 0, 32>;
  };
  struct ClkGpout1Ctrl : mmio::Register<ClkGpout1Ctrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkGpout1Ctrl, 5, 4, ClocksClkGpout1CtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkGpout1Ctrl, 10>;
    using Enable = mmio::FlagField<ClkGpout1Ctrl, 11>;
    using Dc50 = mmio::FlagField<ClkGpout1Ctrl, 12>;
    using Phase = mmio::Field<ClkGpout1Ctrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkGpout1Ctrl, 20>;
  };
  struct ClkGpout1Div : mmio::Register<ClkGpout1Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<ClkGpout1Div, 0, 8>;
    using Int_ = mmio::Field<ClkGpout1Div, 8, 24>;
  };
  struct ClkGpout1Selected : mmio::Register<ClkGpout1Selected, mmio::access::RO, AtomicOps> {
    using ClkGpout1SelectedField = mmio::Field<ClkGpout1Selected, 0, 32>;
  };
  struct ClkGpout2Ctrl : mmio::Register<ClkGpout2Ctrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkGpout2Ctrl, 5, 4, ClocksClkGpout2CtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkGpout2Ctrl, 10>;
    using Enable = mmio::FlagField<ClkGpout2Ctrl, 11>;
    using Dc50 = mmio::FlagField<ClkGpout2Ctrl, 12>;
    using Phase = mmio::Field<ClkGpout2Ctrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkGpout2Ctrl, 20>;
  };
  struct ClkGpout2Div : mmio::Register<ClkGpout2Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<ClkGpout2Div, 0, 8>;
    using Int_ = mmio::Field<ClkGpout2Div, 8, 24>;
  };
  struct ClkGpout2Selected : mmio::Register<ClkGpout2Selected, mmio::access::RO, AtomicOps> {
    using ClkGpout2SelectedField = mmio::Field<ClkGpout2Selected, 0, 32>;
  };
  struct ClkGpout3Ctrl : mmio::Register<ClkGpout3Ctrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkGpout3Ctrl, 5, 4, ClocksClkGpout3CtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkGpout3Ctrl, 10>;
    using Enable = mmio::FlagField<ClkGpout3Ctrl, 11>;
    using Dc50 = mmio::FlagField<ClkGpout3Ctrl, 12>;
    using Phase = mmio::Field<ClkGpout3Ctrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkGpout3Ctrl, 20>;
  };
  struct ClkGpout3Div : mmio::Register<ClkGpout3Div, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<ClkGpout3Div, 0, 8>;
    using Int_ = mmio::Field<ClkGpout3Div, 8, 24>;
  };
  struct ClkGpout3Selected : mmio::Register<ClkGpout3Selected, mmio::access::RO, AtomicOps> {
    using ClkGpout3SelectedField = mmio::Field<ClkGpout3Selected, 0, 32>;
  };
  struct ClkRefCtrl : mmio::Register<ClkRefCtrl, mmio::access::RW, AtomicOps> {
    using Src = mmio::EnumField<ClkRefCtrl, 0, 2, ClocksClkRefCtrlSrc>;
    using Auxsrc = mmio::EnumField<ClkRefCtrl, 5, 2, ClocksClkRefCtrlAuxsrc>;
  };
  struct ClkRefDiv : mmio::Register<ClkRefDiv, mmio::access::RW, AtomicOps> {
    using Int_ = mmio::Field<ClkRefDiv, 8, 2>;
  };
  struct ClkRefSelected : mmio::Register<ClkRefSelected, mmio::access::RO, AtomicOps> {
    using ClkRefSelectedField = mmio::Field<ClkRefSelected, 0, 32>;
  };
  struct ClkSysCtrl : mmio::Register<ClkSysCtrl, mmio::access::RW, AtomicOps> {
    using Src = mmio::FlagField<ClkSysCtrl, 0>;
    using Auxsrc = mmio::EnumField<ClkSysCtrl, 5, 3, ClocksClkSysCtrlAuxsrc>;
  };
  struct ClkSysDiv : mmio::Register<ClkSysDiv, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<ClkSysDiv, 0, 8>;
    using Int_ = mmio::Field<ClkSysDiv, 8, 24>;
  };
  struct ClkSysSelected : mmio::Register<ClkSysSelected, mmio::access::RO, AtomicOps> {
    using ClkSysSelectedField = mmio::Field<ClkSysSelected, 0, 32>;
  };
  struct ClkPeriCtrl : mmio::Register<ClkPeriCtrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkPeriCtrl, 5, 3, ClocksClkPeriCtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkPeriCtrl, 10>;
    using Enable = mmio::FlagField<ClkPeriCtrl, 11>;
  };
  struct ClkPeriSelected : mmio::Register<ClkPeriSelected, mmio::access::RO, AtomicOps> {
    using ClkPeriSelectedField = mmio::Field<ClkPeriSelected, 0, 32>;
  };
  struct ClkUsbCtrl : mmio::Register<ClkUsbCtrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkUsbCtrl, 5, 3, ClocksClkUsbCtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkUsbCtrl, 10>;
    using Enable = mmio::FlagField<ClkUsbCtrl, 11>;
    using Phase = mmio::Field<ClkUsbCtrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkUsbCtrl, 20>;
  };
  struct ClkUsbDiv : mmio::Register<ClkUsbDiv, mmio::access::RW, AtomicOps> {
    using Int_ = mmio::Field<ClkUsbDiv, 8, 2>;
  };
  struct ClkUsbSelected : mmio::Register<ClkUsbSelected, mmio::access::RO, AtomicOps> {
    using ClkUsbSelectedField = mmio::Field<ClkUsbSelected, 0, 32>;
  };
  struct ClkAdcCtrl : mmio::Register<ClkAdcCtrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkAdcCtrl, 5, 3, ClocksClkAdcCtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkAdcCtrl, 10>;
    using Enable = mmio::FlagField<ClkAdcCtrl, 11>;
    using Phase = mmio::Field<ClkAdcCtrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkAdcCtrl, 20>;
  };
  struct ClkAdcDiv : mmio::Register<ClkAdcDiv, mmio::access::RW, AtomicOps> {
    using Int_ = mmio::Field<ClkAdcDiv, 8, 2>;
  };
  struct ClkAdcSelected : mmio::Register<ClkAdcSelected, mmio::access::RO, AtomicOps> {
    using ClkAdcSelectedField = mmio::Field<ClkAdcSelected, 0, 32>;
  };
  struct ClkRtcCtrl : mmio::Register<ClkRtcCtrl, mmio::access::RW, AtomicOps> {
    using Auxsrc = mmio::EnumField<ClkRtcCtrl, 5, 3, ClocksClkRtcCtrlAuxsrc>;
    using Kill = mmio::FlagField<ClkRtcCtrl, 10>;
    using Enable = mmio::FlagField<ClkRtcCtrl, 11>;
    using Phase = mmio::Field<ClkRtcCtrl, 16, 2>;
    using Nudge = mmio::FlagField<ClkRtcCtrl, 20>;
  };
  struct ClkRtcDiv : mmio::Register<ClkRtcDiv, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<ClkRtcDiv, 0, 8>;
    using Int_ = mmio::Field<ClkRtcDiv, 8, 24>;
  };
  struct ClkRtcSelected : mmio::Register<ClkRtcSelected, mmio::access::RO, AtomicOps> {
    using ClkRtcSelectedField = mmio::Field<ClkRtcSelected, 0, 32>;
  };
  struct ClkSysResusCtrl : mmio::Register<ClkSysResusCtrl, mmio::access::RW, AtomicOps> {
    using Timeout = mmio::Field<ClkSysResusCtrl, 0, 8>;
    using Enable = mmio::FlagField<ClkSysResusCtrl, 8>;
    using Frce = mmio::FlagField<ClkSysResusCtrl, 12>;
    using Clear = mmio::FlagField<ClkSysResusCtrl, 16>;
  };
  struct ClkSysResusStatus : mmio::Register<ClkSysResusStatus, mmio::access::RO, AtomicOps> {
    using Resussed = mmio::FlagField<ClkSysResusStatus, 0>;
  };
  struct Fc0RefKhz : mmio::Register<Fc0RefKhz, mmio::access::RW, AtomicOps> {
    using Fc0RefKhzField = mmio::Field<Fc0RefKhz, 0, 20>;
  };
  struct Fc0MinKhz : mmio::Register<Fc0MinKhz, mmio::access::RW, AtomicOps> {
    using Fc0MinKhzField = mmio::Field<Fc0MinKhz, 0, 25>;
  };
  struct Fc0MaxKhz : mmio::Register<Fc0MaxKhz, mmio::access::RW, AtomicOps> {
    using Fc0MaxKhzField = mmio::Field<Fc0MaxKhz, 0, 25>;
  };
  struct Fc0Delay : mmio::Register<Fc0Delay, mmio::access::RW, AtomicOps> {
    using Fc0DelayField = mmio::Field<Fc0Delay, 0, 3>;
  };
  struct Fc0Interval : mmio::Register<Fc0Interval, mmio::access::RW, AtomicOps> {
    using Fc0IntervalField = mmio::Field<Fc0Interval, 0, 4>;
  };
  struct Fc0Src : mmio::Register<Fc0Src, mmio::access::RW, AtomicOps> {
    using Fc0SrcField = mmio::EnumField<Fc0Src, 0, 8, ClocksFc0SrcFc0Src>;
  };
  struct Fc0Status : mmio::Register<Fc0Status, mmio::access::RO, AtomicOps> {
    using Pass = mmio::FlagField<Fc0Status, 0>;
    using Done = mmio::FlagField<Fc0Status, 4>;
    using Running = mmio::FlagField<Fc0Status, 8>;
    using Waiting = mmio::FlagField<Fc0Status, 12>;
    using Fail = mmio::FlagField<Fc0Status, 16>;
    using Slow = mmio::FlagField<Fc0Status, 20>;
    using Fast = mmio::FlagField<Fc0Status, 24>;
    using Died = mmio::FlagField<Fc0Status, 28>;
  };
  struct Fc0Result : mmio::Register<Fc0Result, mmio::access::RO, AtomicOps> {
    using Frac = mmio::Field<Fc0Result, 0, 5>;
    using Khz = mmio::Field<Fc0Result, 5, 25>;
  };
  struct WakeEn0 : mmio::Register<WakeEn0, mmio::access::RW, AtomicOps> {
    using ClkSysClocks = mmio::FlagField<WakeEn0, 0>;
    using ClkAdcAdc = mmio::FlagField<WakeEn0, 1>;
    using ClkSysAdc = mmio::FlagField<WakeEn0, 2>;
    using ClkSysBusctrl = mmio::FlagField<WakeEn0, 3>;
    using ClkSysBusfabric = mmio::FlagField<WakeEn0, 4>;
    using ClkSysDma = mmio::FlagField<WakeEn0, 5>;
    using ClkSysI2c0 = mmio::FlagField<WakeEn0, 6>;
    using ClkSysI2c1 = mmio::FlagField<WakeEn0, 7>;
    using ClkSysIo = mmio::FlagField<WakeEn0, 8>;
    using ClkSysJtag = mmio::FlagField<WakeEn0, 9>;
    using ClkSysVregAndChipReset = mmio::FlagField<WakeEn0, 10>;
    using ClkSysPads = mmio::FlagField<WakeEn0, 11>;
    using ClkSysPio0 = mmio::FlagField<WakeEn0, 12>;
    using ClkSysPio1 = mmio::FlagField<WakeEn0, 13>;
    using ClkSysPllSys = mmio::FlagField<WakeEn0, 14>;
    using ClkSysPllUsb = mmio::FlagField<WakeEn0, 15>;
    using ClkSysPsm = mmio::FlagField<WakeEn0, 16>;
    using ClkSysPwm = mmio::FlagField<WakeEn0, 17>;
    using ClkSysResets = mmio::FlagField<WakeEn0, 18>;
    using ClkSysRom = mmio::FlagField<WakeEn0, 19>;
    using ClkSysRosc = mmio::FlagField<WakeEn0, 20>;
    using ClkRtcRtc = mmio::FlagField<WakeEn0, 21>;
    using ClkSysRtc = mmio::FlagField<WakeEn0, 22>;
    using ClkSysSio = mmio::FlagField<WakeEn0, 23>;
    using ClkPeriSpi0 = mmio::FlagField<WakeEn0, 24>;
    using ClkSysSpi0 = mmio::FlagField<WakeEn0, 25>;
    using ClkPeriSpi1 = mmio::FlagField<WakeEn0, 26>;
    using ClkSysSpi1 = mmio::FlagField<WakeEn0, 27>;
    using ClkSysSram0 = mmio::FlagField<WakeEn0, 28>;
    using ClkSysSram1 = mmio::FlagField<WakeEn0, 29>;
    using ClkSysSram2 = mmio::FlagField<WakeEn0, 30>;
    using ClkSysSram3 = mmio::FlagField<WakeEn0, 31>;
  };
  struct WakeEn1 : mmio::Register<WakeEn1, mmio::access::RW, AtomicOps> {
    using ClkSysSram4 = mmio::FlagField<WakeEn1, 0>;
    using ClkSysSram5 = mmio::FlagField<WakeEn1, 1>;
    using ClkSysSyscfg = mmio::FlagField<WakeEn1, 2>;
    using ClkSysSysinfo = mmio::FlagField<WakeEn1, 3>;
    using ClkSysTbman = mmio::FlagField<WakeEn1, 4>;
    using ClkSysTimer = mmio::FlagField<WakeEn1, 5>;
    using ClkPeriUart0 = mmio::FlagField<WakeEn1, 6>;
    using ClkSysUart0 = mmio::FlagField<WakeEn1, 7>;
    using ClkPeriUart1 = mmio::FlagField<WakeEn1, 8>;
    using ClkSysUart1 = mmio::FlagField<WakeEn1, 9>;
    using ClkSysUsbctrl = mmio::FlagField<WakeEn1, 10>;
    using ClkUsbUsbctrl = mmio::FlagField<WakeEn1, 11>;
    using ClkSysWatchdog = mmio::FlagField<WakeEn1, 12>;
    using ClkSysXip = mmio::FlagField<WakeEn1, 13>;
    using ClkSysXosc = mmio::FlagField<WakeEn1, 14>;
  };
  struct SleepEn0 : mmio::Register<SleepEn0, mmio::access::RW, AtomicOps> {
    using ClkSysClocks = mmio::FlagField<SleepEn0, 0>;
    using ClkAdcAdc = mmio::FlagField<SleepEn0, 1>;
    using ClkSysAdc = mmio::FlagField<SleepEn0, 2>;
    using ClkSysBusctrl = mmio::FlagField<SleepEn0, 3>;
    using ClkSysBusfabric = mmio::FlagField<SleepEn0, 4>;
    using ClkSysDma = mmio::FlagField<SleepEn0, 5>;
    using ClkSysI2c0 = mmio::FlagField<SleepEn0, 6>;
    using ClkSysI2c1 = mmio::FlagField<SleepEn0, 7>;
    using ClkSysIo = mmio::FlagField<SleepEn0, 8>;
    using ClkSysJtag = mmio::FlagField<SleepEn0, 9>;
    using ClkSysVregAndChipReset = mmio::FlagField<SleepEn0, 10>;
    using ClkSysPads = mmio::FlagField<SleepEn0, 11>;
    using ClkSysPio0 = mmio::FlagField<SleepEn0, 12>;
    using ClkSysPio1 = mmio::FlagField<SleepEn0, 13>;
    using ClkSysPllSys = mmio::FlagField<SleepEn0, 14>;
    using ClkSysPllUsb = mmio::FlagField<SleepEn0, 15>;
    using ClkSysPsm = mmio::FlagField<SleepEn0, 16>;
    using ClkSysPwm = mmio::FlagField<SleepEn0, 17>;
    using ClkSysResets = mmio::FlagField<SleepEn0, 18>;
    using ClkSysRom = mmio::FlagField<SleepEn0, 19>;
    using ClkSysRosc = mmio::FlagField<SleepEn0, 20>;
    using ClkRtcRtc = mmio::FlagField<SleepEn0, 21>;
    using ClkSysRtc = mmio::FlagField<SleepEn0, 22>;
    using ClkSysSio = mmio::FlagField<SleepEn0, 23>;
    using ClkPeriSpi0 = mmio::FlagField<SleepEn0, 24>;
    using ClkSysSpi0 = mmio::FlagField<SleepEn0, 25>;
    using ClkPeriSpi1 = mmio::FlagField<SleepEn0, 26>;
    using ClkSysSpi1 = mmio::FlagField<SleepEn0, 27>;
    using ClkSysSram0 = mmio::FlagField<SleepEn0, 28>;
    using ClkSysSram1 = mmio::FlagField<SleepEn0, 29>;
    using ClkSysSram2 = mmio::FlagField<SleepEn0, 30>;
    using ClkSysSram3 = mmio::FlagField<SleepEn0, 31>;
  };
  struct SleepEn1 : mmio::Register<SleepEn1, mmio::access::RW, AtomicOps> {
    using ClkSysSram4 = mmio::FlagField<SleepEn1, 0>;
    using ClkSysSram5 = mmio::FlagField<SleepEn1, 1>;
    using ClkSysSyscfg = mmio::FlagField<SleepEn1, 2>;
    using ClkSysSysinfo = mmio::FlagField<SleepEn1, 3>;
    using ClkSysTbman = mmio::FlagField<SleepEn1, 4>;
    using ClkSysTimer = mmio::FlagField<SleepEn1, 5>;
    using ClkPeriUart0 = mmio::FlagField<SleepEn1, 6>;
    using ClkSysUart0 = mmio::FlagField<SleepEn1, 7>;
    using ClkPeriUart1 = mmio::FlagField<SleepEn1, 8>;
    using ClkSysUart1 = mmio::FlagField<SleepEn1, 9>;
    using ClkSysUsbctrl = mmio::FlagField<SleepEn1, 10>;
    using ClkUsbUsbctrl = mmio::FlagField<SleepEn1, 11>;
    using ClkSysWatchdog = mmio::FlagField<SleepEn1, 12>;
    using ClkSysXip = mmio::FlagField<SleepEn1, 13>;
    using ClkSysXosc = mmio::FlagField<SleepEn1, 14>;
  };
  struct Enabled0 : mmio::Register<Enabled0, mmio::access::RO, AtomicOps> {
    using ClkSysClocks = mmio::FlagField<Enabled0, 0>;
    using ClkAdcAdc = mmio::FlagField<Enabled0, 1>;
    using ClkSysAdc = mmio::FlagField<Enabled0, 2>;
    using ClkSysBusctrl = mmio::FlagField<Enabled0, 3>;
    using ClkSysBusfabric = mmio::FlagField<Enabled0, 4>;
    using ClkSysDma = mmio::FlagField<Enabled0, 5>;
    using ClkSysI2c0 = mmio::FlagField<Enabled0, 6>;
    using ClkSysI2c1 = mmio::FlagField<Enabled0, 7>;
    using ClkSysIo = mmio::FlagField<Enabled0, 8>;
    using ClkSysJtag = mmio::FlagField<Enabled0, 9>;
    using ClkSysVregAndChipReset = mmio::FlagField<Enabled0, 10>;
    using ClkSysPads = mmio::FlagField<Enabled0, 11>;
    using ClkSysPio0 = mmio::FlagField<Enabled0, 12>;
    using ClkSysPio1 = mmio::FlagField<Enabled0, 13>;
    using ClkSysPllSys = mmio::FlagField<Enabled0, 14>;
    using ClkSysPllUsb = mmio::FlagField<Enabled0, 15>;
    using ClkSysPsm = mmio::FlagField<Enabled0, 16>;
    using ClkSysPwm = mmio::FlagField<Enabled0, 17>;
    using ClkSysResets = mmio::FlagField<Enabled0, 18>;
    using ClkSysRom = mmio::FlagField<Enabled0, 19>;
    using ClkSysRosc = mmio::FlagField<Enabled0, 20>;
    using ClkRtcRtc = mmio::FlagField<Enabled0, 21>;
    using ClkSysRtc = mmio::FlagField<Enabled0, 22>;
    using ClkSysSio = mmio::FlagField<Enabled0, 23>;
    using ClkPeriSpi0 = mmio::FlagField<Enabled0, 24>;
    using ClkSysSpi0 = mmio::FlagField<Enabled0, 25>;
    using ClkPeriSpi1 = mmio::FlagField<Enabled0, 26>;
    using ClkSysSpi1 = mmio::FlagField<Enabled0, 27>;
    using ClkSysSram0 = mmio::FlagField<Enabled0, 28>;
    using ClkSysSram1 = mmio::FlagField<Enabled0, 29>;
    using ClkSysSram2 = mmio::FlagField<Enabled0, 30>;
    using ClkSysSram3 = mmio::FlagField<Enabled0, 31>;
  };
  struct Enabled1 : mmio::Register<Enabled1, mmio::access::RO, AtomicOps> {
    using ClkSysSram4 = mmio::FlagField<Enabled1, 0>;
    using ClkSysSram5 = mmio::FlagField<Enabled1, 1>;
    using ClkSysSyscfg = mmio::FlagField<Enabled1, 2>;
    using ClkSysSysinfo = mmio::FlagField<Enabled1, 3>;
    using ClkSysTbman = mmio::FlagField<Enabled1, 4>;
    using ClkSysTimer = mmio::FlagField<Enabled1, 5>;
    using ClkPeriUart0 = mmio::FlagField<Enabled1, 6>;
    using ClkSysUart0 = mmio::FlagField<Enabled1, 7>;
    using ClkPeriUart1 = mmio::FlagField<Enabled1, 8>;
    using ClkSysUart1 = mmio::FlagField<Enabled1, 9>;
    using ClkSysUsbctrl = mmio::FlagField<Enabled1, 10>;
    using ClkUsbUsbctrl = mmio::FlagField<Enabled1, 11>;
    using ClkSysWatchdog = mmio::FlagField<Enabled1, 12>;
    using ClkSysXip = mmio::FlagField<Enabled1, 13>;
    using ClkSysXosc = mmio::FlagField<Enabled1, 14>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RO, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Intr, 0>;
  };
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Inte, 0>;
  };
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Intf, 0>;
  };
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using ClkSysResus = mmio::FlagField<Ints, 0>;
  };

  ClkGpout0Ctrl clk_gpout0_ctrl;  // 0x0000
  ClkGpout0Div clk_gpout0_div;  // 0x0004
  ClkGpout0Selected clk_gpout0_selected;  // 0x0008
  ClkGpout1Ctrl clk_gpout1_ctrl;  // 0x000c
  ClkGpout1Div clk_gpout1_div;  // 0x0010
  ClkGpout1Selected clk_gpout1_selected;  // 0x0014
  ClkGpout2Ctrl clk_gpout2_ctrl;  // 0x0018
  ClkGpout2Div clk_gpout2_div;  // 0x001c
  ClkGpout2Selected clk_gpout2_selected;  // 0x0020
  ClkGpout3Ctrl clk_gpout3_ctrl;  // 0x0024
  ClkGpout3Div clk_gpout3_div;  // 0x0028
  ClkGpout3Selected clk_gpout3_selected;  // 0x002c
  ClkRefCtrl clk_ref_ctrl;  // 0x0030
  ClkRefDiv clk_ref_div;  // 0x0034
  ClkRefSelected clk_ref_selected;  // 0x0038
  ClkSysCtrl clk_sys_ctrl;  // 0x003c
  ClkSysDiv clk_sys_div;  // 0x0040
  ClkSysSelected clk_sys_selected;  // 0x0044
  ClkPeriCtrl clk_peri_ctrl;  // 0x0048
  std::uint32_t _pad0;
  ClkPeriSelected clk_peri_selected;  // 0x0050
  ClkUsbCtrl clk_usb_ctrl;  // 0x0054
  ClkUsbDiv clk_usb_div;  // 0x0058
  ClkUsbSelected clk_usb_selected;  // 0x005c
  ClkAdcCtrl clk_adc_ctrl;  // 0x0060
  ClkAdcDiv clk_adc_div;  // 0x0064
  ClkAdcSelected clk_adc_selected;  // 0x0068
  ClkRtcCtrl clk_rtc_ctrl;  // 0x006c
  ClkRtcDiv clk_rtc_div;  // 0x0070
  ClkRtcSelected clk_rtc_selected;  // 0x0074
  ClkSysResusCtrl clk_sys_resus_ctrl;  // 0x0078
  ClkSysResusStatus clk_sys_resus_status;  // 0x007c
  Fc0RefKhz fc0_ref_khz;  // 0x0080
  Fc0MinKhz fc0_min_khz;  // 0x0084
  Fc0MaxKhz fc0_max_khz;  // 0x0088
  Fc0Delay fc0_delay;  // 0x008c
  Fc0Interval fc0_interval;  // 0x0090
  Fc0Src fc0_src;  // 0x0094
  Fc0Status fc0_status;  // 0x0098
  Fc0Result fc0_result;  // 0x009c
  WakeEn0 wake_en0;  // 0x00a0
  WakeEn1 wake_en1;  // 0x00a4
  SleepEn0 sleep_en0;  // 0x00a8
  SleepEn1 sleep_en1;  // 0x00ac
  Enabled0 enabled0;  // 0x00b0
  Enabled1 enabled1;  // 0x00b4
  Intr intr;  // 0x00b8
  Inte inte;  // 0x00bc
  Intf intf;  // 0x00c0
  Ints ints;  // 0x00c4
};

inline constexpr std::uintptr_t kClocksBase = 0x40008000u;
inline Clocks<mmio::Rp2040AtomicOps>& clocks() noexcept {
  return addr::mmio_at<Clocks<mmio::Rp2040AtomicOps>, kClocksBase>();
}

using HwClocks = Clocks<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwClocks>);
static_assert(sizeof(HwClocks) == 0x00c8);
static_assert(offsetof(HwClocks, clk_gpout0_ctrl) == 0x0000);
static_assert(offsetof(HwClocks, clk_gpout0_div) == 0x0004);
static_assert(offsetof(HwClocks, clk_gpout0_selected) == 0x0008);
static_assert(offsetof(HwClocks, clk_gpout1_ctrl) == 0x000c);
static_assert(offsetof(HwClocks, clk_gpout1_div) == 0x0010);
static_assert(offsetof(HwClocks, clk_gpout1_selected) == 0x0014);
static_assert(offsetof(HwClocks, clk_gpout2_ctrl) == 0x0018);
static_assert(offsetof(HwClocks, clk_gpout2_div) == 0x001c);
static_assert(offsetof(HwClocks, clk_gpout2_selected) == 0x0020);
static_assert(offsetof(HwClocks, clk_gpout3_ctrl) == 0x0024);
static_assert(offsetof(HwClocks, clk_gpout3_div) == 0x0028);
static_assert(offsetof(HwClocks, clk_gpout3_selected) == 0x002c);
static_assert(offsetof(HwClocks, clk_ref_ctrl) == 0x0030);
static_assert(offsetof(HwClocks, clk_ref_div) == 0x0034);
static_assert(offsetof(HwClocks, clk_ref_selected) == 0x0038);
static_assert(offsetof(HwClocks, clk_sys_ctrl) == 0x003c);
static_assert(offsetof(HwClocks, clk_sys_div) == 0x0040);
static_assert(offsetof(HwClocks, clk_sys_selected) == 0x0044);
static_assert(offsetof(HwClocks, clk_peri_ctrl) == 0x0048);
static_assert(offsetof(HwClocks, clk_peri_selected) == 0x0050);
static_assert(offsetof(HwClocks, clk_usb_ctrl) == 0x0054);
static_assert(offsetof(HwClocks, clk_usb_div) == 0x0058);
static_assert(offsetof(HwClocks, clk_usb_selected) == 0x005c);
static_assert(offsetof(HwClocks, clk_adc_ctrl) == 0x0060);
static_assert(offsetof(HwClocks, clk_adc_div) == 0x0064);
static_assert(offsetof(HwClocks, clk_adc_selected) == 0x0068);
static_assert(offsetof(HwClocks, clk_rtc_ctrl) == 0x006c);
static_assert(offsetof(HwClocks, clk_rtc_div) == 0x0070);
static_assert(offsetof(HwClocks, clk_rtc_selected) == 0x0074);
static_assert(offsetof(HwClocks, clk_sys_resus_ctrl) == 0x0078);
static_assert(offsetof(HwClocks, clk_sys_resus_status) == 0x007c);
static_assert(offsetof(HwClocks, fc0_ref_khz) == 0x0080);
static_assert(offsetof(HwClocks, fc0_min_khz) == 0x0084);
static_assert(offsetof(HwClocks, fc0_max_khz) == 0x0088);
static_assert(offsetof(HwClocks, fc0_delay) == 0x008c);
static_assert(offsetof(HwClocks, fc0_interval) == 0x0090);
static_assert(offsetof(HwClocks, fc0_src) == 0x0094);
static_assert(offsetof(HwClocks, fc0_status) == 0x0098);
static_assert(offsetof(HwClocks, fc0_result) == 0x009c);
static_assert(offsetof(HwClocks, wake_en0) == 0x00a0);
static_assert(offsetof(HwClocks, wake_en1) == 0x00a4);
static_assert(offsetof(HwClocks, sleep_en0) == 0x00a8);
static_assert(offsetof(HwClocks, sleep_en1) == 0x00ac);
static_assert(offsetof(HwClocks, enabled0) == 0x00b0);
static_assert(offsetof(HwClocks, enabled1) == 0x00b4);
static_assert(offsetof(HwClocks, intr) == 0x00b8);
static_assert(offsetof(HwClocks, inte) == 0x00bc);
static_assert(offsetof(HwClocks, intf) == 0x00c0);
static_assert(offsetof(HwClocks, ints) == 0x00c4);

}  // namespace rp2040::regs::svd

#endif
