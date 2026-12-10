#ifndef CONSULATE_RP2040_REGS_SVD_PIO_HPP
#define CONSULATE_RP2040_REGS_SVD_PIO_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PIO0 (Programmable IO block)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Pio {
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using SmEnable = mmio::Field<Ctrl, 0, 4>;
    using SmRestart = mmio::Field<Ctrl, 4, 4>;
    using ClkdivRestart = mmio::Field<Ctrl, 8, 4>;
  };
  struct Fstat : mmio::Register<Fstat, mmio::access::RO, AtomicOps> {
    using Rxfull = mmio::Field<Fstat, 0, 4>;
    using Rxempty = mmio::Field<Fstat, 8, 4>;
    using Txfull = mmio::Field<Fstat, 16, 4>;
    using Txempty = mmio::Field<Fstat, 24, 4>;
  };
  struct Fdebug : mmio::Register<Fdebug, mmio::access::RW1C, AtomicOps> {
    using Rxstall = mmio::Field<Fdebug, 0, 4>;
    using Rxunder = mmio::Field<Fdebug, 8, 4>;
    using Txover = mmio::Field<Fdebug, 16, 4>;
    using Txstall = mmio::Field<Fdebug, 24, 4>;
  };
  struct Flevel : mmio::Register<Flevel, mmio::access::RO, AtomicOps> {
    using Tx0 = mmio::Field<Flevel, 0, 4>;
    using Rx0 = mmio::Field<Flevel, 4, 4>;
    using Tx1 = mmio::Field<Flevel, 8, 4>;
    using Rx1 = mmio::Field<Flevel, 12, 4>;
    using Tx2 = mmio::Field<Flevel, 16, 4>;
    using Rx2 = mmio::Field<Flevel, 20, 4>;
    using Tx3 = mmio::Field<Flevel, 24, 4>;
    using Rx3 = mmio::Field<Flevel, 28, 4>;
  };
  struct Txf0 : mmio::Register<Txf0, mmio::access::WO, AtomicOps> {
    using Txf0Field = mmio::Field<Txf0, 0, 32>;
  };
  struct Txf1 : mmio::Register<Txf1, mmio::access::WO, AtomicOps> {
    using Txf1Field = mmio::Field<Txf1, 0, 32>;
  };
  struct Txf2 : mmio::Register<Txf2, mmio::access::WO, AtomicOps> {
    using Txf2Field = mmio::Field<Txf2, 0, 32>;
  };
  struct Txf3 : mmio::Register<Txf3, mmio::access::WO, AtomicOps> {
    using Txf3Field = mmio::Field<Txf3, 0, 32>;
  };
  struct Rxf0 : mmio::Register<Rxf0, mmio::access::RO, AtomicOps> {
    using Rxf0Field = mmio::Field<Rxf0, 0, 32>;
  };
  struct Rxf1 : mmio::Register<Rxf1, mmio::access::RO, AtomicOps> {
    using Rxf1Field = mmio::Field<Rxf1, 0, 32>;
  };
  struct Rxf2 : mmio::Register<Rxf2, mmio::access::RO, AtomicOps> {
    using Rxf2Field = mmio::Field<Rxf2, 0, 32>;
  };
  struct Rxf3 : mmio::Register<Rxf3, mmio::access::RO, AtomicOps> {
    using Rxf3Field = mmio::Field<Rxf3, 0, 32>;
  };
  struct Irq : mmio::Register<Irq, mmio::access::RW1C, AtomicOps> {
    using IrqField = mmio::Field<Irq, 0, 8>;
  };
  struct IrqForce : mmio::Register<IrqForce, mmio::access::WO, AtomicOps> {
    using IrqForceField = mmio::Field<IrqForce, 0, 8>;
  };
  struct InputSyncBypass : mmio::Register<InputSyncBypass, mmio::access::RW, AtomicOps> {
    using InputSyncBypassField = mmio::Field<InputSyncBypass, 0, 32>;
  };
  struct DbgPadout : mmio::Register<DbgPadout, mmio::access::RO, AtomicOps> {
    using DbgPadoutField = mmio::Field<DbgPadout, 0, 32>;
  };
  struct DbgPadoe : mmio::Register<DbgPadoe, mmio::access::RO, AtomicOps> {
    using DbgPadoeField = mmio::Field<DbgPadoe, 0, 32>;
  };
  struct DbgCfginfo : mmio::Register<DbgCfginfo, mmio::access::RO, AtomicOps> {
    using FifoDepth = mmio::Field<DbgCfginfo, 0, 6>;
    using SmCount = mmio::Field<DbgCfginfo, 8, 4>;
    using ImemSize = mmio::Field<DbgCfginfo, 16, 6>;
  };
  struct InstrMem0 : mmio::Register<InstrMem0, mmio::access::WO, AtomicOps> {
    using InstrMem0Field = mmio::Field<InstrMem0, 0, 16>;
  };
  struct InstrMem1 : mmio::Register<InstrMem1, mmio::access::WO, AtomicOps> {
    using InstrMem1Field = mmio::Field<InstrMem1, 0, 16>;
  };
  struct InstrMem2 : mmio::Register<InstrMem2, mmio::access::WO, AtomicOps> {
    using InstrMem2Field = mmio::Field<InstrMem2, 0, 16>;
  };
  struct InstrMem3 : mmio::Register<InstrMem3, mmio::access::WO, AtomicOps> {
    using InstrMem3Field = mmio::Field<InstrMem3, 0, 16>;
  };
  struct InstrMem4 : mmio::Register<InstrMem4, mmio::access::WO, AtomicOps> {
    using InstrMem4Field = mmio::Field<InstrMem4, 0, 16>;
  };
  struct InstrMem5 : mmio::Register<InstrMem5, mmio::access::WO, AtomicOps> {
    using InstrMem5Field = mmio::Field<InstrMem5, 0, 16>;
  };
  struct InstrMem6 : mmio::Register<InstrMem6, mmio::access::WO, AtomicOps> {
    using InstrMem6Field = mmio::Field<InstrMem6, 0, 16>;
  };
  struct InstrMem7 : mmio::Register<InstrMem7, mmio::access::WO, AtomicOps> {
    using InstrMem7Field = mmio::Field<InstrMem7, 0, 16>;
  };
  struct InstrMem8 : mmio::Register<InstrMem8, mmio::access::WO, AtomicOps> {
    using InstrMem8Field = mmio::Field<InstrMem8, 0, 16>;
  };
  struct InstrMem9 : mmio::Register<InstrMem9, mmio::access::WO, AtomicOps> {
    using InstrMem9Field = mmio::Field<InstrMem9, 0, 16>;
  };
  struct InstrMem10 : mmio::Register<InstrMem10, mmio::access::WO, AtomicOps> {
    using InstrMem10Field = mmio::Field<InstrMem10, 0, 16>;
  };
  struct InstrMem11 : mmio::Register<InstrMem11, mmio::access::WO, AtomicOps> {
    using InstrMem11Field = mmio::Field<InstrMem11, 0, 16>;
  };
  struct InstrMem12 : mmio::Register<InstrMem12, mmio::access::WO, AtomicOps> {
    using InstrMem12Field = mmio::Field<InstrMem12, 0, 16>;
  };
  struct InstrMem13 : mmio::Register<InstrMem13, mmio::access::WO, AtomicOps> {
    using InstrMem13Field = mmio::Field<InstrMem13, 0, 16>;
  };
  struct InstrMem14 : mmio::Register<InstrMem14, mmio::access::WO, AtomicOps> {
    using InstrMem14Field = mmio::Field<InstrMem14, 0, 16>;
  };
  struct InstrMem15 : mmio::Register<InstrMem15, mmio::access::WO, AtomicOps> {
    using InstrMem15Field = mmio::Field<InstrMem15, 0, 16>;
  };
  struct InstrMem16 : mmio::Register<InstrMem16, mmio::access::WO, AtomicOps> {
    using InstrMem16Field = mmio::Field<InstrMem16, 0, 16>;
  };
  struct InstrMem17 : mmio::Register<InstrMem17, mmio::access::WO, AtomicOps> {
    using InstrMem17Field = mmio::Field<InstrMem17, 0, 16>;
  };
  struct InstrMem18 : mmio::Register<InstrMem18, mmio::access::WO, AtomicOps> {
    using InstrMem18Field = mmio::Field<InstrMem18, 0, 16>;
  };
  struct InstrMem19 : mmio::Register<InstrMem19, mmio::access::WO, AtomicOps> {
    using InstrMem19Field = mmio::Field<InstrMem19, 0, 16>;
  };
  struct InstrMem20 : mmio::Register<InstrMem20, mmio::access::WO, AtomicOps> {
    using InstrMem20Field = mmio::Field<InstrMem20, 0, 16>;
  };
  struct InstrMem21 : mmio::Register<InstrMem21, mmio::access::WO, AtomicOps> {
    using InstrMem21Field = mmio::Field<InstrMem21, 0, 16>;
  };
  struct InstrMem22 : mmio::Register<InstrMem22, mmio::access::WO, AtomicOps> {
    using InstrMem22Field = mmio::Field<InstrMem22, 0, 16>;
  };
  struct InstrMem23 : mmio::Register<InstrMem23, mmio::access::WO, AtomicOps> {
    using InstrMem23Field = mmio::Field<InstrMem23, 0, 16>;
  };
  struct InstrMem24 : mmio::Register<InstrMem24, mmio::access::WO, AtomicOps> {
    using InstrMem24Field = mmio::Field<InstrMem24, 0, 16>;
  };
  struct InstrMem25 : mmio::Register<InstrMem25, mmio::access::WO, AtomicOps> {
    using InstrMem25Field = mmio::Field<InstrMem25, 0, 16>;
  };
  struct InstrMem26 : mmio::Register<InstrMem26, mmio::access::WO, AtomicOps> {
    using InstrMem26Field = mmio::Field<InstrMem26, 0, 16>;
  };
  struct InstrMem27 : mmio::Register<InstrMem27, mmio::access::WO, AtomicOps> {
    using InstrMem27Field = mmio::Field<InstrMem27, 0, 16>;
  };
  struct InstrMem28 : mmio::Register<InstrMem28, mmio::access::WO, AtomicOps> {
    using InstrMem28Field = mmio::Field<InstrMem28, 0, 16>;
  };
  struct InstrMem29 : mmio::Register<InstrMem29, mmio::access::WO, AtomicOps> {
    using InstrMem29Field = mmio::Field<InstrMem29, 0, 16>;
  };
  struct InstrMem30 : mmio::Register<InstrMem30, mmio::access::WO, AtomicOps> {
    using InstrMem30Field = mmio::Field<InstrMem30, 0, 16>;
  };
  struct InstrMem31 : mmio::Register<InstrMem31, mmio::access::WO, AtomicOps> {
    using InstrMem31Field = mmio::Field<InstrMem31, 0, 16>;
  };
  struct Sm0Clkdiv : mmio::Register<Sm0Clkdiv, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Sm0Clkdiv, 8, 8>;
    using Int_ = mmio::Field<Sm0Clkdiv, 16, 16>;
  };
  struct Sm0Execctrl : mmio::Register<Sm0Execctrl, mmio::access::RW, AtomicOps> {
    using StatusN = mmio::Field<Sm0Execctrl, 0, 4>;
    using StatusSel = mmio::FlagField<Sm0Execctrl, 4>;
    using WrapBottom = mmio::Field<Sm0Execctrl, 7, 5>;
    using WrapTop = mmio::Field<Sm0Execctrl, 12, 5>;
    using OutSticky = mmio::FlagField<Sm0Execctrl, 17>;
    using InlineOutEn = mmio::FlagField<Sm0Execctrl, 18>;
    using OutEnSel = mmio::Field<Sm0Execctrl, 19, 5>;
    using JmpPin = mmio::Field<Sm0Execctrl, 24, 5>;
    using SidePindir = mmio::FlagField<Sm0Execctrl, 29>;
    using SideEn = mmio::FlagField<Sm0Execctrl, 30>;
    using ExecStalled = mmio::FlagField<Sm0Execctrl, 31>;
  };
  struct Sm0Shiftctrl : mmio::Register<Sm0Shiftctrl, mmio::access::RW, AtomicOps> {
    using Autopush = mmio::FlagField<Sm0Shiftctrl, 16>;
    using Autopull = mmio::FlagField<Sm0Shiftctrl, 17>;
    using InShiftdir = mmio::FlagField<Sm0Shiftctrl, 18>;
    using OutShiftdir = mmio::FlagField<Sm0Shiftctrl, 19>;
    using PushThresh = mmio::Field<Sm0Shiftctrl, 20, 5>;
    using PullThresh = mmio::Field<Sm0Shiftctrl, 25, 5>;
    using FjoinTx = mmio::FlagField<Sm0Shiftctrl, 30>;
    using FjoinRx = mmio::FlagField<Sm0Shiftctrl, 31>;
  };
  struct Sm0Addr : mmio::Register<Sm0Addr, mmio::access::RO, AtomicOps> {
    using Sm0AddrField = mmio::Field<Sm0Addr, 0, 5>;
  };
  struct Sm0Instr : mmio::Register<Sm0Instr, mmio::access::RW, AtomicOps> {
    using Sm0InstrField = mmio::Field<Sm0Instr, 0, 16>;
  };
  struct Sm0Pinctrl : mmio::Register<Sm0Pinctrl, mmio::access::RW, AtomicOps> {
    using OutBase = mmio::Field<Sm0Pinctrl, 0, 5>;
    using SetBase = mmio::Field<Sm0Pinctrl, 5, 5>;
    using SidesetBase = mmio::Field<Sm0Pinctrl, 10, 5>;
    using InBase = mmio::Field<Sm0Pinctrl, 15, 5>;
    using OutCount = mmio::Field<Sm0Pinctrl, 20, 6>;
    using SetCount = mmio::Field<Sm0Pinctrl, 26, 3>;
    using SidesetCount = mmio::Field<Sm0Pinctrl, 29, 3>;
  };
  struct Sm1Clkdiv : mmio::Register<Sm1Clkdiv, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Sm1Clkdiv, 8, 8>;
    using Int_ = mmio::Field<Sm1Clkdiv, 16, 16>;
  };
  struct Sm1Execctrl : mmio::Register<Sm1Execctrl, mmio::access::RW, AtomicOps> {
    using StatusN = mmio::Field<Sm1Execctrl, 0, 4>;
    using StatusSel = mmio::FlagField<Sm1Execctrl, 4>;
    using WrapBottom = mmio::Field<Sm1Execctrl, 7, 5>;
    using WrapTop = mmio::Field<Sm1Execctrl, 12, 5>;
    using OutSticky = mmio::FlagField<Sm1Execctrl, 17>;
    using InlineOutEn = mmio::FlagField<Sm1Execctrl, 18>;
    using OutEnSel = mmio::Field<Sm1Execctrl, 19, 5>;
    using JmpPin = mmio::Field<Sm1Execctrl, 24, 5>;
    using SidePindir = mmio::FlagField<Sm1Execctrl, 29>;
    using SideEn = mmio::FlagField<Sm1Execctrl, 30>;
    using ExecStalled = mmio::FlagField<Sm1Execctrl, 31>;
  };
  struct Sm1Shiftctrl : mmio::Register<Sm1Shiftctrl, mmio::access::RW, AtomicOps> {
    using Autopush = mmio::FlagField<Sm1Shiftctrl, 16>;
    using Autopull = mmio::FlagField<Sm1Shiftctrl, 17>;
    using InShiftdir = mmio::FlagField<Sm1Shiftctrl, 18>;
    using OutShiftdir = mmio::FlagField<Sm1Shiftctrl, 19>;
    using PushThresh = mmio::Field<Sm1Shiftctrl, 20, 5>;
    using PullThresh = mmio::Field<Sm1Shiftctrl, 25, 5>;
    using FjoinTx = mmio::FlagField<Sm1Shiftctrl, 30>;
    using FjoinRx = mmio::FlagField<Sm1Shiftctrl, 31>;
  };
  struct Sm1Addr : mmio::Register<Sm1Addr, mmio::access::RO, AtomicOps> {
    using Sm1AddrField = mmio::Field<Sm1Addr, 0, 5>;
  };
  struct Sm1Instr : mmio::Register<Sm1Instr, mmio::access::RW, AtomicOps> {
    using Sm1InstrField = mmio::Field<Sm1Instr, 0, 16>;
  };
  struct Sm1Pinctrl : mmio::Register<Sm1Pinctrl, mmio::access::RW, AtomicOps> {
    using OutBase = mmio::Field<Sm1Pinctrl, 0, 5>;
    using SetBase = mmio::Field<Sm1Pinctrl, 5, 5>;
    using SidesetBase = mmio::Field<Sm1Pinctrl, 10, 5>;
    using InBase = mmio::Field<Sm1Pinctrl, 15, 5>;
    using OutCount = mmio::Field<Sm1Pinctrl, 20, 6>;
    using SetCount = mmio::Field<Sm1Pinctrl, 26, 3>;
    using SidesetCount = mmio::Field<Sm1Pinctrl, 29, 3>;
  };
  struct Sm2Clkdiv : mmio::Register<Sm2Clkdiv, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Sm2Clkdiv, 8, 8>;
    using Int_ = mmio::Field<Sm2Clkdiv, 16, 16>;
  };
  struct Sm2Execctrl : mmio::Register<Sm2Execctrl, mmio::access::RW, AtomicOps> {
    using StatusN = mmio::Field<Sm2Execctrl, 0, 4>;
    using StatusSel = mmio::FlagField<Sm2Execctrl, 4>;
    using WrapBottom = mmio::Field<Sm2Execctrl, 7, 5>;
    using WrapTop = mmio::Field<Sm2Execctrl, 12, 5>;
    using OutSticky = mmio::FlagField<Sm2Execctrl, 17>;
    using InlineOutEn = mmio::FlagField<Sm2Execctrl, 18>;
    using OutEnSel = mmio::Field<Sm2Execctrl, 19, 5>;
    using JmpPin = mmio::Field<Sm2Execctrl, 24, 5>;
    using SidePindir = mmio::FlagField<Sm2Execctrl, 29>;
    using SideEn = mmio::FlagField<Sm2Execctrl, 30>;
    using ExecStalled = mmio::FlagField<Sm2Execctrl, 31>;
  };
  struct Sm2Shiftctrl : mmio::Register<Sm2Shiftctrl, mmio::access::RW, AtomicOps> {
    using Autopush = mmio::FlagField<Sm2Shiftctrl, 16>;
    using Autopull = mmio::FlagField<Sm2Shiftctrl, 17>;
    using InShiftdir = mmio::FlagField<Sm2Shiftctrl, 18>;
    using OutShiftdir = mmio::FlagField<Sm2Shiftctrl, 19>;
    using PushThresh = mmio::Field<Sm2Shiftctrl, 20, 5>;
    using PullThresh = mmio::Field<Sm2Shiftctrl, 25, 5>;
    using FjoinTx = mmio::FlagField<Sm2Shiftctrl, 30>;
    using FjoinRx = mmio::FlagField<Sm2Shiftctrl, 31>;
  };
  struct Sm2Addr : mmio::Register<Sm2Addr, mmio::access::RO, AtomicOps> {
    using Sm2AddrField = mmio::Field<Sm2Addr, 0, 5>;
  };
  struct Sm2Instr : mmio::Register<Sm2Instr, mmio::access::RW, AtomicOps> {
    using Sm2InstrField = mmio::Field<Sm2Instr, 0, 16>;
  };
  struct Sm2Pinctrl : mmio::Register<Sm2Pinctrl, mmio::access::RW, AtomicOps> {
    using OutBase = mmio::Field<Sm2Pinctrl, 0, 5>;
    using SetBase = mmio::Field<Sm2Pinctrl, 5, 5>;
    using SidesetBase = mmio::Field<Sm2Pinctrl, 10, 5>;
    using InBase = mmio::Field<Sm2Pinctrl, 15, 5>;
    using OutCount = mmio::Field<Sm2Pinctrl, 20, 6>;
    using SetCount = mmio::Field<Sm2Pinctrl, 26, 3>;
    using SidesetCount = mmio::Field<Sm2Pinctrl, 29, 3>;
  };
  struct Sm3Clkdiv : mmio::Register<Sm3Clkdiv, mmio::access::RW, AtomicOps> {
    using Frac = mmio::Field<Sm3Clkdiv, 8, 8>;
    using Int_ = mmio::Field<Sm3Clkdiv, 16, 16>;
  };
  struct Sm3Execctrl : mmio::Register<Sm3Execctrl, mmio::access::RW, AtomicOps> {
    using StatusN = mmio::Field<Sm3Execctrl, 0, 4>;
    using StatusSel = mmio::FlagField<Sm3Execctrl, 4>;
    using WrapBottom = mmio::Field<Sm3Execctrl, 7, 5>;
    using WrapTop = mmio::Field<Sm3Execctrl, 12, 5>;
    using OutSticky = mmio::FlagField<Sm3Execctrl, 17>;
    using InlineOutEn = mmio::FlagField<Sm3Execctrl, 18>;
    using OutEnSel = mmio::Field<Sm3Execctrl, 19, 5>;
    using JmpPin = mmio::Field<Sm3Execctrl, 24, 5>;
    using SidePindir = mmio::FlagField<Sm3Execctrl, 29>;
    using SideEn = mmio::FlagField<Sm3Execctrl, 30>;
    using ExecStalled = mmio::FlagField<Sm3Execctrl, 31>;
  };
  struct Sm3Shiftctrl : mmio::Register<Sm3Shiftctrl, mmio::access::RW, AtomicOps> {
    using Autopush = mmio::FlagField<Sm3Shiftctrl, 16>;
    using Autopull = mmio::FlagField<Sm3Shiftctrl, 17>;
    using InShiftdir = mmio::FlagField<Sm3Shiftctrl, 18>;
    using OutShiftdir = mmio::FlagField<Sm3Shiftctrl, 19>;
    using PushThresh = mmio::Field<Sm3Shiftctrl, 20, 5>;
    using PullThresh = mmio::Field<Sm3Shiftctrl, 25, 5>;
    using FjoinTx = mmio::FlagField<Sm3Shiftctrl, 30>;
    using FjoinRx = mmio::FlagField<Sm3Shiftctrl, 31>;
  };
  struct Sm3Addr : mmio::Register<Sm3Addr, mmio::access::RO, AtomicOps> {
    using Sm3AddrField = mmio::Field<Sm3Addr, 0, 5>;
  };
  struct Sm3Instr : mmio::Register<Sm3Instr, mmio::access::RW, AtomicOps> {
    using Sm3InstrField = mmio::Field<Sm3Instr, 0, 16>;
  };
  struct Sm3Pinctrl : mmio::Register<Sm3Pinctrl, mmio::access::RW, AtomicOps> {
    using OutBase = mmio::Field<Sm3Pinctrl, 0, 5>;
    using SetBase = mmio::Field<Sm3Pinctrl, 5, 5>;
    using SidesetBase = mmio::Field<Sm3Pinctrl, 10, 5>;
    using InBase = mmio::Field<Sm3Pinctrl, 15, 5>;
    using OutCount = mmio::Field<Sm3Pinctrl, 20, 6>;
    using SetCount = mmio::Field<Sm3Pinctrl, 26, 3>;
    using SidesetCount = mmio::Field<Sm3Pinctrl, 29, 3>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RO, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Intr, 0>;
    using Sm1Rxnempty = mmio::FlagField<Intr, 1>;
    using Sm2Rxnempty = mmio::FlagField<Intr, 2>;
    using Sm3Rxnempty = mmio::FlagField<Intr, 3>;
    using Sm0Txnfull = mmio::FlagField<Intr, 4>;
    using Sm1Txnfull = mmio::FlagField<Intr, 5>;
    using Sm2Txnfull = mmio::FlagField<Intr, 6>;
    using Sm3Txnfull = mmio::FlagField<Intr, 7>;
    using Sm0 = mmio::FlagField<Intr, 8>;
    using Sm1 = mmio::FlagField<Intr, 9>;
    using Sm2 = mmio::FlagField<Intr, 10>;
    using Sm3 = mmio::FlagField<Intr, 11>;
  };
  struct Irq0Inte : mmio::Register<Irq0Inte, mmio::access::RW, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Irq0Inte, 0>;
    using Sm1Rxnempty = mmio::FlagField<Irq0Inte, 1>;
    using Sm2Rxnempty = mmio::FlagField<Irq0Inte, 2>;
    using Sm3Rxnempty = mmio::FlagField<Irq0Inte, 3>;
    using Sm0Txnfull = mmio::FlagField<Irq0Inte, 4>;
    using Sm1Txnfull = mmio::FlagField<Irq0Inte, 5>;
    using Sm2Txnfull = mmio::FlagField<Irq0Inte, 6>;
    using Sm3Txnfull = mmio::FlagField<Irq0Inte, 7>;
    using Sm0 = mmio::FlagField<Irq0Inte, 8>;
    using Sm1 = mmio::FlagField<Irq0Inte, 9>;
    using Sm2 = mmio::FlagField<Irq0Inte, 10>;
    using Sm3 = mmio::FlagField<Irq0Inte, 11>;
  };
  struct Irq0Intf : mmio::Register<Irq0Intf, mmio::access::RW, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Irq0Intf, 0>;
    using Sm1Rxnempty = mmio::FlagField<Irq0Intf, 1>;
    using Sm2Rxnempty = mmio::FlagField<Irq0Intf, 2>;
    using Sm3Rxnempty = mmio::FlagField<Irq0Intf, 3>;
    using Sm0Txnfull = mmio::FlagField<Irq0Intf, 4>;
    using Sm1Txnfull = mmio::FlagField<Irq0Intf, 5>;
    using Sm2Txnfull = mmio::FlagField<Irq0Intf, 6>;
    using Sm3Txnfull = mmio::FlagField<Irq0Intf, 7>;
    using Sm0 = mmio::FlagField<Irq0Intf, 8>;
    using Sm1 = mmio::FlagField<Irq0Intf, 9>;
    using Sm2 = mmio::FlagField<Irq0Intf, 10>;
    using Sm3 = mmio::FlagField<Irq0Intf, 11>;
  };
  struct Irq0Ints : mmio::Register<Irq0Ints, mmio::access::RO, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Irq0Ints, 0>;
    using Sm1Rxnempty = mmio::FlagField<Irq0Ints, 1>;
    using Sm2Rxnempty = mmio::FlagField<Irq0Ints, 2>;
    using Sm3Rxnempty = mmio::FlagField<Irq0Ints, 3>;
    using Sm0Txnfull = mmio::FlagField<Irq0Ints, 4>;
    using Sm1Txnfull = mmio::FlagField<Irq0Ints, 5>;
    using Sm2Txnfull = mmio::FlagField<Irq0Ints, 6>;
    using Sm3Txnfull = mmio::FlagField<Irq0Ints, 7>;
    using Sm0 = mmio::FlagField<Irq0Ints, 8>;
    using Sm1 = mmio::FlagField<Irq0Ints, 9>;
    using Sm2 = mmio::FlagField<Irq0Ints, 10>;
    using Sm3 = mmio::FlagField<Irq0Ints, 11>;
  };
  struct Irq1Inte : mmio::Register<Irq1Inte, mmio::access::RW, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Irq1Inte, 0>;
    using Sm1Rxnempty = mmio::FlagField<Irq1Inte, 1>;
    using Sm2Rxnempty = mmio::FlagField<Irq1Inte, 2>;
    using Sm3Rxnempty = mmio::FlagField<Irq1Inte, 3>;
    using Sm0Txnfull = mmio::FlagField<Irq1Inte, 4>;
    using Sm1Txnfull = mmio::FlagField<Irq1Inte, 5>;
    using Sm2Txnfull = mmio::FlagField<Irq1Inte, 6>;
    using Sm3Txnfull = mmio::FlagField<Irq1Inte, 7>;
    using Sm0 = mmio::FlagField<Irq1Inte, 8>;
    using Sm1 = mmio::FlagField<Irq1Inte, 9>;
    using Sm2 = mmio::FlagField<Irq1Inte, 10>;
    using Sm3 = mmio::FlagField<Irq1Inte, 11>;
  };
  struct Irq1Intf : mmio::Register<Irq1Intf, mmio::access::RW, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Irq1Intf, 0>;
    using Sm1Rxnempty = mmio::FlagField<Irq1Intf, 1>;
    using Sm2Rxnempty = mmio::FlagField<Irq1Intf, 2>;
    using Sm3Rxnempty = mmio::FlagField<Irq1Intf, 3>;
    using Sm0Txnfull = mmio::FlagField<Irq1Intf, 4>;
    using Sm1Txnfull = mmio::FlagField<Irq1Intf, 5>;
    using Sm2Txnfull = mmio::FlagField<Irq1Intf, 6>;
    using Sm3Txnfull = mmio::FlagField<Irq1Intf, 7>;
    using Sm0 = mmio::FlagField<Irq1Intf, 8>;
    using Sm1 = mmio::FlagField<Irq1Intf, 9>;
    using Sm2 = mmio::FlagField<Irq1Intf, 10>;
    using Sm3 = mmio::FlagField<Irq1Intf, 11>;
  };
  struct Irq1Ints : mmio::Register<Irq1Ints, mmio::access::RO, AtomicOps> {
    using Sm0Rxnempty = mmio::FlagField<Irq1Ints, 0>;
    using Sm1Rxnempty = mmio::FlagField<Irq1Ints, 1>;
    using Sm2Rxnempty = mmio::FlagField<Irq1Ints, 2>;
    using Sm3Rxnempty = mmio::FlagField<Irq1Ints, 3>;
    using Sm0Txnfull = mmio::FlagField<Irq1Ints, 4>;
    using Sm1Txnfull = mmio::FlagField<Irq1Ints, 5>;
    using Sm2Txnfull = mmio::FlagField<Irq1Ints, 6>;
    using Sm3Txnfull = mmio::FlagField<Irq1Ints, 7>;
    using Sm0 = mmio::FlagField<Irq1Ints, 8>;
    using Sm1 = mmio::FlagField<Irq1Ints, 9>;
    using Sm2 = mmio::FlagField<Irq1Ints, 10>;
    using Sm3 = mmio::FlagField<Irq1Ints, 11>;
  };

  Ctrl ctrl;  // 0x0000
  Fstat fstat;  // 0x0004
  Fdebug fdebug;  // 0x0008
  Flevel flevel;  // 0x000c
  Txf0 txf0;  // 0x0010
  Txf1 txf1;  // 0x0014
  Txf2 txf2;  // 0x0018
  Txf3 txf3;  // 0x001c
  Rxf0 rxf0;  // 0x0020
  Rxf1 rxf1;  // 0x0024
  Rxf2 rxf2;  // 0x0028
  Rxf3 rxf3;  // 0x002c
  Irq irq;  // 0x0030
  IrqForce irq_force;  // 0x0034
  InputSyncBypass input_sync_bypass;  // 0x0038
  DbgPadout dbg_padout;  // 0x003c
  DbgPadoe dbg_padoe;  // 0x0040
  DbgCfginfo dbg_cfginfo;  // 0x0044
  InstrMem0 instr_mem0;  // 0x0048
  InstrMem1 instr_mem1;  // 0x004c
  InstrMem2 instr_mem2;  // 0x0050
  InstrMem3 instr_mem3;  // 0x0054
  InstrMem4 instr_mem4;  // 0x0058
  InstrMem5 instr_mem5;  // 0x005c
  InstrMem6 instr_mem6;  // 0x0060
  InstrMem7 instr_mem7;  // 0x0064
  InstrMem8 instr_mem8;  // 0x0068
  InstrMem9 instr_mem9;  // 0x006c
  InstrMem10 instr_mem10;  // 0x0070
  InstrMem11 instr_mem11;  // 0x0074
  InstrMem12 instr_mem12;  // 0x0078
  InstrMem13 instr_mem13;  // 0x007c
  InstrMem14 instr_mem14;  // 0x0080
  InstrMem15 instr_mem15;  // 0x0084
  InstrMem16 instr_mem16;  // 0x0088
  InstrMem17 instr_mem17;  // 0x008c
  InstrMem18 instr_mem18;  // 0x0090
  InstrMem19 instr_mem19;  // 0x0094
  InstrMem20 instr_mem20;  // 0x0098
  InstrMem21 instr_mem21;  // 0x009c
  InstrMem22 instr_mem22;  // 0x00a0
  InstrMem23 instr_mem23;  // 0x00a4
  InstrMem24 instr_mem24;  // 0x00a8
  InstrMem25 instr_mem25;  // 0x00ac
  InstrMem26 instr_mem26;  // 0x00b0
  InstrMem27 instr_mem27;  // 0x00b4
  InstrMem28 instr_mem28;  // 0x00b8
  InstrMem29 instr_mem29;  // 0x00bc
  InstrMem30 instr_mem30;  // 0x00c0
  InstrMem31 instr_mem31;  // 0x00c4
  Sm0Clkdiv sm0_clkdiv;  // 0x00c8
  Sm0Execctrl sm0_execctrl;  // 0x00cc
  Sm0Shiftctrl sm0_shiftctrl;  // 0x00d0
  Sm0Addr sm0_addr;  // 0x00d4
  Sm0Instr sm0_instr;  // 0x00d8
  Sm0Pinctrl sm0_pinctrl;  // 0x00dc
  Sm1Clkdiv sm1_clkdiv;  // 0x00e0
  Sm1Execctrl sm1_execctrl;  // 0x00e4
  Sm1Shiftctrl sm1_shiftctrl;  // 0x00e8
  Sm1Addr sm1_addr;  // 0x00ec
  Sm1Instr sm1_instr;  // 0x00f0
  Sm1Pinctrl sm1_pinctrl;  // 0x00f4
  Sm2Clkdiv sm2_clkdiv;  // 0x00f8
  Sm2Execctrl sm2_execctrl;  // 0x00fc
  Sm2Shiftctrl sm2_shiftctrl;  // 0x0100
  Sm2Addr sm2_addr;  // 0x0104
  Sm2Instr sm2_instr;  // 0x0108
  Sm2Pinctrl sm2_pinctrl;  // 0x010c
  Sm3Clkdiv sm3_clkdiv;  // 0x0110
  Sm3Execctrl sm3_execctrl;  // 0x0114
  Sm3Shiftctrl sm3_shiftctrl;  // 0x0118
  Sm3Addr sm3_addr;  // 0x011c
  Sm3Instr sm3_instr;  // 0x0120
  Sm3Pinctrl sm3_pinctrl;  // 0x0124
  Intr intr;  // 0x0128
  Irq0Inte irq0_inte;  // 0x012c
  Irq0Intf irq0_intf;  // 0x0130
  Irq0Ints irq0_ints;  // 0x0134
  Irq1Inte irq1_inte;  // 0x0138
  Irq1Intf irq1_intf;  // 0x013c
  Irq1Ints irq1_ints;  // 0x0140
};

inline constexpr std::uintptr_t kPio0Base = 0x50200000u;
inline constexpr std::uintptr_t kPio1Base = 0x50300000u;

template <unsigned Index>
inline Pio<mmio::Rp2040AtomicOps>& pio() noexcept {
  static_assert(Index < 2u, "Invalid Pio instance index");
  if constexpr (Index == 0u) {
    return addr::mmio_at<Pio<mmio::Rp2040AtomicOps>, kPio0Base>();
  } else if constexpr (Index == 1u) {
    return addr::mmio_at<Pio<mmio::Rp2040AtomicOps>, kPio1Base>();
  }
}

using HwPio = Pio<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPio>);
static_assert(sizeof(HwPio) == 0x0144);
static_assert(offsetof(HwPio, ctrl) == 0x0000);
static_assert(offsetof(HwPio, fstat) == 0x0004);
static_assert(offsetof(HwPio, fdebug) == 0x0008);
static_assert(offsetof(HwPio, flevel) == 0x000c);
static_assert(offsetof(HwPio, txf0) == 0x0010);
static_assert(offsetof(HwPio, txf1) == 0x0014);
static_assert(offsetof(HwPio, txf2) == 0x0018);
static_assert(offsetof(HwPio, txf3) == 0x001c);
static_assert(offsetof(HwPio, rxf0) == 0x0020);
static_assert(offsetof(HwPio, rxf1) == 0x0024);
static_assert(offsetof(HwPio, rxf2) == 0x0028);
static_assert(offsetof(HwPio, rxf3) == 0x002c);
static_assert(offsetof(HwPio, irq) == 0x0030);
static_assert(offsetof(HwPio, irq_force) == 0x0034);
static_assert(offsetof(HwPio, input_sync_bypass) == 0x0038);
static_assert(offsetof(HwPio, dbg_padout) == 0x003c);
static_assert(offsetof(HwPio, dbg_padoe) == 0x0040);
static_assert(offsetof(HwPio, dbg_cfginfo) == 0x0044);
static_assert(offsetof(HwPio, instr_mem0) == 0x0048);
static_assert(offsetof(HwPio, instr_mem1) == 0x004c);
static_assert(offsetof(HwPio, instr_mem2) == 0x0050);
static_assert(offsetof(HwPio, instr_mem3) == 0x0054);
static_assert(offsetof(HwPio, instr_mem4) == 0x0058);
static_assert(offsetof(HwPio, instr_mem5) == 0x005c);
static_assert(offsetof(HwPio, instr_mem6) == 0x0060);
static_assert(offsetof(HwPio, instr_mem7) == 0x0064);
static_assert(offsetof(HwPio, instr_mem8) == 0x0068);
static_assert(offsetof(HwPio, instr_mem9) == 0x006c);
static_assert(offsetof(HwPio, instr_mem10) == 0x0070);
static_assert(offsetof(HwPio, instr_mem11) == 0x0074);
static_assert(offsetof(HwPio, instr_mem12) == 0x0078);
static_assert(offsetof(HwPio, instr_mem13) == 0x007c);
static_assert(offsetof(HwPio, instr_mem14) == 0x0080);
static_assert(offsetof(HwPio, instr_mem15) == 0x0084);
static_assert(offsetof(HwPio, instr_mem16) == 0x0088);
static_assert(offsetof(HwPio, instr_mem17) == 0x008c);
static_assert(offsetof(HwPio, instr_mem18) == 0x0090);
static_assert(offsetof(HwPio, instr_mem19) == 0x0094);
static_assert(offsetof(HwPio, instr_mem20) == 0x0098);
static_assert(offsetof(HwPio, instr_mem21) == 0x009c);
static_assert(offsetof(HwPio, instr_mem22) == 0x00a0);
static_assert(offsetof(HwPio, instr_mem23) == 0x00a4);
static_assert(offsetof(HwPio, instr_mem24) == 0x00a8);
static_assert(offsetof(HwPio, instr_mem25) == 0x00ac);
static_assert(offsetof(HwPio, instr_mem26) == 0x00b0);
static_assert(offsetof(HwPio, instr_mem27) == 0x00b4);
static_assert(offsetof(HwPio, instr_mem28) == 0x00b8);
static_assert(offsetof(HwPio, instr_mem29) == 0x00bc);
static_assert(offsetof(HwPio, instr_mem30) == 0x00c0);
static_assert(offsetof(HwPio, instr_mem31) == 0x00c4);
static_assert(offsetof(HwPio, sm0_clkdiv) == 0x00c8);
static_assert(offsetof(HwPio, sm0_execctrl) == 0x00cc);
static_assert(offsetof(HwPio, sm0_shiftctrl) == 0x00d0);
static_assert(offsetof(HwPio, sm0_addr) == 0x00d4);
static_assert(offsetof(HwPio, sm0_instr) == 0x00d8);
static_assert(offsetof(HwPio, sm0_pinctrl) == 0x00dc);
static_assert(offsetof(HwPio, sm1_clkdiv) == 0x00e0);
static_assert(offsetof(HwPio, sm1_execctrl) == 0x00e4);
static_assert(offsetof(HwPio, sm1_shiftctrl) == 0x00e8);
static_assert(offsetof(HwPio, sm1_addr) == 0x00ec);
static_assert(offsetof(HwPio, sm1_instr) == 0x00f0);
static_assert(offsetof(HwPio, sm1_pinctrl) == 0x00f4);
static_assert(offsetof(HwPio, sm2_clkdiv) == 0x00f8);
static_assert(offsetof(HwPio, sm2_execctrl) == 0x00fc);
static_assert(offsetof(HwPio, sm2_shiftctrl) == 0x0100);
static_assert(offsetof(HwPio, sm2_addr) == 0x0104);
static_assert(offsetof(HwPio, sm2_instr) == 0x0108);
static_assert(offsetof(HwPio, sm2_pinctrl) == 0x010c);
static_assert(offsetof(HwPio, sm3_clkdiv) == 0x0110);
static_assert(offsetof(HwPio, sm3_execctrl) == 0x0114);
static_assert(offsetof(HwPio, sm3_shiftctrl) == 0x0118);
static_assert(offsetof(HwPio, sm3_addr) == 0x011c);
static_assert(offsetof(HwPio, sm3_instr) == 0x0120);
static_assert(offsetof(HwPio, sm3_pinctrl) == 0x0124);
static_assert(offsetof(HwPio, intr) == 0x0128);
static_assert(offsetof(HwPio, irq0_inte) == 0x012c);
static_assert(offsetof(HwPio, irq0_intf) == 0x0130);
static_assert(offsetof(HwPio, irq0_ints) == 0x0134);
static_assert(offsetof(HwPio, irq1_inte) == 0x0138);
static_assert(offsetof(HwPio, irq1_intf) == 0x013c);
static_assert(offsetof(HwPio, irq1_ints) == 0x0140);

}  // namespace rp2040::regs::svd

#endif
