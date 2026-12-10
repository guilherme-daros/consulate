#ifndef CONSULATE_RP2040_REGS_SVD_XIPCTRL_HPP
#define CONSULATE_RP2040_REGS_SVD_XIPCTRL_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: XIP_CTRL (QSPI flash execute-in-place block)

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct XipCtrl {
  struct Ctrl : mmio::Register<Ctrl, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ctrl, 0>;
    using ErrBadwrite = mmio::FlagField<Ctrl, 1>;
    using PowerDown = mmio::FlagField<Ctrl, 3>;
  };
  struct Flush : mmio::Register<Flush, mmio::access::RW1C, AtomicOps> {
    using FlushField = mmio::FlagField<Flush, 0>;
  };
  struct Stat : mmio::Register<Stat, mmio::access::RO, AtomicOps> {
    using FlushReady = mmio::FlagField<Stat, 0>;
    using FifoEmpty = mmio::FlagField<Stat, 1>;
    using FifoFull = mmio::FlagField<Stat, 2>;
  };
  struct CtrHit : mmio::Register<CtrHit, mmio::access::RW1C, AtomicOps> {
    using CtrHitField = mmio::Field<CtrHit, 0, 32>;
  };
  struct CtrAcc : mmio::Register<CtrAcc, mmio::access::RW1C, AtomicOps> {
    using CtrAccField = mmio::Field<CtrAcc, 0, 32>;
  };
  struct StreamAddr : mmio::Register<StreamAddr, mmio::access::RW, AtomicOps> {
    using StreamAddrField = mmio::Field<StreamAddr, 2, 30>;
  };
  struct StreamCtr : mmio::Register<StreamCtr, mmio::access::RW, AtomicOps> {
    using StreamCtrField = mmio::Field<StreamCtr, 0, 22>;
  };
  struct StreamFifo : mmio::Register<StreamFifo, mmio::access::RO, AtomicOps> {
    using StreamFifoField = mmio::Field<StreamFifo, 0, 32>;
  };

  Ctrl ctrl;  // 0x0000
  Flush flush;  // 0x0004
  Stat stat;  // 0x0008
  CtrHit ctr_hit;  // 0x000c
  CtrAcc ctr_acc;  // 0x0010
  StreamAddr stream_addr;  // 0x0014
  StreamCtr stream_ctr;  // 0x0018
  StreamFifo stream_fifo;  // 0x001c
};

inline constexpr std::uintptr_t kXipCtrlBase = 0x14000000u;
inline XipCtrl<mmio::Rp2040AtomicOps>& xipctrl() noexcept {
  return addr::mmio_at<XipCtrl<mmio::Rp2040AtomicOps>, kXipCtrlBase>();
}

using HwXipCtrl = XipCtrl<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwXipCtrl>);
static_assert(sizeof(HwXipCtrl) == 0x0020);
static_assert(offsetof(HwXipCtrl, ctrl) == 0x0000);
static_assert(offsetof(HwXipCtrl, flush) == 0x0004);
static_assert(offsetof(HwXipCtrl, stat) == 0x0008);
static_assert(offsetof(HwXipCtrl, ctr_hit) == 0x000c);
static_assert(offsetof(HwXipCtrl, ctr_acc) == 0x0010);
static_assert(offsetof(HwXipCtrl, stream_addr) == 0x0014);
static_assert(offsetof(HwXipCtrl, stream_ctr) == 0x0018);
static_assert(offsetof(HwXipCtrl, stream_fifo) == 0x001c);

}  // namespace rp2040::regs::svd

#endif
