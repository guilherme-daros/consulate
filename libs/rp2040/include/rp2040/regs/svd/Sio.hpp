#ifndef CONSULATE_RP2040_REGS_SVD_SIO_HPP
#define CONSULATE_RP2040_REGS_SVD_SIO_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/Sio.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: SIO (Single-cycle IO block Provides core-local and inter-core hardware for the two processors, with single-cycle access.)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Sio : rp2040::regs::SioGpioOps<Sio<AtomicOps>, AtomicOps> {
  struct Cpuid : mmio::Register<Cpuid, mmio::access::RO, AtomicOps> {
    using CpuidField = mmio::Field<Cpuid, 0, 32>;
  };
  struct GpioIn : mmio::Register<GpioIn, mmio::access::RO, AtomicOps> {
    using GpioInField = mmio::Field<GpioIn, 0, 30>;
  };
  struct GpioHiIn : mmio::Register<GpioHiIn, mmio::access::RO, AtomicOps> {
    using GpioHiInField = mmio::Field<GpioHiIn, 0, 6>;
  };
  struct GpioOut : mmio::Register<GpioOut, mmio::access::Fifo, AtomicOps> {
    using GpioOutField = mmio::Field<GpioOut, 0, 30>;
  };
  struct GpioOutSet : mmio::Register<GpioOutSet, mmio::access::WO, AtomicOps> {
    using GpioOutSetField = mmio::Field<GpioOutSet, 0, 30>;
  };
  struct GpioOutClr : mmio::Register<GpioOutClr, mmio::access::WO, AtomicOps> {
    using GpioOutClrField = mmio::Field<GpioOutClr, 0, 30>;
  };
  struct GpioOutXor : mmio::Register<GpioOutXor, mmio::access::WO, AtomicOps> {
    using GpioOutXorField = mmio::Field<GpioOutXor, 0, 30>;
  };
  struct GpioOe : mmio::Register<GpioOe, mmio::access::Fifo, AtomicOps> {
    using GpioOeField = mmio::Field<GpioOe, 0, 30>;
  };
  struct GpioOeSet : mmio::Register<GpioOeSet, mmio::access::WO, AtomicOps> {
    using GpioOeSetField = mmio::Field<GpioOeSet, 0, 30>;
  };
  struct GpioOeClr : mmio::Register<GpioOeClr, mmio::access::WO, AtomicOps> {
    using GpioOeClrField = mmio::Field<GpioOeClr, 0, 30>;
  };
  struct GpioOeXor : mmio::Register<GpioOeXor, mmio::access::WO, AtomicOps> {
    using GpioOeXorField = mmio::Field<GpioOeXor, 0, 30>;
  };
  struct GpioHiOut : mmio::Register<GpioHiOut, mmio::access::Fifo, AtomicOps> {
    using GpioHiOutField = mmio::Field<GpioHiOut, 0, 6>;
  };
  struct GpioHiOutSet : mmio::Register<GpioHiOutSet, mmio::access::WO, AtomicOps> {
    using GpioHiOutSetField = mmio::Field<GpioHiOutSet, 0, 6>;
  };
  struct GpioHiOutClr : mmio::Register<GpioHiOutClr, mmio::access::WO, AtomicOps> {
    using GpioHiOutClrField = mmio::Field<GpioHiOutClr, 0, 6>;
  };
  struct GpioHiOutXor : mmio::Register<GpioHiOutXor, mmio::access::WO, AtomicOps> {
    using GpioHiOutXorField = mmio::Field<GpioHiOutXor, 0, 6>;
  };
  struct GpioHiOe : mmio::Register<GpioHiOe, mmio::access::Fifo, AtomicOps> {
    using GpioHiOeField = mmio::Field<GpioHiOe, 0, 6>;
  };
  struct GpioHiOeSet : mmio::Register<GpioHiOeSet, mmio::access::WO, AtomicOps> {
    using GpioHiOeSetField = mmio::Field<GpioHiOeSet, 0, 6>;
  };
  struct GpioHiOeClr : mmio::Register<GpioHiOeClr, mmio::access::WO, AtomicOps> {
    using GpioHiOeClrField = mmio::Field<GpioHiOeClr, 0, 6>;
  };
  struct GpioHiOeXor : mmio::Register<GpioHiOeXor, mmio::access::WO, AtomicOps> {
    using GpioHiOeXorField = mmio::Field<GpioHiOeXor, 0, 6>;
  };
  struct FifoSt : mmio::Register<FifoSt, mmio::access::Fifo, AtomicOps> {
    using Vld = mmio::FlagField<FifoSt, 0>;
    using Rdy = mmio::FlagField<FifoSt, 1>;
    using Wof = mmio::FlagField<FifoSt, 2>;
    using Roe = mmio::FlagField<FifoSt, 3>;
  };
  struct FifoWr : mmio::Register<FifoWr, mmio::access::WO, AtomicOps> {
    using FifoWrField = mmio::Field<FifoWr, 0, 32>;
  };
  struct FifoRd : mmio::Register<FifoRd, mmio::access::RO, AtomicOps> {
    using FifoRdField = mmio::Field<FifoRd, 0, 32>;
  };
  struct SpinlockSt : mmio::Register<SpinlockSt, mmio::access::RO, AtomicOps> {
    using SpinlockStField = mmio::Field<SpinlockSt, 0, 32>;
  };
  struct DivUdividend : mmio::Register<DivUdividend, mmio::access::Fifo, AtomicOps> {
    using DivUdividendField = mmio::Field<DivUdividend, 0, 32>;
  };
  struct DivUdivisor : mmio::Register<DivUdivisor, mmio::access::Fifo, AtomicOps> {
    using DivUdivisorField = mmio::Field<DivUdivisor, 0, 32>;
  };
  struct DivSdividend : mmio::Register<DivSdividend, mmio::access::Fifo, AtomicOps> {
    using DivSdividendField = mmio::Field<DivSdividend, 0, 32>;
  };
  struct DivSdivisor : mmio::Register<DivSdivisor, mmio::access::Fifo, AtomicOps> {
    using DivSdivisorField = mmio::Field<DivSdivisor, 0, 32>;
  };
  struct DivQuotient : mmio::Register<DivQuotient, mmio::access::Fifo, AtomicOps> {
    using DivQuotientField = mmio::Field<DivQuotient, 0, 32>;
  };
  struct DivRemainder : mmio::Register<DivRemainder, mmio::access::Fifo, AtomicOps> {
    using DivRemainderField = mmio::Field<DivRemainder, 0, 32>;
  };
  struct DivCsr : mmio::Register<DivCsr, mmio::access::RO, AtomicOps> {
    using Ready = mmio::FlagField<DivCsr, 0>;
    using Dirty = mmio::FlagField<DivCsr, 1>;
  };
  struct Interp0Accum0 : mmio::Register<Interp0Accum0, mmio::access::Fifo, AtomicOps> {
    using Interp0Accum0Field = mmio::Field<Interp0Accum0, 0, 32>;
  };
  struct Interp0Accum1 : mmio::Register<Interp0Accum1, mmio::access::Fifo, AtomicOps> {
    using Interp0Accum1Field = mmio::Field<Interp0Accum1, 0, 32>;
  };
  struct Interp0Base0 : mmio::Register<Interp0Base0, mmio::access::Fifo, AtomicOps> {
    using Interp0Base0Field = mmio::Field<Interp0Base0, 0, 32>;
  };
  struct Interp0Base1 : mmio::Register<Interp0Base1, mmio::access::Fifo, AtomicOps> {
    using Interp0Base1Field = mmio::Field<Interp0Base1, 0, 32>;
  };
  struct Interp0Base2 : mmio::Register<Interp0Base2, mmio::access::Fifo, AtomicOps> {
    using Interp0Base2Field = mmio::Field<Interp0Base2, 0, 32>;
  };
  struct Interp0PopLane0 : mmio::Register<Interp0PopLane0, mmio::access::RO, AtomicOps> {
    using Interp0PopLane0Field = mmio::Field<Interp0PopLane0, 0, 32>;
  };
  struct Interp0PopLane1 : mmio::Register<Interp0PopLane1, mmio::access::RO, AtomicOps> {
    using Interp0PopLane1Field = mmio::Field<Interp0PopLane1, 0, 32>;
  };
  struct Interp0PopFull : mmio::Register<Interp0PopFull, mmio::access::RO, AtomicOps> {
    using Interp0PopFullField = mmio::Field<Interp0PopFull, 0, 32>;
  };
  struct Interp0PeekLane0 : mmio::Register<Interp0PeekLane0, mmio::access::RO, AtomicOps> {
    using Interp0PeekLane0Field = mmio::Field<Interp0PeekLane0, 0, 32>;
  };
  struct Interp0PeekLane1 : mmio::Register<Interp0PeekLane1, mmio::access::RO, AtomicOps> {
    using Interp0PeekLane1Field = mmio::Field<Interp0PeekLane1, 0, 32>;
  };
  struct Interp0PeekFull : mmio::Register<Interp0PeekFull, mmio::access::RO, AtomicOps> {
    using Interp0PeekFullField = mmio::Field<Interp0PeekFull, 0, 32>;
  };
  struct Interp0CtrlLane0 : mmio::Register<Interp0CtrlLane0, mmio::access::Fifo, AtomicOps> {
    using Shift = mmio::Field<Interp0CtrlLane0, 0, 5>;
    using MaskLsb = mmio::Field<Interp0CtrlLane0, 5, 5>;
    using MaskMsb = mmio::Field<Interp0CtrlLane0, 10, 5>;
    using Signed_ = mmio::FlagField<Interp0CtrlLane0, 15>;
    using CrossInput = mmio::FlagField<Interp0CtrlLane0, 16>;
    using CrossResult = mmio::FlagField<Interp0CtrlLane0, 17>;
    using AddRaw = mmio::FlagField<Interp0CtrlLane0, 18>;
    using ForceMsb = mmio::Field<Interp0CtrlLane0, 19, 2>;
    using Blend = mmio::FlagField<Interp0CtrlLane0, 21>;
    using Overf0 = mmio::FlagField<Interp0CtrlLane0, 23>;
    using Overf1 = mmio::FlagField<Interp0CtrlLane0, 24>;
    using Overf = mmio::FlagField<Interp0CtrlLane0, 25>;
  };
  struct Interp0CtrlLane1 : mmio::Register<Interp0CtrlLane1, mmio::access::Fifo, AtomicOps> {
    using Shift = mmio::Field<Interp0CtrlLane1, 0, 5>;
    using MaskLsb = mmio::Field<Interp0CtrlLane1, 5, 5>;
    using MaskMsb = mmio::Field<Interp0CtrlLane1, 10, 5>;
    using Signed_ = mmio::FlagField<Interp0CtrlLane1, 15>;
    using CrossInput = mmio::FlagField<Interp0CtrlLane1, 16>;
    using CrossResult = mmio::FlagField<Interp0CtrlLane1, 17>;
    using AddRaw = mmio::FlagField<Interp0CtrlLane1, 18>;
    using ForceMsb = mmio::Field<Interp0CtrlLane1, 19, 2>;
  };
  struct Interp0Accum0Add : mmio::Register<Interp0Accum0Add, mmio::access::Fifo, AtomicOps> {
    using Interp0Accum0AddField = mmio::Field<Interp0Accum0Add, 0, 24>;
  };
  struct Interp0Accum1Add : mmio::Register<Interp0Accum1Add, mmio::access::Fifo, AtomicOps> {
    using Interp0Accum1AddField = mmio::Field<Interp0Accum1Add, 0, 24>;
  };
  struct Interp0Base1and0 : mmio::Register<Interp0Base1and0, mmio::access::WO, AtomicOps> {
    using Interp0Base1and0Field = mmio::Field<Interp0Base1and0, 0, 32>;
  };
  struct Interp1Accum0 : mmio::Register<Interp1Accum0, mmio::access::Fifo, AtomicOps> {
    using Interp1Accum0Field = mmio::Field<Interp1Accum0, 0, 32>;
  };
  struct Interp1Accum1 : mmio::Register<Interp1Accum1, mmio::access::Fifo, AtomicOps> {
    using Interp1Accum1Field = mmio::Field<Interp1Accum1, 0, 32>;
  };
  struct Interp1Base0 : mmio::Register<Interp1Base0, mmio::access::Fifo, AtomicOps> {
    using Interp1Base0Field = mmio::Field<Interp1Base0, 0, 32>;
  };
  struct Interp1Base1 : mmio::Register<Interp1Base1, mmio::access::Fifo, AtomicOps> {
    using Interp1Base1Field = mmio::Field<Interp1Base1, 0, 32>;
  };
  struct Interp1Base2 : mmio::Register<Interp1Base2, mmio::access::Fifo, AtomicOps> {
    using Interp1Base2Field = mmio::Field<Interp1Base2, 0, 32>;
  };
  struct Interp1PopLane0 : mmio::Register<Interp1PopLane0, mmio::access::RO, AtomicOps> {
    using Interp1PopLane0Field = mmio::Field<Interp1PopLane0, 0, 32>;
  };
  struct Interp1PopLane1 : mmio::Register<Interp1PopLane1, mmio::access::RO, AtomicOps> {
    using Interp1PopLane1Field = mmio::Field<Interp1PopLane1, 0, 32>;
  };
  struct Interp1PopFull : mmio::Register<Interp1PopFull, mmio::access::RO, AtomicOps> {
    using Interp1PopFullField = mmio::Field<Interp1PopFull, 0, 32>;
  };
  struct Interp1PeekLane0 : mmio::Register<Interp1PeekLane0, mmio::access::RO, AtomicOps> {
    using Interp1PeekLane0Field = mmio::Field<Interp1PeekLane0, 0, 32>;
  };
  struct Interp1PeekLane1 : mmio::Register<Interp1PeekLane1, mmio::access::RO, AtomicOps> {
    using Interp1PeekLane1Field = mmio::Field<Interp1PeekLane1, 0, 32>;
  };
  struct Interp1PeekFull : mmio::Register<Interp1PeekFull, mmio::access::RO, AtomicOps> {
    using Interp1PeekFullField = mmio::Field<Interp1PeekFull, 0, 32>;
  };
  struct Interp1CtrlLane0 : mmio::Register<Interp1CtrlLane0, mmio::access::Fifo, AtomicOps> {
    using Shift = mmio::Field<Interp1CtrlLane0, 0, 5>;
    using MaskLsb = mmio::Field<Interp1CtrlLane0, 5, 5>;
    using MaskMsb = mmio::Field<Interp1CtrlLane0, 10, 5>;
    using Signed_ = mmio::FlagField<Interp1CtrlLane0, 15>;
    using CrossInput = mmio::FlagField<Interp1CtrlLane0, 16>;
    using CrossResult = mmio::FlagField<Interp1CtrlLane0, 17>;
    using AddRaw = mmio::FlagField<Interp1CtrlLane0, 18>;
    using ForceMsb = mmio::Field<Interp1CtrlLane0, 19, 2>;
    using Clamp = mmio::FlagField<Interp1CtrlLane0, 22>;
    using Overf0 = mmio::FlagField<Interp1CtrlLane0, 23>;
    using Overf1 = mmio::FlagField<Interp1CtrlLane0, 24>;
    using Overf = mmio::FlagField<Interp1CtrlLane0, 25>;
  };
  struct Interp1CtrlLane1 : mmio::Register<Interp1CtrlLane1, mmio::access::Fifo, AtomicOps> {
    using Shift = mmio::Field<Interp1CtrlLane1, 0, 5>;
    using MaskLsb = mmio::Field<Interp1CtrlLane1, 5, 5>;
    using MaskMsb = mmio::Field<Interp1CtrlLane1, 10, 5>;
    using Signed_ = mmio::FlagField<Interp1CtrlLane1, 15>;
    using CrossInput = mmio::FlagField<Interp1CtrlLane1, 16>;
    using CrossResult = mmio::FlagField<Interp1CtrlLane1, 17>;
    using AddRaw = mmio::FlagField<Interp1CtrlLane1, 18>;
    using ForceMsb = mmio::Field<Interp1CtrlLane1, 19, 2>;
  };
  struct Interp1Accum0Add : mmio::Register<Interp1Accum0Add, mmio::access::Fifo, AtomicOps> {
    using Interp1Accum0AddField = mmio::Field<Interp1Accum0Add, 0, 24>;
  };
  struct Interp1Accum1Add : mmio::Register<Interp1Accum1Add, mmio::access::Fifo, AtomicOps> {
    using Interp1Accum1AddField = mmio::Field<Interp1Accum1Add, 0, 24>;
  };
  struct Interp1Base1and0 : mmio::Register<Interp1Base1and0, mmio::access::WO, AtomicOps> {
    using Interp1Base1and0Field = mmio::Field<Interp1Base1and0, 0, 32>;
  };
  struct Spinlock0 : mmio::Register<Spinlock0, mmio::access::Fifo, AtomicOps> {
    using Spinlock0Field = mmio::Field<Spinlock0, 0, 32>;
  };
  struct Spinlock1 : mmio::Register<Spinlock1, mmio::access::Fifo, AtomicOps> {
    using Spinlock1Field = mmio::Field<Spinlock1, 0, 32>;
  };
  struct Spinlock2 : mmio::Register<Spinlock2, mmio::access::Fifo, AtomicOps> {
    using Spinlock2Field = mmio::Field<Spinlock2, 0, 32>;
  };
  struct Spinlock3 : mmio::Register<Spinlock3, mmio::access::Fifo, AtomicOps> {
    using Spinlock3Field = mmio::Field<Spinlock3, 0, 32>;
  };
  struct Spinlock4 : mmio::Register<Spinlock4, mmio::access::Fifo, AtomicOps> {
    using Spinlock4Field = mmio::Field<Spinlock4, 0, 32>;
  };
  struct Spinlock5 : mmio::Register<Spinlock5, mmio::access::Fifo, AtomicOps> {
    using Spinlock5Field = mmio::Field<Spinlock5, 0, 32>;
  };
  struct Spinlock6 : mmio::Register<Spinlock6, mmio::access::Fifo, AtomicOps> {
    using Spinlock6Field = mmio::Field<Spinlock6, 0, 32>;
  };
  struct Spinlock7 : mmio::Register<Spinlock7, mmio::access::Fifo, AtomicOps> {
    using Spinlock7Field = mmio::Field<Spinlock7, 0, 32>;
  };
  struct Spinlock8 : mmio::Register<Spinlock8, mmio::access::Fifo, AtomicOps> {
    using Spinlock8Field = mmio::Field<Spinlock8, 0, 32>;
  };
  struct Spinlock9 : mmio::Register<Spinlock9, mmio::access::Fifo, AtomicOps> {
    using Spinlock9Field = mmio::Field<Spinlock9, 0, 32>;
  };
  struct Spinlock10 : mmio::Register<Spinlock10, mmio::access::Fifo, AtomicOps> {
    using Spinlock10Field = mmio::Field<Spinlock10, 0, 32>;
  };
  struct Spinlock11 : mmio::Register<Spinlock11, mmio::access::Fifo, AtomicOps> {
    using Spinlock11Field = mmio::Field<Spinlock11, 0, 32>;
  };
  struct Spinlock12 : mmio::Register<Spinlock12, mmio::access::Fifo, AtomicOps> {
    using Spinlock12Field = mmio::Field<Spinlock12, 0, 32>;
  };
  struct Spinlock13 : mmio::Register<Spinlock13, mmio::access::Fifo, AtomicOps> {
    using Spinlock13Field = mmio::Field<Spinlock13, 0, 32>;
  };
  struct Spinlock14 : mmio::Register<Spinlock14, mmio::access::Fifo, AtomicOps> {
    using Spinlock14Field = mmio::Field<Spinlock14, 0, 32>;
  };
  struct Spinlock15 : mmio::Register<Spinlock15, mmio::access::Fifo, AtomicOps> {
    using Spinlock15Field = mmio::Field<Spinlock15, 0, 32>;
  };
  struct Spinlock16 : mmio::Register<Spinlock16, mmio::access::Fifo, AtomicOps> {
    using Spinlock16Field = mmio::Field<Spinlock16, 0, 32>;
  };
  struct Spinlock17 : mmio::Register<Spinlock17, mmio::access::Fifo, AtomicOps> {
    using Spinlock17Field = mmio::Field<Spinlock17, 0, 32>;
  };
  struct Spinlock18 : mmio::Register<Spinlock18, mmio::access::Fifo, AtomicOps> {
    using Spinlock18Field = mmio::Field<Spinlock18, 0, 32>;
  };
  struct Spinlock19 : mmio::Register<Spinlock19, mmio::access::Fifo, AtomicOps> {
    using Spinlock19Field = mmio::Field<Spinlock19, 0, 32>;
  };
  struct Spinlock20 : mmio::Register<Spinlock20, mmio::access::Fifo, AtomicOps> {
    using Spinlock20Field = mmio::Field<Spinlock20, 0, 32>;
  };
  struct Spinlock21 : mmio::Register<Spinlock21, mmio::access::Fifo, AtomicOps> {
    using Spinlock21Field = mmio::Field<Spinlock21, 0, 32>;
  };
  struct Spinlock22 : mmio::Register<Spinlock22, mmio::access::Fifo, AtomicOps> {
    using Spinlock22Field = mmio::Field<Spinlock22, 0, 32>;
  };
  struct Spinlock23 : mmio::Register<Spinlock23, mmio::access::Fifo, AtomicOps> {
    using Spinlock23Field = mmio::Field<Spinlock23, 0, 32>;
  };
  struct Spinlock24 : mmio::Register<Spinlock24, mmio::access::Fifo, AtomicOps> {
    using Spinlock24Field = mmio::Field<Spinlock24, 0, 32>;
  };
  struct Spinlock25 : mmio::Register<Spinlock25, mmio::access::Fifo, AtomicOps> {
    using Spinlock25Field = mmio::Field<Spinlock25, 0, 32>;
  };
  struct Spinlock26 : mmio::Register<Spinlock26, mmio::access::Fifo, AtomicOps> {
    using Spinlock26Field = mmio::Field<Spinlock26, 0, 32>;
  };
  struct Spinlock27 : mmio::Register<Spinlock27, mmio::access::Fifo, AtomicOps> {
    using Spinlock27Field = mmio::Field<Spinlock27, 0, 32>;
  };
  struct Spinlock28 : mmio::Register<Spinlock28, mmio::access::Fifo, AtomicOps> {
    using Spinlock28Field = mmio::Field<Spinlock28, 0, 32>;
  };
  struct Spinlock29 : mmio::Register<Spinlock29, mmio::access::Fifo, AtomicOps> {
    using Spinlock29Field = mmio::Field<Spinlock29, 0, 32>;
  };
  struct Spinlock30 : mmio::Register<Spinlock30, mmio::access::Fifo, AtomicOps> {
    using Spinlock30Field = mmio::Field<Spinlock30, 0, 32>;
  };
  struct Spinlock31 : mmio::Register<Spinlock31, mmio::access::Fifo, AtomicOps> {
    using Spinlock31Field = mmio::Field<Spinlock31, 0, 32>;
  };

  Cpuid cpuid;  // 0x0000
  GpioIn gpio_in;  // 0x0004
  GpioHiIn gpio_hi_in;  // 0x0008
  std::uint32_t _pad0;
  GpioOut gpio_out;  // 0x0010
  GpioOutSet gpio_out_set;  // 0x0014
  GpioOutClr gpio_out_clr;  // 0x0018
  GpioOutXor gpio_out_xor;  // 0x001c
  GpioOe gpio_oe;  // 0x0020
  GpioOeSet gpio_oe_set;  // 0x0024
  GpioOeClr gpio_oe_clr;  // 0x0028
  GpioOeXor gpio_oe_xor;  // 0x002c
  GpioHiOut gpio_hi_out;  // 0x0030
  GpioHiOutSet gpio_hi_out_set;  // 0x0034
  GpioHiOutClr gpio_hi_out_clr;  // 0x0038
  GpioHiOutXor gpio_hi_out_xor;  // 0x003c
  GpioHiOe gpio_hi_oe;  // 0x0040
  GpioHiOeSet gpio_hi_oe_set;  // 0x0044
  GpioHiOeClr gpio_hi_oe_clr;  // 0x0048
  GpioHiOeXor gpio_hi_oe_xor;  // 0x004c
  FifoSt fifo_st;  // 0x0050
  FifoWr fifo_wr;  // 0x0054
  FifoRd fifo_rd;  // 0x0058
  SpinlockSt spinlock_st;  // 0x005c
  DivUdividend div_udividend;  // 0x0060
  DivUdivisor div_udivisor;  // 0x0064
  DivSdividend div_sdividend;  // 0x0068
  DivSdivisor div_sdivisor;  // 0x006c
  DivQuotient div_quotient;  // 0x0070
  DivRemainder div_remainder;  // 0x0074
  DivCsr div_csr;  // 0x0078
  std::uint32_t _pad1;
  Interp0Accum0 interp0_accum0;  // 0x0080
  Interp0Accum1 interp0_accum1;  // 0x0084
  Interp0Base0 interp0_base0;  // 0x0088
  Interp0Base1 interp0_base1;  // 0x008c
  Interp0Base2 interp0_base2;  // 0x0090
  Interp0PopLane0 interp0_pop_lane0;  // 0x0094
  Interp0PopLane1 interp0_pop_lane1;  // 0x0098
  Interp0PopFull interp0_pop_full;  // 0x009c
  Interp0PeekLane0 interp0_peek_lane0;  // 0x00a0
  Interp0PeekLane1 interp0_peek_lane1;  // 0x00a4
  Interp0PeekFull interp0_peek_full;  // 0x00a8
  Interp0CtrlLane0 interp0_ctrl_lane0;  // 0x00ac
  Interp0CtrlLane1 interp0_ctrl_lane1;  // 0x00b0
  Interp0Accum0Add interp0_accum0_add;  // 0x00b4
  Interp0Accum1Add interp0_accum1_add;  // 0x00b8
  Interp0Base1and0 interp0_base_1and0;  // 0x00bc
  Interp1Accum0 interp1_accum0;  // 0x00c0
  Interp1Accum1 interp1_accum1;  // 0x00c4
  Interp1Base0 interp1_base0;  // 0x00c8
  Interp1Base1 interp1_base1;  // 0x00cc
  Interp1Base2 interp1_base2;  // 0x00d0
  Interp1PopLane0 interp1_pop_lane0;  // 0x00d4
  Interp1PopLane1 interp1_pop_lane1;  // 0x00d8
  Interp1PopFull interp1_pop_full;  // 0x00dc
  Interp1PeekLane0 interp1_peek_lane0;  // 0x00e0
  Interp1PeekLane1 interp1_peek_lane1;  // 0x00e4
  Interp1PeekFull interp1_peek_full;  // 0x00e8
  Interp1CtrlLane0 interp1_ctrl_lane0;  // 0x00ec
  Interp1CtrlLane1 interp1_ctrl_lane1;  // 0x00f0
  Interp1Accum0Add interp1_accum0_add;  // 0x00f4
  Interp1Accum1Add interp1_accum1_add;  // 0x00f8
  Interp1Base1and0 interp1_base_1and0;  // 0x00fc
  Spinlock0 spinlock0;  // 0x0100
  Spinlock1 spinlock1;  // 0x0104
  Spinlock2 spinlock2;  // 0x0108
  Spinlock3 spinlock3;  // 0x010c
  Spinlock4 spinlock4;  // 0x0110
  Spinlock5 spinlock5;  // 0x0114
  Spinlock6 spinlock6;  // 0x0118
  Spinlock7 spinlock7;  // 0x011c
  Spinlock8 spinlock8;  // 0x0120
  Spinlock9 spinlock9;  // 0x0124
  Spinlock10 spinlock10;  // 0x0128
  Spinlock11 spinlock11;  // 0x012c
  Spinlock12 spinlock12;  // 0x0130
  Spinlock13 spinlock13;  // 0x0134
  Spinlock14 spinlock14;  // 0x0138
  Spinlock15 spinlock15;  // 0x013c
  Spinlock16 spinlock16;  // 0x0140
  Spinlock17 spinlock17;  // 0x0144
  Spinlock18 spinlock18;  // 0x0148
  Spinlock19 spinlock19;  // 0x014c
  Spinlock20 spinlock20;  // 0x0150
  Spinlock21 spinlock21;  // 0x0154
  Spinlock22 spinlock22;  // 0x0158
  Spinlock23 spinlock23;  // 0x015c
  Spinlock24 spinlock24;  // 0x0160
  Spinlock25 spinlock25;  // 0x0164
  Spinlock26 spinlock26;  // 0x0168
  Spinlock27 spinlock27;  // 0x016c
  Spinlock28 spinlock28;  // 0x0170
  Spinlock29 spinlock29;  // 0x0174
  Spinlock30 spinlock30;  // 0x0178
  Spinlock31 spinlock31;  // 0x017c
};

inline constexpr std::uintptr_t kSioBase = 0xd0000000u;
inline Sio<mmio::Rp2040AtomicOps>& sio() noexcept {
  return addr::mmio_at<Sio<mmio::Rp2040AtomicOps>, kSioBase>();
}

using HwSio = Sio<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwSio>);
static_assert(sizeof(HwSio) == 0x0180);
static_assert(offsetof(HwSio, cpuid) == 0x0000);
static_assert(offsetof(HwSio, gpio_in) == 0x0004);
static_assert(offsetof(HwSio, gpio_hi_in) == 0x0008);
static_assert(offsetof(HwSio, gpio_out) == 0x0010);
static_assert(offsetof(HwSio, gpio_out_set) == 0x0014);
static_assert(offsetof(HwSio, gpio_out_clr) == 0x0018);
static_assert(offsetof(HwSio, gpio_out_xor) == 0x001c);
static_assert(offsetof(HwSio, gpio_oe) == 0x0020);
static_assert(offsetof(HwSio, gpio_oe_set) == 0x0024);
static_assert(offsetof(HwSio, gpio_oe_clr) == 0x0028);
static_assert(offsetof(HwSio, gpio_oe_xor) == 0x002c);
static_assert(offsetof(HwSio, gpio_hi_out) == 0x0030);
static_assert(offsetof(HwSio, gpio_hi_out_set) == 0x0034);
static_assert(offsetof(HwSio, gpio_hi_out_clr) == 0x0038);
static_assert(offsetof(HwSio, gpio_hi_out_xor) == 0x003c);
static_assert(offsetof(HwSio, gpio_hi_oe) == 0x0040);
static_assert(offsetof(HwSio, gpio_hi_oe_set) == 0x0044);
static_assert(offsetof(HwSio, gpio_hi_oe_clr) == 0x0048);
static_assert(offsetof(HwSio, gpio_hi_oe_xor) == 0x004c);
static_assert(offsetof(HwSio, fifo_st) == 0x0050);
static_assert(offsetof(HwSio, fifo_wr) == 0x0054);
static_assert(offsetof(HwSio, fifo_rd) == 0x0058);
static_assert(offsetof(HwSio, spinlock_st) == 0x005c);
static_assert(offsetof(HwSio, div_udividend) == 0x0060);
static_assert(offsetof(HwSio, div_udivisor) == 0x0064);
static_assert(offsetof(HwSio, div_sdividend) == 0x0068);
static_assert(offsetof(HwSio, div_sdivisor) == 0x006c);
static_assert(offsetof(HwSio, div_quotient) == 0x0070);
static_assert(offsetof(HwSio, div_remainder) == 0x0074);
static_assert(offsetof(HwSio, div_csr) == 0x0078);
static_assert(offsetof(HwSio, interp0_accum0) == 0x0080);
static_assert(offsetof(HwSio, interp0_accum1) == 0x0084);
static_assert(offsetof(HwSio, interp0_base0) == 0x0088);
static_assert(offsetof(HwSio, interp0_base1) == 0x008c);
static_assert(offsetof(HwSio, interp0_base2) == 0x0090);
static_assert(offsetof(HwSio, interp0_pop_lane0) == 0x0094);
static_assert(offsetof(HwSio, interp0_pop_lane1) == 0x0098);
static_assert(offsetof(HwSio, interp0_pop_full) == 0x009c);
static_assert(offsetof(HwSio, interp0_peek_lane0) == 0x00a0);
static_assert(offsetof(HwSio, interp0_peek_lane1) == 0x00a4);
static_assert(offsetof(HwSio, interp0_peek_full) == 0x00a8);
static_assert(offsetof(HwSio, interp0_ctrl_lane0) == 0x00ac);
static_assert(offsetof(HwSio, interp0_ctrl_lane1) == 0x00b0);
static_assert(offsetof(HwSio, interp0_accum0_add) == 0x00b4);
static_assert(offsetof(HwSio, interp0_accum1_add) == 0x00b8);
static_assert(offsetof(HwSio, interp0_base_1and0) == 0x00bc);
static_assert(offsetof(HwSio, interp1_accum0) == 0x00c0);
static_assert(offsetof(HwSio, interp1_accum1) == 0x00c4);
static_assert(offsetof(HwSio, interp1_base0) == 0x00c8);
static_assert(offsetof(HwSio, interp1_base1) == 0x00cc);
static_assert(offsetof(HwSio, interp1_base2) == 0x00d0);
static_assert(offsetof(HwSio, interp1_pop_lane0) == 0x00d4);
static_assert(offsetof(HwSio, interp1_pop_lane1) == 0x00d8);
static_assert(offsetof(HwSio, interp1_pop_full) == 0x00dc);
static_assert(offsetof(HwSio, interp1_peek_lane0) == 0x00e0);
static_assert(offsetof(HwSio, interp1_peek_lane1) == 0x00e4);
static_assert(offsetof(HwSio, interp1_peek_full) == 0x00e8);
static_assert(offsetof(HwSio, interp1_ctrl_lane0) == 0x00ec);
static_assert(offsetof(HwSio, interp1_ctrl_lane1) == 0x00f0);
static_assert(offsetof(HwSio, interp1_accum0_add) == 0x00f4);
static_assert(offsetof(HwSio, interp1_accum1_add) == 0x00f8);
static_assert(offsetof(HwSio, interp1_base_1and0) == 0x00fc);
static_assert(offsetof(HwSio, spinlock0) == 0x0100);
static_assert(offsetof(HwSio, spinlock1) == 0x0104);
static_assert(offsetof(HwSio, spinlock2) == 0x0108);
static_assert(offsetof(HwSio, spinlock3) == 0x010c);
static_assert(offsetof(HwSio, spinlock4) == 0x0110);
static_assert(offsetof(HwSio, spinlock5) == 0x0114);
static_assert(offsetof(HwSio, spinlock6) == 0x0118);
static_assert(offsetof(HwSio, spinlock7) == 0x011c);
static_assert(offsetof(HwSio, spinlock8) == 0x0120);
static_assert(offsetof(HwSio, spinlock9) == 0x0124);
static_assert(offsetof(HwSio, spinlock10) == 0x0128);
static_assert(offsetof(HwSio, spinlock11) == 0x012c);
static_assert(offsetof(HwSio, spinlock12) == 0x0130);
static_assert(offsetof(HwSio, spinlock13) == 0x0134);
static_assert(offsetof(HwSio, spinlock14) == 0x0138);
static_assert(offsetof(HwSio, spinlock15) == 0x013c);
static_assert(offsetof(HwSio, spinlock16) == 0x0140);
static_assert(offsetof(HwSio, spinlock17) == 0x0144);
static_assert(offsetof(HwSio, spinlock18) == 0x0148);
static_assert(offsetof(HwSio, spinlock19) == 0x014c);
static_assert(offsetof(HwSio, spinlock20) == 0x0150);
static_assert(offsetof(HwSio, spinlock21) == 0x0154);
static_assert(offsetof(HwSio, spinlock22) == 0x0158);
static_assert(offsetof(HwSio, spinlock23) == 0x015c);
static_assert(offsetof(HwSio, spinlock24) == 0x0160);
static_assert(offsetof(HwSio, spinlock25) == 0x0164);
static_assert(offsetof(HwSio, spinlock26) == 0x0168);
static_assert(offsetof(HwSio, spinlock27) == 0x016c);
static_assert(offsetof(HwSio, spinlock28) == 0x0170);
static_assert(offsetof(HwSio, spinlock29) == 0x0174);
static_assert(offsetof(HwSio, spinlock30) == 0x0178);
static_assert(offsetof(HwSio, spinlock31) == 0x017c);

}  // namespace rp2040::regs::svd

#endif
