#ifndef CONSULATE_RP2040_REGS_SVD_USB_HPP
#define CONSULATE_RP2040_REGS_SVD_USB_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: USB (USB FS/LS controller device registers)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Usb {
  struct AddrEndp : mmio::Register<AddrEndp, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp, 16, 4>;
  };
  struct AddrEndp1 : mmio::Register<AddrEndp1, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp1, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp1, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp1, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp1, 26>;
  };
  struct AddrEndp2 : mmio::Register<AddrEndp2, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp2, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp2, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp2, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp2, 26>;
  };
  struct AddrEndp3 : mmio::Register<AddrEndp3, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp3, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp3, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp3, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp3, 26>;
  };
  struct AddrEndp4 : mmio::Register<AddrEndp4, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp4, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp4, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp4, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp4, 26>;
  };
  struct AddrEndp5 : mmio::Register<AddrEndp5, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp5, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp5, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp5, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp5, 26>;
  };
  struct AddrEndp6 : mmio::Register<AddrEndp6, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp6, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp6, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp6, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp6, 26>;
  };
  struct AddrEndp7 : mmio::Register<AddrEndp7, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp7, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp7, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp7, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp7, 26>;
  };
  struct AddrEndp8 : mmio::Register<AddrEndp8, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp8, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp8, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp8, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp8, 26>;
  };
  struct AddrEndp9 : mmio::Register<AddrEndp9, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp9, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp9, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp9, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp9, 26>;
  };
  struct AddrEndp10 : mmio::Register<AddrEndp10, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp10, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp10, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp10, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp10, 26>;
  };
  struct AddrEndp11 : mmio::Register<AddrEndp11, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp11, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp11, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp11, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp11, 26>;
  };
  struct AddrEndp12 : mmio::Register<AddrEndp12, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp12, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp12, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp12, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp12, 26>;
  };
  struct AddrEndp13 : mmio::Register<AddrEndp13, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp13, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp13, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp13, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp13, 26>;
  };
  struct AddrEndp14 : mmio::Register<AddrEndp14, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp14, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp14, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp14, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp14, 26>;
  };
  struct AddrEndp15 : mmio::Register<AddrEndp15, mmio::access::RW, AtomicOps> {
    using Address = mmio::Field<AddrEndp15, 0, 7>;
    using Endpoint = mmio::Field<AddrEndp15, 16, 4>;
    using IntepDir = mmio::FlagField<AddrEndp15, 25>;
    using IntepPreamble = mmio::FlagField<AddrEndp15, 26>;
  };
  struct MainCtrl : mmio::Register<MainCtrl, mmio::access::RW, AtomicOps> {
    using ControllerEn = mmio::FlagField<MainCtrl, 0>;
    using HostNdevice = mmio::FlagField<MainCtrl, 1>;
    using SimTiming = mmio::FlagField<MainCtrl, 31>;
  };
  struct SofWr : mmio::Register<SofWr, mmio::access::WO, AtomicOps> {
    using Count = mmio::Field<SofWr, 0, 11>;
  };
  struct SofRd : mmio::Register<SofRd, mmio::access::RO, AtomicOps> {
    using Count = mmio::Field<SofRd, 0, 11>;
  };
  struct SieCtrl : mmio::Register<SieCtrl, mmio::access::RW, AtomicOps> {
    using StartTrans = mmio::FlagField<SieCtrl, 0>;
    using SendSetup = mmio::FlagField<SieCtrl, 1>;
    using SendData = mmio::FlagField<SieCtrl, 2>;
    using ReceiveData = mmio::FlagField<SieCtrl, 3>;
    using StopTrans = mmio::FlagField<SieCtrl, 4>;
    using PreambleEn = mmio::FlagField<SieCtrl, 6>;
    using SofSync = mmio::FlagField<SieCtrl, 8>;
    using SofEn = mmio::FlagField<SieCtrl, 9>;
    using KeepAliveEn = mmio::FlagField<SieCtrl, 10>;
    using VbusEn = mmio::FlagField<SieCtrl, 11>;
    using Resume = mmio::FlagField<SieCtrl, 12>;
    using ResetBus = mmio::FlagField<SieCtrl, 13>;
    using PulldownEn = mmio::FlagField<SieCtrl, 15>;
    using PullupEn = mmio::FlagField<SieCtrl, 16>;
    using RpuOpt = mmio::FlagField<SieCtrl, 17>;
    using TransceiverPd = mmio::FlagField<SieCtrl, 18>;
    using DirectDm = mmio::FlagField<SieCtrl, 24>;
    using DirectDp = mmio::FlagField<SieCtrl, 25>;
    using DirectEn = mmio::FlagField<SieCtrl, 26>;
    using Ep0IntNak = mmio::FlagField<SieCtrl, 27>;
    using Ep0Int2buf = mmio::FlagField<SieCtrl, 28>;
    using Ep0Int1buf = mmio::FlagField<SieCtrl, 29>;
    using Ep0DoubleBuf = mmio::FlagField<SieCtrl, 30>;
    using Ep0IntStall = mmio::FlagField<SieCtrl, 31>;
  };
  struct SieStatus : mmio::Register<SieStatus, mmio::access::RW1C, AtomicOps> {
    using VbusDetected = mmio::FlagField<SieStatus, 0>;
    using LineState = mmio::Field<SieStatus, 2, 2>;
    using Suspended = mmio::FlagField<SieStatus, 4>;
    using Speed = mmio::Field<SieStatus, 8, 2>;
    using VbusOverCurr = mmio::FlagField<SieStatus, 10>;
    using Resume = mmio::FlagField<SieStatus, 11>;
    using Connected = mmio::FlagField<SieStatus, 16>;
    using SetupRec = mmio::FlagField<SieStatus, 17>;
    using TransComplete = mmio::FlagField<SieStatus, 18>;
    using BusReset = mmio::FlagField<SieStatus, 19>;
    using CrcError = mmio::FlagField<SieStatus, 24>;
    using BitStuffError = mmio::FlagField<SieStatus, 25>;
    using RxOverflow = mmio::FlagField<SieStatus, 26>;
    using RxTimeout = mmio::FlagField<SieStatus, 27>;
    using NakRec = mmio::FlagField<SieStatus, 28>;
    using StallRec = mmio::FlagField<SieStatus, 29>;
    using AckRec = mmio::FlagField<SieStatus, 30>;
    using DataSeqError = mmio::FlagField<SieStatus, 31>;
  };
  struct IntEpCtrl : mmio::Register<IntEpCtrl, mmio::access::RW, AtomicOps> {
    using IntEpActive = mmio::Field<IntEpCtrl, 1, 15>;
  };
  struct BuffStatus : mmio::Register<BuffStatus, mmio::access::RW1C, AtomicOps> {
    using Ep0In = mmio::FlagField<BuffStatus, 0>;
    using Ep0Out = mmio::FlagField<BuffStatus, 1>;
    using Ep1In = mmio::FlagField<BuffStatus, 2>;
    using Ep1Out = mmio::FlagField<BuffStatus, 3>;
    using Ep2In = mmio::FlagField<BuffStatus, 4>;
    using Ep2Out = mmio::FlagField<BuffStatus, 5>;
    using Ep3In = mmio::FlagField<BuffStatus, 6>;
    using Ep3Out = mmio::FlagField<BuffStatus, 7>;
    using Ep4In = mmio::FlagField<BuffStatus, 8>;
    using Ep4Out = mmio::FlagField<BuffStatus, 9>;
    using Ep5In = mmio::FlagField<BuffStatus, 10>;
    using Ep5Out = mmio::FlagField<BuffStatus, 11>;
    using Ep6In = mmio::FlagField<BuffStatus, 12>;
    using Ep6Out = mmio::FlagField<BuffStatus, 13>;
    using Ep7In = mmio::FlagField<BuffStatus, 14>;
    using Ep7Out = mmio::FlagField<BuffStatus, 15>;
    using Ep8In = mmio::FlagField<BuffStatus, 16>;
    using Ep8Out = mmio::FlagField<BuffStatus, 17>;
    using Ep9In = mmio::FlagField<BuffStatus, 18>;
    using Ep9Out = mmio::FlagField<BuffStatus, 19>;
    using Ep10In = mmio::FlagField<BuffStatus, 20>;
    using Ep10Out = mmio::FlagField<BuffStatus, 21>;
    using Ep11In = mmio::FlagField<BuffStatus, 22>;
    using Ep11Out = mmio::FlagField<BuffStatus, 23>;
    using Ep12In = mmio::FlagField<BuffStatus, 24>;
    using Ep12Out = mmio::FlagField<BuffStatus, 25>;
    using Ep13In = mmio::FlagField<BuffStatus, 26>;
    using Ep13Out = mmio::FlagField<BuffStatus, 27>;
    using Ep14In = mmio::FlagField<BuffStatus, 28>;
    using Ep14Out = mmio::FlagField<BuffStatus, 29>;
    using Ep15In = mmio::FlagField<BuffStatus, 30>;
    using Ep15Out = mmio::FlagField<BuffStatus, 31>;
  };
  struct BuffCpuShouldHandle : mmio::Register<BuffCpuShouldHandle, mmio::access::RO, AtomicOps> {
    using Ep0In = mmio::FlagField<BuffCpuShouldHandle, 0>;
    using Ep0Out = mmio::FlagField<BuffCpuShouldHandle, 1>;
    using Ep1In = mmio::FlagField<BuffCpuShouldHandle, 2>;
    using Ep1Out = mmio::FlagField<BuffCpuShouldHandle, 3>;
    using Ep2In = mmio::FlagField<BuffCpuShouldHandle, 4>;
    using Ep2Out = mmio::FlagField<BuffCpuShouldHandle, 5>;
    using Ep3In = mmio::FlagField<BuffCpuShouldHandle, 6>;
    using Ep3Out = mmio::FlagField<BuffCpuShouldHandle, 7>;
    using Ep4In = mmio::FlagField<BuffCpuShouldHandle, 8>;
    using Ep4Out = mmio::FlagField<BuffCpuShouldHandle, 9>;
    using Ep5In = mmio::FlagField<BuffCpuShouldHandle, 10>;
    using Ep5Out = mmio::FlagField<BuffCpuShouldHandle, 11>;
    using Ep6In = mmio::FlagField<BuffCpuShouldHandle, 12>;
    using Ep6Out = mmio::FlagField<BuffCpuShouldHandle, 13>;
    using Ep7In = mmio::FlagField<BuffCpuShouldHandle, 14>;
    using Ep7Out = mmio::FlagField<BuffCpuShouldHandle, 15>;
    using Ep8In = mmio::FlagField<BuffCpuShouldHandle, 16>;
    using Ep8Out = mmio::FlagField<BuffCpuShouldHandle, 17>;
    using Ep9In = mmio::FlagField<BuffCpuShouldHandle, 18>;
    using Ep9Out = mmio::FlagField<BuffCpuShouldHandle, 19>;
    using Ep10In = mmio::FlagField<BuffCpuShouldHandle, 20>;
    using Ep10Out = mmio::FlagField<BuffCpuShouldHandle, 21>;
    using Ep11In = mmio::FlagField<BuffCpuShouldHandle, 22>;
    using Ep11Out = mmio::FlagField<BuffCpuShouldHandle, 23>;
    using Ep12In = mmio::FlagField<BuffCpuShouldHandle, 24>;
    using Ep12Out = mmio::FlagField<BuffCpuShouldHandle, 25>;
    using Ep13In = mmio::FlagField<BuffCpuShouldHandle, 26>;
    using Ep13Out = mmio::FlagField<BuffCpuShouldHandle, 27>;
    using Ep14In = mmio::FlagField<BuffCpuShouldHandle, 28>;
    using Ep14Out = mmio::FlagField<BuffCpuShouldHandle, 29>;
    using Ep15In = mmio::FlagField<BuffCpuShouldHandle, 30>;
    using Ep15Out = mmio::FlagField<BuffCpuShouldHandle, 31>;
  };
  struct EpAbort : mmio::Register<EpAbort, mmio::access::RW, AtomicOps> {
    using Ep0In = mmio::FlagField<EpAbort, 0>;
    using Ep0Out = mmio::FlagField<EpAbort, 1>;
    using Ep1In = mmio::FlagField<EpAbort, 2>;
    using Ep1Out = mmio::FlagField<EpAbort, 3>;
    using Ep2In = mmio::FlagField<EpAbort, 4>;
    using Ep2Out = mmio::FlagField<EpAbort, 5>;
    using Ep3In = mmio::FlagField<EpAbort, 6>;
    using Ep3Out = mmio::FlagField<EpAbort, 7>;
    using Ep4In = mmio::FlagField<EpAbort, 8>;
    using Ep4Out = mmio::FlagField<EpAbort, 9>;
    using Ep5In = mmio::FlagField<EpAbort, 10>;
    using Ep5Out = mmio::FlagField<EpAbort, 11>;
    using Ep6In = mmio::FlagField<EpAbort, 12>;
    using Ep6Out = mmio::FlagField<EpAbort, 13>;
    using Ep7In = mmio::FlagField<EpAbort, 14>;
    using Ep7Out = mmio::FlagField<EpAbort, 15>;
    using Ep8In = mmio::FlagField<EpAbort, 16>;
    using Ep8Out = mmio::FlagField<EpAbort, 17>;
    using Ep9In = mmio::FlagField<EpAbort, 18>;
    using Ep9Out = mmio::FlagField<EpAbort, 19>;
    using Ep10In = mmio::FlagField<EpAbort, 20>;
    using Ep10Out = mmio::FlagField<EpAbort, 21>;
    using Ep11In = mmio::FlagField<EpAbort, 22>;
    using Ep11Out = mmio::FlagField<EpAbort, 23>;
    using Ep12In = mmio::FlagField<EpAbort, 24>;
    using Ep12Out = mmio::FlagField<EpAbort, 25>;
    using Ep13In = mmio::FlagField<EpAbort, 26>;
    using Ep13Out = mmio::FlagField<EpAbort, 27>;
    using Ep14In = mmio::FlagField<EpAbort, 28>;
    using Ep14Out = mmio::FlagField<EpAbort, 29>;
    using Ep15In = mmio::FlagField<EpAbort, 30>;
    using Ep15Out = mmio::FlagField<EpAbort, 31>;
  };
  struct EpAbortDone : mmio::Register<EpAbortDone, mmio::access::RW1C, AtomicOps> {
    using Ep0In = mmio::FlagField<EpAbortDone, 0>;
    using Ep0Out = mmio::FlagField<EpAbortDone, 1>;
    using Ep1In = mmio::FlagField<EpAbortDone, 2>;
    using Ep1Out = mmio::FlagField<EpAbortDone, 3>;
    using Ep2In = mmio::FlagField<EpAbortDone, 4>;
    using Ep2Out = mmio::FlagField<EpAbortDone, 5>;
    using Ep3In = mmio::FlagField<EpAbortDone, 6>;
    using Ep3Out = mmio::FlagField<EpAbortDone, 7>;
    using Ep4In = mmio::FlagField<EpAbortDone, 8>;
    using Ep4Out = mmio::FlagField<EpAbortDone, 9>;
    using Ep5In = mmio::FlagField<EpAbortDone, 10>;
    using Ep5Out = mmio::FlagField<EpAbortDone, 11>;
    using Ep6In = mmio::FlagField<EpAbortDone, 12>;
    using Ep6Out = mmio::FlagField<EpAbortDone, 13>;
    using Ep7In = mmio::FlagField<EpAbortDone, 14>;
    using Ep7Out = mmio::FlagField<EpAbortDone, 15>;
    using Ep8In = mmio::FlagField<EpAbortDone, 16>;
    using Ep8Out = mmio::FlagField<EpAbortDone, 17>;
    using Ep9In = mmio::FlagField<EpAbortDone, 18>;
    using Ep9Out = mmio::FlagField<EpAbortDone, 19>;
    using Ep10In = mmio::FlagField<EpAbortDone, 20>;
    using Ep10Out = mmio::FlagField<EpAbortDone, 21>;
    using Ep11In = mmio::FlagField<EpAbortDone, 22>;
    using Ep11Out = mmio::FlagField<EpAbortDone, 23>;
    using Ep12In = mmio::FlagField<EpAbortDone, 24>;
    using Ep12Out = mmio::FlagField<EpAbortDone, 25>;
    using Ep13In = mmio::FlagField<EpAbortDone, 26>;
    using Ep13Out = mmio::FlagField<EpAbortDone, 27>;
    using Ep14In = mmio::FlagField<EpAbortDone, 28>;
    using Ep14Out = mmio::FlagField<EpAbortDone, 29>;
    using Ep15In = mmio::FlagField<EpAbortDone, 30>;
    using Ep15Out = mmio::FlagField<EpAbortDone, 31>;
  };
  struct EpStallArm : mmio::Register<EpStallArm, mmio::access::RW, AtomicOps> {
    using Ep0In = mmio::FlagField<EpStallArm, 0>;
    using Ep0Out = mmio::FlagField<EpStallArm, 1>;
  };
  struct NakPoll : mmio::Register<NakPoll, mmio::access::RW, AtomicOps> {
    using DelayLs = mmio::Field<NakPoll, 0, 10>;
    using DelayFs = mmio::Field<NakPoll, 16, 10>;
  };
  struct EpStatusStallNak : mmio::Register<EpStatusStallNak, mmio::access::RW1C, AtomicOps> {
    using Ep0In = mmio::FlagField<EpStatusStallNak, 0>;
    using Ep0Out = mmio::FlagField<EpStatusStallNak, 1>;
    using Ep1In = mmio::FlagField<EpStatusStallNak, 2>;
    using Ep1Out = mmio::FlagField<EpStatusStallNak, 3>;
    using Ep2In = mmio::FlagField<EpStatusStallNak, 4>;
    using Ep2Out = mmio::FlagField<EpStatusStallNak, 5>;
    using Ep3In = mmio::FlagField<EpStatusStallNak, 6>;
    using Ep3Out = mmio::FlagField<EpStatusStallNak, 7>;
    using Ep4In = mmio::FlagField<EpStatusStallNak, 8>;
    using Ep4Out = mmio::FlagField<EpStatusStallNak, 9>;
    using Ep5In = mmio::FlagField<EpStatusStallNak, 10>;
    using Ep5Out = mmio::FlagField<EpStatusStallNak, 11>;
    using Ep6In = mmio::FlagField<EpStatusStallNak, 12>;
    using Ep6Out = mmio::FlagField<EpStatusStallNak, 13>;
    using Ep7In = mmio::FlagField<EpStatusStallNak, 14>;
    using Ep7Out = mmio::FlagField<EpStatusStallNak, 15>;
    using Ep8In = mmio::FlagField<EpStatusStallNak, 16>;
    using Ep8Out = mmio::FlagField<EpStatusStallNak, 17>;
    using Ep9In = mmio::FlagField<EpStatusStallNak, 18>;
    using Ep9Out = mmio::FlagField<EpStatusStallNak, 19>;
    using Ep10In = mmio::FlagField<EpStatusStallNak, 20>;
    using Ep10Out = mmio::FlagField<EpStatusStallNak, 21>;
    using Ep11In = mmio::FlagField<EpStatusStallNak, 22>;
    using Ep11Out = mmio::FlagField<EpStatusStallNak, 23>;
    using Ep12In = mmio::FlagField<EpStatusStallNak, 24>;
    using Ep12Out = mmio::FlagField<EpStatusStallNak, 25>;
    using Ep13In = mmio::FlagField<EpStatusStallNak, 26>;
    using Ep13Out = mmio::FlagField<EpStatusStallNak, 27>;
    using Ep14In = mmio::FlagField<EpStatusStallNak, 28>;
    using Ep14Out = mmio::FlagField<EpStatusStallNak, 29>;
    using Ep15In = mmio::FlagField<EpStatusStallNak, 30>;
    using Ep15Out = mmio::FlagField<EpStatusStallNak, 31>;
  };
  struct UsbMuxing : mmio::Register<UsbMuxing, mmio::access::RW, AtomicOps> {
    using ToPhy = mmio::FlagField<UsbMuxing, 0>;
    using ToExtphy = mmio::FlagField<UsbMuxing, 1>;
    using ToDigitalPad = mmio::FlagField<UsbMuxing, 2>;
    using Softcon = mmio::FlagField<UsbMuxing, 3>;
  };
  struct UsbPwr : mmio::Register<UsbPwr, mmio::access::RW, AtomicOps> {
    using VbusEn = mmio::FlagField<UsbPwr, 0>;
    using VbusEnOverrideEn = mmio::FlagField<UsbPwr, 1>;
    using VbusDetect = mmio::FlagField<UsbPwr, 2>;
    using VbusDetectOverrideEn = mmio::FlagField<UsbPwr, 3>;
    using OvercurrDetect = mmio::FlagField<UsbPwr, 4>;
    using OvercurrDetectEn = mmio::FlagField<UsbPwr, 5>;
  };
  struct UsbphyDirect : mmio::Register<UsbphyDirect, mmio::access::RW, AtomicOps> {
    using DpPullupHisel = mmio::FlagField<UsbphyDirect, 0>;
    using DpPullupEn = mmio::FlagField<UsbphyDirect, 1>;
    using DpPulldnEn = mmio::FlagField<UsbphyDirect, 2>;
    using DmPullupHisel = mmio::FlagField<UsbphyDirect, 4>;
    using DmPullupEn = mmio::FlagField<UsbphyDirect, 5>;
    using DmPulldnEn = mmio::FlagField<UsbphyDirect, 6>;
    using TxDpOe = mmio::FlagField<UsbphyDirect, 8>;
    using TxDmOe = mmio::FlagField<UsbphyDirect, 9>;
    using TxDp = mmio::FlagField<UsbphyDirect, 10>;
    using TxDm = mmio::FlagField<UsbphyDirect, 11>;
    using RxPd = mmio::FlagField<UsbphyDirect, 12>;
    using TxPd = mmio::FlagField<UsbphyDirect, 13>;
    using TxFsslew = mmio::FlagField<UsbphyDirect, 14>;
    using TxDiffmode = mmio::FlagField<UsbphyDirect, 15>;
    using RxDd = mmio::FlagField<UsbphyDirect, 16>;
    using RxDp = mmio::FlagField<UsbphyDirect, 17>;
    using RxDm = mmio::FlagField<UsbphyDirect, 18>;
    using DpOvcn = mmio::FlagField<UsbphyDirect, 19>;
    using DmOvcn = mmio::FlagField<UsbphyDirect, 20>;
    using DpOvv = mmio::FlagField<UsbphyDirect, 21>;
    using DmOvv = mmio::FlagField<UsbphyDirect, 22>;
  };
  struct UsbphyDirectOverride : mmio::Register<UsbphyDirectOverride, mmio::access::RW, AtomicOps> {
    using DpPullupHiselOverrideEn = mmio::FlagField<UsbphyDirectOverride, 0>;
    using DmPullupHiselOverrideEn = mmio::FlagField<UsbphyDirectOverride, 1>;
    using DpPullupEnOverrideEn = mmio::FlagField<UsbphyDirectOverride, 2>;
    using DpPulldnEnOverrideEn = mmio::FlagField<UsbphyDirectOverride, 3>;
    using DmPulldnEnOverrideEn = mmio::FlagField<UsbphyDirectOverride, 4>;
    using TxDpOeOverrideEn = mmio::FlagField<UsbphyDirectOverride, 5>;
    using TxDmOeOverrideEn = mmio::FlagField<UsbphyDirectOverride, 6>;
    using TxDpOverrideEn = mmio::FlagField<UsbphyDirectOverride, 7>;
    using TxDmOverrideEn = mmio::FlagField<UsbphyDirectOverride, 8>;
    using RxPdOverrideEn = mmio::FlagField<UsbphyDirectOverride, 9>;
    using TxPdOverrideEn = mmio::FlagField<UsbphyDirectOverride, 10>;
    using TxFsslewOverrideEn = mmio::FlagField<UsbphyDirectOverride, 11>;
    using DmPullupOverrideEn = mmio::FlagField<UsbphyDirectOverride, 12>;
    using TxDiffmodeOverrideEn = mmio::FlagField<UsbphyDirectOverride, 15>;
  };
  struct UsbphyTrim : mmio::Register<UsbphyTrim, mmio::access::RW, AtomicOps> {
    using DpPulldnTrim = mmio::Field<UsbphyTrim, 0, 5>;
    using DmPulldnTrim = mmio::Field<UsbphyTrim, 8, 5>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RO, AtomicOps> {
    using HostConnDis = mmio::FlagField<Intr, 0>;
    using HostResume = mmio::FlagField<Intr, 1>;
    using HostSof = mmio::FlagField<Intr, 2>;
    using TransComplete = mmio::FlagField<Intr, 3>;
    using BuffStatus = mmio::FlagField<Intr, 4>;
    using ErrorDataSeq = mmio::FlagField<Intr, 5>;
    using ErrorRxTimeout = mmio::FlagField<Intr, 6>;
    using ErrorRxOverflow = mmio::FlagField<Intr, 7>;
    using ErrorBitStuff = mmio::FlagField<Intr, 8>;
    using ErrorCrc = mmio::FlagField<Intr, 9>;
    using Stall = mmio::FlagField<Intr, 10>;
    using VbusDetect = mmio::FlagField<Intr, 11>;
    using BusReset = mmio::FlagField<Intr, 12>;
    using DevConnDis = mmio::FlagField<Intr, 13>;
    using DevSuspend = mmio::FlagField<Intr, 14>;
    using DevResumeFromHost = mmio::FlagField<Intr, 15>;
    using SetupReq = mmio::FlagField<Intr, 16>;
    using DevSof = mmio::FlagField<Intr, 17>;
    using AbortDone = mmio::FlagField<Intr, 18>;
    using EpStallNak = mmio::FlagField<Intr, 19>;
  };
  struct Inte : mmio::Register<Inte, mmio::access::RW, AtomicOps> {
    using HostConnDis = mmio::FlagField<Inte, 0>;
    using HostResume = mmio::FlagField<Inte, 1>;
    using HostSof = mmio::FlagField<Inte, 2>;
    using TransComplete = mmio::FlagField<Inte, 3>;
    using BuffStatus = mmio::FlagField<Inte, 4>;
    using ErrorDataSeq = mmio::FlagField<Inte, 5>;
    using ErrorRxTimeout = mmio::FlagField<Inte, 6>;
    using ErrorRxOverflow = mmio::FlagField<Inte, 7>;
    using ErrorBitStuff = mmio::FlagField<Inte, 8>;
    using ErrorCrc = mmio::FlagField<Inte, 9>;
    using Stall = mmio::FlagField<Inte, 10>;
    using VbusDetect = mmio::FlagField<Inte, 11>;
    using BusReset = mmio::FlagField<Inte, 12>;
    using DevConnDis = mmio::FlagField<Inte, 13>;
    using DevSuspend = mmio::FlagField<Inte, 14>;
    using DevResumeFromHost = mmio::FlagField<Inte, 15>;
    using SetupReq = mmio::FlagField<Inte, 16>;
    using DevSof = mmio::FlagField<Inte, 17>;
    using AbortDone = mmio::FlagField<Inte, 18>;
    using EpStallNak = mmio::FlagField<Inte, 19>;
  };
  struct Intf : mmio::Register<Intf, mmio::access::RW, AtomicOps> {
    using HostConnDis = mmio::FlagField<Intf, 0>;
    using HostResume = mmio::FlagField<Intf, 1>;
    using HostSof = mmio::FlagField<Intf, 2>;
    using TransComplete = mmio::FlagField<Intf, 3>;
    using BuffStatus = mmio::FlagField<Intf, 4>;
    using ErrorDataSeq = mmio::FlagField<Intf, 5>;
    using ErrorRxTimeout = mmio::FlagField<Intf, 6>;
    using ErrorRxOverflow = mmio::FlagField<Intf, 7>;
    using ErrorBitStuff = mmio::FlagField<Intf, 8>;
    using ErrorCrc = mmio::FlagField<Intf, 9>;
    using Stall = mmio::FlagField<Intf, 10>;
    using VbusDetect = mmio::FlagField<Intf, 11>;
    using BusReset = mmio::FlagField<Intf, 12>;
    using DevConnDis = mmio::FlagField<Intf, 13>;
    using DevSuspend = mmio::FlagField<Intf, 14>;
    using DevResumeFromHost = mmio::FlagField<Intf, 15>;
    using SetupReq = mmio::FlagField<Intf, 16>;
    using DevSof = mmio::FlagField<Intf, 17>;
    using AbortDone = mmio::FlagField<Intf, 18>;
    using EpStallNak = mmio::FlagField<Intf, 19>;
  };
  struct Ints : mmio::Register<Ints, mmio::access::RO, AtomicOps> {
    using HostConnDis = mmio::FlagField<Ints, 0>;
    using HostResume = mmio::FlagField<Ints, 1>;
    using HostSof = mmio::FlagField<Ints, 2>;
    using TransComplete = mmio::FlagField<Ints, 3>;
    using BuffStatus = mmio::FlagField<Ints, 4>;
    using ErrorDataSeq = mmio::FlagField<Ints, 5>;
    using ErrorRxTimeout = mmio::FlagField<Ints, 6>;
    using ErrorRxOverflow = mmio::FlagField<Ints, 7>;
    using ErrorBitStuff = mmio::FlagField<Ints, 8>;
    using ErrorCrc = mmio::FlagField<Ints, 9>;
    using Stall = mmio::FlagField<Ints, 10>;
    using VbusDetect = mmio::FlagField<Ints, 11>;
    using BusReset = mmio::FlagField<Ints, 12>;
    using DevConnDis = mmio::FlagField<Ints, 13>;
    using DevSuspend = mmio::FlagField<Ints, 14>;
    using DevResumeFromHost = mmio::FlagField<Ints, 15>;
    using SetupReq = mmio::FlagField<Ints, 16>;
    using DevSof = mmio::FlagField<Ints, 17>;
    using AbortDone = mmio::FlagField<Ints, 18>;
    using EpStallNak = mmio::FlagField<Ints, 19>;
  };

  AddrEndp addr_endp;  // 0x0000
  AddrEndp1 addr_endp1;  // 0x0004
  AddrEndp2 addr_endp2;  // 0x0008
  AddrEndp3 addr_endp3;  // 0x000c
  AddrEndp4 addr_endp4;  // 0x0010
  AddrEndp5 addr_endp5;  // 0x0014
  AddrEndp6 addr_endp6;  // 0x0018
  AddrEndp7 addr_endp7;  // 0x001c
  AddrEndp8 addr_endp8;  // 0x0020
  AddrEndp9 addr_endp9;  // 0x0024
  AddrEndp10 addr_endp10;  // 0x0028
  AddrEndp11 addr_endp11;  // 0x002c
  AddrEndp12 addr_endp12;  // 0x0030
  AddrEndp13 addr_endp13;  // 0x0034
  AddrEndp14 addr_endp14;  // 0x0038
  AddrEndp15 addr_endp15;  // 0x003c
  MainCtrl main_ctrl;  // 0x0040
  SofWr sof_wr;  // 0x0044
  SofRd sof_rd;  // 0x0048
  SieCtrl sie_ctrl;  // 0x004c
  SieStatus sie_status;  // 0x0050
  IntEpCtrl int_ep_ctrl;  // 0x0054
  BuffStatus buff_status;  // 0x0058
  BuffCpuShouldHandle buff_cpu_should_handle;  // 0x005c
  EpAbort ep_abort;  // 0x0060
  EpAbortDone ep_abort_done;  // 0x0064
  EpStallArm ep_stall_arm;  // 0x0068
  NakPoll nak_poll;  // 0x006c
  EpStatusStallNak ep_status_stall_nak;  // 0x0070
  UsbMuxing usb_muxing;  // 0x0074
  UsbPwr usb_pwr;  // 0x0078
  UsbphyDirect usbphy_direct;  // 0x007c
  UsbphyDirectOverride usbphy_direct_override;  // 0x0080
  UsbphyTrim usbphy_trim;  // 0x0084
  std::uint32_t _pad0;
  Intr intr;  // 0x008c
  Inte inte;  // 0x0090
  Intf intf;  // 0x0094
  Ints ints;  // 0x0098
};

inline constexpr std::uintptr_t kUsbBase = 0x50110000u;
inline Usb<mmio::Rp2040AtomicOps>& usb() noexcept {
  return addr::mmio_at<Usb<mmio::Rp2040AtomicOps>, kUsbBase>();
}

using HwUsb = Usb<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwUsb>);
static_assert(sizeof(HwUsb) == 0x009c);
static_assert(offsetof(HwUsb, addr_endp) == 0x0000);
static_assert(offsetof(HwUsb, addr_endp1) == 0x0004);
static_assert(offsetof(HwUsb, addr_endp2) == 0x0008);
static_assert(offsetof(HwUsb, addr_endp3) == 0x000c);
static_assert(offsetof(HwUsb, addr_endp4) == 0x0010);
static_assert(offsetof(HwUsb, addr_endp5) == 0x0014);
static_assert(offsetof(HwUsb, addr_endp6) == 0x0018);
static_assert(offsetof(HwUsb, addr_endp7) == 0x001c);
static_assert(offsetof(HwUsb, addr_endp8) == 0x0020);
static_assert(offsetof(HwUsb, addr_endp9) == 0x0024);
static_assert(offsetof(HwUsb, addr_endp10) == 0x0028);
static_assert(offsetof(HwUsb, addr_endp11) == 0x002c);
static_assert(offsetof(HwUsb, addr_endp12) == 0x0030);
static_assert(offsetof(HwUsb, addr_endp13) == 0x0034);
static_assert(offsetof(HwUsb, addr_endp14) == 0x0038);
static_assert(offsetof(HwUsb, addr_endp15) == 0x003c);
static_assert(offsetof(HwUsb, main_ctrl) == 0x0040);
static_assert(offsetof(HwUsb, sof_wr) == 0x0044);
static_assert(offsetof(HwUsb, sof_rd) == 0x0048);
static_assert(offsetof(HwUsb, sie_ctrl) == 0x004c);
static_assert(offsetof(HwUsb, sie_status) == 0x0050);
static_assert(offsetof(HwUsb, int_ep_ctrl) == 0x0054);
static_assert(offsetof(HwUsb, buff_status) == 0x0058);
static_assert(offsetof(HwUsb, buff_cpu_should_handle) == 0x005c);
static_assert(offsetof(HwUsb, ep_abort) == 0x0060);
static_assert(offsetof(HwUsb, ep_abort_done) == 0x0064);
static_assert(offsetof(HwUsb, ep_stall_arm) == 0x0068);
static_assert(offsetof(HwUsb, nak_poll) == 0x006c);
static_assert(offsetof(HwUsb, ep_status_stall_nak) == 0x0070);
static_assert(offsetof(HwUsb, usb_muxing) == 0x0074);
static_assert(offsetof(HwUsb, usb_pwr) == 0x0078);
static_assert(offsetof(HwUsb, usbphy_direct) == 0x007c);
static_assert(offsetof(HwUsb, usbphy_direct_override) == 0x0080);
static_assert(offsetof(HwUsb, usbphy_trim) == 0x0084);
static_assert(offsetof(HwUsb, intr) == 0x008c);
static_assert(offsetof(HwUsb, inte) == 0x0090);
static_assert(offsetof(HwUsb, intf) == 0x0094);
static_assert(offsetof(HwUsb, ints) == 0x0098);

}  // namespace rp2040::regs::svd

#endif
