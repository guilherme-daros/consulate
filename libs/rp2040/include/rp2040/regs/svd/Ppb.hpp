#ifndef CONSULATE_RP2040_REGS_SVD_PPB_HPP
#define CONSULATE_RP2040_REGS_SVD_PPB_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PPB

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Ppb {
  struct SystCsr : mmio::Register<SystCsr, mmio::access::Fifo, AtomicOps> {
    using Enable = mmio::FlagField<SystCsr, 0>;
    using Tickint = mmio::FlagField<SystCsr, 1>;
    using Clksource = mmio::FlagField<SystCsr, 2>;
    using Countflag = mmio::FlagField<SystCsr, 16>;
  };
  struct SystRvr : mmio::Register<SystRvr, mmio::access::Fifo, AtomicOps> {
    using Reload = mmio::Field<SystRvr, 0, 24>;
  };
  struct SystCvr : mmio::Register<SystCvr, mmio::access::Fifo, AtomicOps> {
    using Current = mmio::Field<SystCvr, 0, 24>;
  };
  struct SystCalib : mmio::Register<SystCalib, mmio::access::RO, AtomicOps> {
    using Tenms = mmio::Field<SystCalib, 0, 24>;
    using Skew = mmio::FlagField<SystCalib, 30>;
    using Noref = mmio::FlagField<SystCalib, 31>;
  };
  struct NvicIser : mmio::Register<NvicIser, mmio::access::Fifo, AtomicOps> {
    using Setena = mmio::Field<NvicIser, 0, 32>;
  };
  struct NvicIcer : mmio::Register<NvicIcer, mmio::access::Fifo, AtomicOps> {
    using Clrena = mmio::Field<NvicIcer, 0, 32>;
  };
  struct NvicIspr : mmio::Register<NvicIspr, mmio::access::Fifo, AtomicOps> {
    using Setpend = mmio::Field<NvicIspr, 0, 32>;
  };
  struct NvicIcpr : mmio::Register<NvicIcpr, mmio::access::Fifo, AtomicOps> {
    using Clrpend = mmio::Field<NvicIcpr, 0, 32>;
  };
  struct NvicIpr0 : mmio::Register<NvicIpr0, mmio::access::Fifo, AtomicOps> {
    using Ip0 = mmio::Field<NvicIpr0, 6, 2>;
    using Ip1 = mmio::Field<NvicIpr0, 14, 2>;
    using Ip2 = mmio::Field<NvicIpr0, 22, 2>;
    using Ip3 = mmio::Field<NvicIpr0, 30, 2>;
  };
  struct NvicIpr1 : mmio::Register<NvicIpr1, mmio::access::Fifo, AtomicOps> {
    using Ip4 = mmio::Field<NvicIpr1, 6, 2>;
    using Ip5 = mmio::Field<NvicIpr1, 14, 2>;
    using Ip6 = mmio::Field<NvicIpr1, 22, 2>;
    using Ip7 = mmio::Field<NvicIpr1, 30, 2>;
  };
  struct NvicIpr2 : mmio::Register<NvicIpr2, mmio::access::Fifo, AtomicOps> {
    using Ip8 = mmio::Field<NvicIpr2, 6, 2>;
    using Ip9 = mmio::Field<NvicIpr2, 14, 2>;
    using Ip10 = mmio::Field<NvicIpr2, 22, 2>;
    using Ip11 = mmio::Field<NvicIpr2, 30, 2>;
  };
  struct NvicIpr3 : mmio::Register<NvicIpr3, mmio::access::Fifo, AtomicOps> {
    using Ip12 = mmio::Field<NvicIpr3, 6, 2>;
    using Ip13 = mmio::Field<NvicIpr3, 14, 2>;
    using Ip14 = mmio::Field<NvicIpr3, 22, 2>;
    using Ip15 = mmio::Field<NvicIpr3, 30, 2>;
  };
  struct NvicIpr4 : mmio::Register<NvicIpr4, mmio::access::Fifo, AtomicOps> {
    using Ip16 = mmio::Field<NvicIpr4, 6, 2>;
    using Ip17 = mmio::Field<NvicIpr4, 14, 2>;
    using Ip18 = mmio::Field<NvicIpr4, 22, 2>;
    using Ip19 = mmio::Field<NvicIpr4, 30, 2>;
  };
  struct NvicIpr5 : mmio::Register<NvicIpr5, mmio::access::Fifo, AtomicOps> {
    using Ip20 = mmio::Field<NvicIpr5, 6, 2>;
    using Ip21 = mmio::Field<NvicIpr5, 14, 2>;
    using Ip22 = mmio::Field<NvicIpr5, 22, 2>;
    using Ip23 = mmio::Field<NvicIpr5, 30, 2>;
  };
  struct NvicIpr6 : mmio::Register<NvicIpr6, mmio::access::Fifo, AtomicOps> {
    using Ip24 = mmio::Field<NvicIpr6, 6, 2>;
    using Ip25 = mmio::Field<NvicIpr6, 14, 2>;
    using Ip26 = mmio::Field<NvicIpr6, 22, 2>;
    using Ip27 = mmio::Field<NvicIpr6, 30, 2>;
  };
  struct NvicIpr7 : mmio::Register<NvicIpr7, mmio::access::Fifo, AtomicOps> {
    using Ip28 = mmio::Field<NvicIpr7, 6, 2>;
    using Ip29 = mmio::Field<NvicIpr7, 14, 2>;
    using Ip30 = mmio::Field<NvicIpr7, 22, 2>;
    using Ip31 = mmio::Field<NvicIpr7, 30, 2>;
  };
  struct Cpuid : mmio::Register<Cpuid, mmio::access::RO, AtomicOps> {
    using Revision = mmio::Field<Cpuid, 0, 4>;
    using Partno = mmio::Field<Cpuid, 4, 12>;
    using Architecture = mmio::Field<Cpuid, 16, 4>;
    using Variant = mmio::Field<Cpuid, 20, 4>;
    using Implementer = mmio::Field<Cpuid, 24, 8>;
  };
  struct Icsr : mmio::Register<Icsr, mmio::access::Fifo, AtomicOps> {
    using Vectactive = mmio::Field<Icsr, 0, 9>;
    using Vectpending = mmio::Field<Icsr, 12, 9>;
    using Isrpending = mmio::FlagField<Icsr, 22>;
    using Isrpreempt = mmio::FlagField<Icsr, 23>;
    using Pendstclr = mmio::FlagField<Icsr, 25>;
    using Pendstset = mmio::FlagField<Icsr, 26>;
    using Pendsvclr = mmio::FlagField<Icsr, 27>;
    using Pendsvset = mmio::FlagField<Icsr, 28>;
    using Nmipendset = mmio::FlagField<Icsr, 31>;
  };
  struct Vtor : mmio::Register<Vtor, mmio::access::Fifo, AtomicOps> {
    using Tbloff = mmio::Field<Vtor, 8, 24>;
  };
  struct Aircr : mmio::Register<Aircr, mmio::access::Fifo, AtomicOps> {
    using Vectclractive = mmio::FlagField<Aircr, 1>;
    using Sysresetreq = mmio::FlagField<Aircr, 2>;
    using Endianess = mmio::FlagField<Aircr, 15>;
    using Vectkey = mmio::Field<Aircr, 16, 16>;
  };
  struct Scr : mmio::Register<Scr, mmio::access::Fifo, AtomicOps> {
    using Sleeponexit = mmio::FlagField<Scr, 1>;
    using Sleepdeep = mmio::FlagField<Scr, 2>;
    using Sevonpend = mmio::FlagField<Scr, 4>;
  };
  struct Ccr : mmio::Register<Ccr, mmio::access::RO, AtomicOps> {
    using UnalignTrp = mmio::FlagField<Ccr, 3>;
    using Stkalign = mmio::FlagField<Ccr, 9>;
  };
  struct Shpr2 : mmio::Register<Shpr2, mmio::access::Fifo, AtomicOps> {
    using Pri11 = mmio::Field<Shpr2, 30, 2>;
  };
  struct Shpr3 : mmio::Register<Shpr3, mmio::access::Fifo, AtomicOps> {
    using Pri14 = mmio::Field<Shpr3, 22, 2>;
    using Pri15 = mmio::Field<Shpr3, 30, 2>;
  };
  struct Shcsr : mmio::Register<Shcsr, mmio::access::Fifo, AtomicOps> {
    using Svcallpended = mmio::FlagField<Shcsr, 15>;
  };
  struct MpuType : mmio::Register<MpuType, mmio::access::RO, AtomicOps> {
    using Separate = mmio::FlagField<MpuType, 0>;
    using Dregion = mmio::Field<MpuType, 8, 8>;
    using Iregion = mmio::Field<MpuType, 16, 8>;
  };
  struct MpuCtrl : mmio::Register<MpuCtrl, mmio::access::Fifo, AtomicOps> {
    using Enable = mmio::FlagField<MpuCtrl, 0>;
    using Hfnmiena = mmio::FlagField<MpuCtrl, 1>;
    using Privdefena = mmio::FlagField<MpuCtrl, 2>;
  };
  struct MpuRnr : mmio::Register<MpuRnr, mmio::access::Fifo, AtomicOps> {
    using Region = mmio::Field<MpuRnr, 0, 4>;
  };
  struct MpuRbar : mmio::Register<MpuRbar, mmio::access::Fifo, AtomicOps> {
    using Region = mmio::Field<MpuRbar, 0, 4>;
    using Valid = mmio::FlagField<MpuRbar, 4>;
    using Addr = mmio::Field<MpuRbar, 8, 24>;
  };
  struct MpuRasr : mmio::Register<MpuRasr, mmio::access::Fifo, AtomicOps> {
    using Enable = mmio::FlagField<MpuRasr, 0>;
    using Size = mmio::Field<MpuRasr, 1, 5>;
    using Srd = mmio::Field<MpuRasr, 8, 8>;
    using Attrs = mmio::Field<MpuRasr, 16, 16>;
  };

  std::uint32_t _pad0[14340];
  SystCsr syst_csr;  // 0xe010
  SystRvr syst_rvr;  // 0xe014
  SystCvr syst_cvr;  // 0xe018
  SystCalib syst_calib;  // 0xe01c
  std::uint32_t _pad1[56];
  NvicIser nvic_iser;  // 0xe100
  std::uint32_t _pad2[31];
  NvicIcer nvic_icer;  // 0xe180
  std::uint32_t _pad3[31];
  NvicIspr nvic_ispr;  // 0xe200
  std::uint32_t _pad4[31];
  NvicIcpr nvic_icpr;  // 0xe280
  std::uint32_t _pad5[95];
  NvicIpr0 nvic_ipr0;  // 0xe400
  NvicIpr1 nvic_ipr1;  // 0xe404
  NvicIpr2 nvic_ipr2;  // 0xe408
  NvicIpr3 nvic_ipr3;  // 0xe40c
  NvicIpr4 nvic_ipr4;  // 0xe410
  NvicIpr5 nvic_ipr5;  // 0xe414
  NvicIpr6 nvic_ipr6;  // 0xe418
  NvicIpr7 nvic_ipr7;  // 0xe41c
  std::uint32_t _pad6[568];
  Cpuid cpuid;  // 0xed00
  Icsr icsr;  // 0xed04
  Vtor vtor;  // 0xed08
  Aircr aircr;  // 0xed0c
  Scr scr;  // 0xed10
  Ccr ccr;  // 0xed14
  std::uint32_t _pad7;
  Shpr2 shpr2;  // 0xed1c
  Shpr3 shpr3;  // 0xed20
  Shcsr shcsr;  // 0xed24
  std::uint32_t _pad8[26];
  MpuType mpu_type;  // 0xed90
  MpuCtrl mpu_ctrl;  // 0xed94
  MpuRnr mpu_rnr;  // 0xed98
  MpuRbar mpu_rbar;  // 0xed9c
  MpuRasr mpu_rasr;  // 0xeda0
};

inline constexpr std::uintptr_t kPpbBase = 0xe0000000u;
inline Ppb<mmio::Rp2040AtomicOps>& ppb() noexcept {
  return addr::mmio_at<Ppb<mmio::Rp2040AtomicOps>, kPpbBase>();
}

using HwPpb = Ppb<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPpb>);
static_assert(sizeof(HwPpb) == 0xeda4);
static_assert(offsetof(HwPpb, syst_csr) == 0xe010);
static_assert(offsetof(HwPpb, syst_rvr) == 0xe014);
static_assert(offsetof(HwPpb, syst_cvr) == 0xe018);
static_assert(offsetof(HwPpb, syst_calib) == 0xe01c);
static_assert(offsetof(HwPpb, nvic_iser) == 0xe100);
static_assert(offsetof(HwPpb, nvic_icer) == 0xe180);
static_assert(offsetof(HwPpb, nvic_ispr) == 0xe200);
static_assert(offsetof(HwPpb, nvic_icpr) == 0xe280);
static_assert(offsetof(HwPpb, nvic_ipr0) == 0xe400);
static_assert(offsetof(HwPpb, nvic_ipr1) == 0xe404);
static_assert(offsetof(HwPpb, nvic_ipr2) == 0xe408);
static_assert(offsetof(HwPpb, nvic_ipr3) == 0xe40c);
static_assert(offsetof(HwPpb, nvic_ipr4) == 0xe410);
static_assert(offsetof(HwPpb, nvic_ipr5) == 0xe414);
static_assert(offsetof(HwPpb, nvic_ipr6) == 0xe418);
static_assert(offsetof(HwPpb, nvic_ipr7) == 0xe41c);
static_assert(offsetof(HwPpb, cpuid) == 0xed00);
static_assert(offsetof(HwPpb, icsr) == 0xed04);
static_assert(offsetof(HwPpb, vtor) == 0xed08);
static_assert(offsetof(HwPpb, aircr) == 0xed0c);
static_assert(offsetof(HwPpb, scr) == 0xed10);
static_assert(offsetof(HwPpb, ccr) == 0xed14);
static_assert(offsetof(HwPpb, shpr2) == 0xed1c);
static_assert(offsetof(HwPpb, shpr3) == 0xed20);
static_assert(offsetof(HwPpb, shcsr) == 0xed24);
static_assert(offsetof(HwPpb, mpu_type) == 0xed90);
static_assert(offsetof(HwPpb, mpu_ctrl) == 0xed94);
static_assert(offsetof(HwPpb, mpu_rnr) == 0xed98);
static_assert(offsetof(HwPpb, mpu_rbar) == 0xed9c);
static_assert(offsetof(HwPpb, mpu_rasr) == 0xeda0);

}  // namespace rp2040::regs::svd

#endif
