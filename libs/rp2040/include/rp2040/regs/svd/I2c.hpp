#ifndef CONSULATE_RP2040_REGS_SVD_I2C_HPP
#define CONSULATE_RP2040_REGS_SVD_I2C_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/AtomicOps.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: I2C0 (DW_apb_i2c address block List of configuration constants for the Synopsys I2C hardware (you may see
// references to these in I2C register header; these are *fixed* values, set at hardware design time):
// IC_ULTRA_FAST_MODE ................ 0x0 IC_UFM_TBUF_CNT_DEFAULT ........... 0x8 IC_UFM_SCL_LOW_COUNT ..............
// 0x0008 IC_UFM_SCL_HIGH_COUNT ............. 0x0006 IC_TX_TL .......................... 0x0 IC_TX_CMD_BLOCK
// ................... 0x1 IC_HAS_DMA ........................ 0x1 IC_HAS_ASYNC_FIFO ................. 0x0 IC_SMBUS_ARP
// ...................... 0x0 IC_FIRST_DATA_BYTE_STATUS ......... 0x1 IC_INTR_IO ........................ 0x1
// IC_MASTER_MODE .................... 0x1 IC_DEFAULT_ACK_GENERAL_CALL ....... 0x1 IC_INTR_POL .......................
// 0x1 IC_OPTIONAL_SAR ................... 0x0 IC_DEFAULT_TAR_SLAVE_ADDR ......... 0x055 IC_DEFAULT_SLAVE_ADDR
// ............. 0x055 IC_DEFAULT_HS_SPKLEN .............. 0x1 IC_FS_SCL_HIGH_COUNT .............. 0x0006
// IC_HS_SCL_LOW_COUNT ............... 0x0008 IC_DEVICE_ID_VALUE ................ 0x0 IC_10BITADDR_MASTER
// ............... 0x0 IC_CLK_FREQ_OPTIMIZATION .......... 0x0 IC_DEFAULT_FS_SPKLEN .............. 0x7
// IC_ADD_ENCODED_PARAMS ............. 0x0 IC_DEFAULT_SDA_HOLD ............... 0x000001 IC_DEFAULT_SDA_SETUP
// .............. 0x64 IC_AVOID_RX_FIFO_FLUSH_ON_TX_ABRT . 0x0 IC_CLOCK_PERIOD ................... 100
// IC_EMPTYFIFO_HOLD_MASTER_EN ....... 1 IC_RESTART_EN ..................... 0x1 IC_TX_CMD_BLOCK_DEFAULT ........... 0x0
// IC_BUS_CLEAR_FEATURE .............. 0x0 IC_CAP_LOADING .................... 100 IC_FS_SCL_LOW_COUNT ...............
// 0x000d APB_DATA_WIDTH .................... 32 IC_SDA_STUCK_TIMEOUT_DEFAULT ...... 0xffffffff IC_SLV_DATA_NACK_ONLY
// ............. 0x1 IC_10BITADDR_SLAVE ................ 0x0 IC_CLK_TYPE ....................... 0x0 IC_SMBUS_UDID_MSB
// ................. 0x0 IC_SMBUS_SUSPEND_ALERT ............ 0x0 IC_HS_SCL_HIGH_COUNT .............. 0x0006
// IC_SLV_RESTART_DET_EN ............. 0x1 IC_SMBUS .......................... 0x0 IC_OPTIONAL_SAR_DEFAULT ...........
// 0x0 IC_PERSISTANT_SLV_ADDR_DEFAULT .... 0x0 IC_USE_COUNTS ..................... 0x0 IC_RX_BUFFER_DEPTH
// ................ 16 IC_SCL_STUCK_TIMEOUT_DEFAULT ...... 0xffffffff IC_RX_FULL_HLD_BUS_EN ............. 0x1
// IC_SLAVE_DISABLE .................. 0x1 IC_RX_TL .......................... 0x0 IC_DEVICE_ID ......................
// 0x0 IC_HC_COUNT_VALUES ................ 0x0 I2C_DYNAMIC_TAR_UPDATE ............ 0 IC_SMBUS_CLK_LOW_MEXT_DEFAULT .....
// 0xffffffff IC_SMBUS_CLK_LOW_SEXT_DEFAULT ..... 0xffffffff IC_HS_MASTER_CODE ................. 0x1
// IC_SMBUS_RST_IDLE_CNT_DEFAULT ..... 0xffff IC_SMBUS_UDID_LSB_DEFAULT ......... 0xffffffff IC_SS_SCL_HIGH_COUNT
// .............. 0x0028 IC_SS_SCL_LOW_COUNT ............... 0x002f IC_MAX_SPEED_MODE ................. 0x2
// IC_STAT_FOR_CLK_STRETCH ........... 0x0 IC_STOP_DET_IF_MASTER_ACTIVE ...... 0x0 IC_DEFAULT_UFM_SPKLEN .............
// 0x1 IC_TX_BUFFER_DEPTH ................ 16)

namespace rp2040::regs::svd {

enum class I2cIcConSpeed : std::uint32_t {
  Standard = 0x1u,
  Fast = 0x2u,
  High = 0x3u,
};

template <typename AtomicOps = rp2040::HwAtomicOps>
struct I2c {
  struct IcCon : mmio::Register<IcCon, mmio::access::RW, AtomicOps> {
    using MasterMode = mmio::FlagField<IcCon, 0>;
    using Speed = mmio::EnumField<IcCon, 1, 2, I2cIcConSpeed>;
    using Ic10bitaddrSlave = mmio::FlagField<IcCon, 3>;
    using Ic10bitaddrMaster = mmio::FlagField<IcCon, 4>;
    using IcRestartEn = mmio::FlagField<IcCon, 5>;
    using IcSlaveDisable = mmio::FlagField<IcCon, 6>;
    using StopDetIfaddressed = mmio::FlagField<IcCon, 7>;
    using TxEmptyCtrl = mmio::FlagField<IcCon, 8>;
    using RxFifoFullHldCtrl = mmio::FlagField<IcCon, 9>;
    using StopDetIfMasterActive = mmio::FlagField<IcCon, 10>;
  };
  struct IcTar : mmio::Register<IcTar, mmio::access::RW, AtomicOps> {
    using IcTarField = mmio::Field<IcTar, 0, 10>;
    using GcOrStart = mmio::FlagField<IcTar, 10>;
    using Special = mmio::FlagField<IcTar, 11>;
  };
  struct IcSar : mmio::Register<IcSar, mmio::access::RW, AtomicOps> {
    using IcSarField = mmio::Field<IcSar, 0, 10>;
  };
  struct IcDataCmd : mmio::Register<IcDataCmd, mmio::access::Fifo, AtomicOps> {
    using Dat = mmio::Field<IcDataCmd, 0, 8>;
    using Cmd = mmio::FlagField<IcDataCmd, 8>;
    using Stop = mmio::FlagField<IcDataCmd, 9>;
    using Restart = mmio::FlagField<IcDataCmd, 10>;
    using FirstDataByte = mmio::FlagField<IcDataCmd, 11>;
  };
  struct IcSsSclHcnt : mmio::Register<IcSsSclHcnt, mmio::access::RW, AtomicOps> {
    using IcSsSclHcntField = mmio::Field<IcSsSclHcnt, 0, 16>;
  };
  struct IcSsSclLcnt : mmio::Register<IcSsSclLcnt, mmio::access::RW, AtomicOps> {
    using IcSsSclLcntField = mmio::Field<IcSsSclLcnt, 0, 16>;
  };
  struct IcFsSclHcnt : mmio::Register<IcFsSclHcnt, mmio::access::RW, AtomicOps> {
    using IcFsSclHcntField = mmio::Field<IcFsSclHcnt, 0, 16>;
  };
  struct IcFsSclLcnt : mmio::Register<IcFsSclLcnt, mmio::access::RW, AtomicOps> {
    using IcFsSclLcntField = mmio::Field<IcFsSclLcnt, 0, 16>;
  };
  struct IcIntrStat : mmio::Register<IcIntrStat, mmio::access::RO, AtomicOps> {
    using RRxUnder = mmio::FlagField<IcIntrStat, 0>;
    using RRxOver = mmio::FlagField<IcIntrStat, 1>;
    using RRxFull = mmio::FlagField<IcIntrStat, 2>;
    using RTxOver = mmio::FlagField<IcIntrStat, 3>;
    using RTxEmpty = mmio::FlagField<IcIntrStat, 4>;
    using RRdReq = mmio::FlagField<IcIntrStat, 5>;
    using RTxAbrt = mmio::FlagField<IcIntrStat, 6>;
    using RRxDone = mmio::FlagField<IcIntrStat, 7>;
    using RActivity = mmio::FlagField<IcIntrStat, 8>;
    using RStopDet = mmio::FlagField<IcIntrStat, 9>;
    using RStartDet = mmio::FlagField<IcIntrStat, 10>;
    using RGenCall = mmio::FlagField<IcIntrStat, 11>;
    using RRestartDet = mmio::FlagField<IcIntrStat, 12>;
  };
  struct IcIntrMask : mmio::Register<IcIntrMask, mmio::access::RW, AtomicOps> {
    using MRxUnder = mmio::FlagField<IcIntrMask, 0>;
    using MRxOver = mmio::FlagField<IcIntrMask, 1>;
    using MRxFull = mmio::FlagField<IcIntrMask, 2>;
    using MTxOver = mmio::FlagField<IcIntrMask, 3>;
    using MTxEmpty = mmio::FlagField<IcIntrMask, 4>;
    using MRdReq = mmio::FlagField<IcIntrMask, 5>;
    using MTxAbrt = mmio::FlagField<IcIntrMask, 6>;
    using MRxDone = mmio::FlagField<IcIntrMask, 7>;
    using MActivity = mmio::FlagField<IcIntrMask, 8>;
    using MStopDet = mmio::FlagField<IcIntrMask, 9>;
    using MStartDet = mmio::FlagField<IcIntrMask, 10>;
    using MGenCall = mmio::FlagField<IcIntrMask, 11>;
    using MRestartDet = mmio::FlagField<IcIntrMask, 12>;
  };
  struct IcRawIntrStat : mmio::Register<IcRawIntrStat, mmio::access::RO, AtomicOps> {
    using RxUnder = mmio::FlagField<IcRawIntrStat, 0>;
    using RxOver = mmio::FlagField<IcRawIntrStat, 1>;
    using RxFull = mmio::FlagField<IcRawIntrStat, 2>;
    using TxOver = mmio::FlagField<IcRawIntrStat, 3>;
    using TxEmpty = mmio::FlagField<IcRawIntrStat, 4>;
    using RdReq = mmio::FlagField<IcRawIntrStat, 5>;
    using TxAbrt = mmio::FlagField<IcRawIntrStat, 6>;
    using RxDone = mmio::FlagField<IcRawIntrStat, 7>;
    using Activity = mmio::FlagField<IcRawIntrStat, 8>;
    using StopDet = mmio::FlagField<IcRawIntrStat, 9>;
    using StartDet = mmio::FlagField<IcRawIntrStat, 10>;
    using GenCall = mmio::FlagField<IcRawIntrStat, 11>;
    using RestartDet = mmio::FlagField<IcRawIntrStat, 12>;
  };
  struct IcRxTl : mmio::Register<IcRxTl, mmio::access::RW, AtomicOps> {
    using RxTl = mmio::Field<IcRxTl, 0, 8>;
  };
  struct IcTxTl : mmio::Register<IcTxTl, mmio::access::RW, AtomicOps> {
    using TxTl = mmio::Field<IcTxTl, 0, 8>;
  };
  struct IcClrIntr : mmio::Register<IcClrIntr, mmio::access::RO, AtomicOps> {
    using ClrIntr = mmio::FlagField<IcClrIntr, 0>;
  };
  struct IcClrRxUnder : mmio::Register<IcClrRxUnder, mmio::access::RO, AtomicOps> {
    using ClrRxUnder = mmio::FlagField<IcClrRxUnder, 0>;
  };
  struct IcClrRxOver : mmio::Register<IcClrRxOver, mmio::access::RO, AtomicOps> {
    using ClrRxOver = mmio::FlagField<IcClrRxOver, 0>;
  };
  struct IcClrTxOver : mmio::Register<IcClrTxOver, mmio::access::RO, AtomicOps> {
    using ClrTxOver = mmio::FlagField<IcClrTxOver, 0>;
  };
  struct IcClrRdReq : mmio::Register<IcClrRdReq, mmio::access::RO, AtomicOps> {
    using ClrRdReq = mmio::FlagField<IcClrRdReq, 0>;
  };
  struct IcClrTxAbrt : mmio::Register<IcClrTxAbrt, mmio::access::RO, AtomicOps> {
    using ClrTxAbrt = mmio::FlagField<IcClrTxAbrt, 0>;
  };
  struct IcClrRxDone : mmio::Register<IcClrRxDone, mmio::access::RO, AtomicOps> {
    using ClrRxDone = mmio::FlagField<IcClrRxDone, 0>;
  };
  struct IcClrActivity : mmio::Register<IcClrActivity, mmio::access::RO, AtomicOps> {
    using ClrActivity = mmio::FlagField<IcClrActivity, 0>;
  };
  struct IcClrStopDet : mmio::Register<IcClrStopDet, mmio::access::RO, AtomicOps> {
    using ClrStopDet = mmio::FlagField<IcClrStopDet, 0>;
  };
  struct IcClrStartDet : mmio::Register<IcClrStartDet, mmio::access::RO, AtomicOps> {
    using ClrStartDet = mmio::FlagField<IcClrStartDet, 0>;
  };
  struct IcClrGenCall : mmio::Register<IcClrGenCall, mmio::access::RO, AtomicOps> {
    using ClrGenCall = mmio::FlagField<IcClrGenCall, 0>;
  };
  struct IcEnable : mmio::Register<IcEnable, mmio::access::RW, AtomicOps> {
    using Enable = mmio::FlagField<IcEnable, 0>;
    using Abort = mmio::FlagField<IcEnable, 1>;
    using TxCmdBlock = mmio::FlagField<IcEnable, 2>;
  };
  struct IcStatus : mmio::Register<IcStatus, mmio::access::RO, AtomicOps> {
    using Activity = mmio::FlagField<IcStatus, 0>;
    using Tfnf = mmio::FlagField<IcStatus, 1>;
    using Tfe = mmio::FlagField<IcStatus, 2>;
    using Rfne = mmio::FlagField<IcStatus, 3>;
    using Rff = mmio::FlagField<IcStatus, 4>;
    using MstActivity = mmio::FlagField<IcStatus, 5>;
    using SlvActivity = mmio::FlagField<IcStatus, 6>;
  };
  struct IcTxflr : mmio::Register<IcTxflr, mmio::access::RO, AtomicOps> {
    using Txflr = mmio::Field<IcTxflr, 0, 5>;
  };
  struct IcRxflr : mmio::Register<IcRxflr, mmio::access::RO, AtomicOps> {
    using Rxflr = mmio::Field<IcRxflr, 0, 5>;
  };
  struct IcSdaHold : mmio::Register<IcSdaHold, mmio::access::RW, AtomicOps> {
    using IcSdaTxHold = mmio::Field<IcSdaHold, 0, 16>;
    using IcSdaRxHold = mmio::Field<IcSdaHold, 16, 8>;
  };
  struct IcTxAbrtSource : mmio::Register<IcTxAbrtSource, mmio::access::RO, AtomicOps> {
    using Abrt7bAddrNoack = mmio::FlagField<IcTxAbrtSource, 0>;
    using Abrt10addr1Noack = mmio::FlagField<IcTxAbrtSource, 1>;
    using Abrt10addr2Noack = mmio::FlagField<IcTxAbrtSource, 2>;
    using AbrtTxdataNoack = mmio::FlagField<IcTxAbrtSource, 3>;
    using AbrtGcallNoack = mmio::FlagField<IcTxAbrtSource, 4>;
    using AbrtGcallRead = mmio::FlagField<IcTxAbrtSource, 5>;
    using AbrtHsAckdet = mmio::FlagField<IcTxAbrtSource, 6>;
    using AbrtSbyteAckdet = mmio::FlagField<IcTxAbrtSource, 7>;
    using AbrtHsNorstrt = mmio::FlagField<IcTxAbrtSource, 8>;
    using AbrtSbyteNorstrt = mmio::FlagField<IcTxAbrtSource, 9>;
    using Abrt10bRdNorstrt = mmio::FlagField<IcTxAbrtSource, 10>;
    using AbrtMasterDis = mmio::FlagField<IcTxAbrtSource, 11>;
    using ArbLost = mmio::FlagField<IcTxAbrtSource, 12>;
    using AbrtSlvflushTxfifo = mmio::FlagField<IcTxAbrtSource, 13>;
    using AbrtSlvArblost = mmio::FlagField<IcTxAbrtSource, 14>;
    using AbrtSlvrdIntx = mmio::FlagField<IcTxAbrtSource, 15>;
    using AbrtUserAbrt = mmio::FlagField<IcTxAbrtSource, 16>;
    using TxFlushCnt = mmio::Field<IcTxAbrtSource, 23, 9>;
  };
  struct IcSlvDataNackOnly : mmio::Register<IcSlvDataNackOnly, mmio::access::RW, AtomicOps> {
    using Nack = mmio::FlagField<IcSlvDataNackOnly, 0>;
  };
  struct IcDmaCr : mmio::Register<IcDmaCr, mmio::access::RW, AtomicOps> {
    using Rdmae = mmio::FlagField<IcDmaCr, 0>;
    using Tdmae = mmio::FlagField<IcDmaCr, 1>;
  };
  struct IcDmaTdlr : mmio::Register<IcDmaTdlr, mmio::access::RW, AtomicOps> {
    using Dmatdl = mmio::Field<IcDmaTdlr, 0, 4>;
  };
  struct IcDmaRdlr : mmio::Register<IcDmaRdlr, mmio::access::RW, AtomicOps> {
    using Dmardl = mmio::Field<IcDmaRdlr, 0, 4>;
  };
  struct IcSdaSetup : mmio::Register<IcSdaSetup, mmio::access::RW, AtomicOps> {
    using SdaSetup = mmio::Field<IcSdaSetup, 0, 8>;
  };
  struct IcAckGeneralCall : mmio::Register<IcAckGeneralCall, mmio::access::RW, AtomicOps> {
    using AckGenCall = mmio::FlagField<IcAckGeneralCall, 0>;
  };
  struct IcEnableStatus : mmio::Register<IcEnableStatus, mmio::access::RO, AtomicOps> {
    using IcEn = mmio::FlagField<IcEnableStatus, 0>;
    using SlvDisabledWhileBusy = mmio::FlagField<IcEnableStatus, 1>;
    using SlvRxDataLost = mmio::FlagField<IcEnableStatus, 2>;
  };
  struct IcFsSpklen : mmio::Register<IcFsSpklen, mmio::access::RW, AtomicOps> {
    using IcFsSpklenField = mmio::Field<IcFsSpklen, 0, 8>;
  };
  struct IcClrRestartDet : mmio::Register<IcClrRestartDet, mmio::access::RO, AtomicOps> {
    using ClrRestartDet = mmio::FlagField<IcClrRestartDet, 0>;
  };
  struct IcCompParam1 : mmio::Register<IcCompParam1, mmio::access::RO, AtomicOps> {
    using ApbDataWidth = mmio::Field<IcCompParam1, 0, 2>;
    using MaxSpeedMode = mmio::Field<IcCompParam1, 2, 2>;
    using HcCountValues = mmio::FlagField<IcCompParam1, 4>;
    using IntrIo = mmio::FlagField<IcCompParam1, 5>;
    using HasDma = mmio::FlagField<IcCompParam1, 6>;
    using AddEncodedParams = mmio::FlagField<IcCompParam1, 7>;
    using RxBufferDepth = mmio::Field<IcCompParam1, 8, 8>;
    using TxBufferDepth = mmio::Field<IcCompParam1, 16, 8>;
  };
  struct IcCompVersion : mmio::Register<IcCompVersion, mmio::access::RO, AtomicOps> {
    using IcCompVersionField = mmio::Field<IcCompVersion, 0, 32>;
  };
  struct IcCompType : mmio::Register<IcCompType, mmio::access::RO, AtomicOps> {
    using IcCompTypeField = mmio::Field<IcCompType, 0, 32>;
  };

  IcCon ic_con;  // 0x0000
  IcTar ic_tar;  // 0x0004
  IcSar ic_sar;  // 0x0008
  std::uint32_t _pad0;
  IcDataCmd ic_data_cmd;  // 0x0010
  IcSsSclHcnt ic_ss_scl_hcnt;  // 0x0014
  IcSsSclLcnt ic_ss_scl_lcnt;  // 0x0018
  IcFsSclHcnt ic_fs_scl_hcnt;  // 0x001c
  IcFsSclLcnt ic_fs_scl_lcnt;  // 0x0020
  std::uint32_t _pad1[2];
  IcIntrStat ic_intr_stat;  // 0x002c
  IcIntrMask ic_intr_mask;  // 0x0030
  IcRawIntrStat ic_raw_intr_stat;  // 0x0034
  IcRxTl ic_rx_tl;  // 0x0038
  IcTxTl ic_tx_tl;  // 0x003c
  IcClrIntr ic_clr_intr;  // 0x0040
  IcClrRxUnder ic_clr_rx_under;  // 0x0044
  IcClrRxOver ic_clr_rx_over;  // 0x0048
  IcClrTxOver ic_clr_tx_over;  // 0x004c
  IcClrRdReq ic_clr_rd_req;  // 0x0050
  IcClrTxAbrt ic_clr_tx_abrt;  // 0x0054
  IcClrRxDone ic_clr_rx_done;  // 0x0058
  IcClrActivity ic_clr_activity;  // 0x005c
  IcClrStopDet ic_clr_stop_det;  // 0x0060
  IcClrStartDet ic_clr_start_det;  // 0x0064
  IcClrGenCall ic_clr_gen_call;  // 0x0068
  IcEnable ic_enable;  // 0x006c
  IcStatus ic_status;  // 0x0070
  IcTxflr ic_txflr;  // 0x0074
  IcRxflr ic_rxflr;  // 0x0078
  IcSdaHold ic_sda_hold;  // 0x007c
  IcTxAbrtSource ic_tx_abrt_source;  // 0x0080
  IcSlvDataNackOnly ic_slv_data_nack_only;  // 0x0084
  IcDmaCr ic_dma_cr;  // 0x0088
  IcDmaTdlr ic_dma_tdlr;  // 0x008c
  IcDmaRdlr ic_dma_rdlr;  // 0x0090
  IcSdaSetup ic_sda_setup;  // 0x0094
  IcAckGeneralCall ic_ack_general_call;  // 0x0098
  IcEnableStatus ic_enable_status;  // 0x009c
  IcFsSpklen ic_fs_spklen;  // 0x00a0
  std::uint32_t _pad2;
  IcClrRestartDet ic_clr_restart_det;  // 0x00a8
  std::uint32_t _pad3[18];
  IcCompParam1 ic_comp_param_1;  // 0x00f4
  IcCompVersion ic_comp_version;  // 0x00f8
  IcCompType ic_comp_type;  // 0x00fc
};

inline constexpr std::uintptr_t kI2c0Base = 0x40044000u;
inline constexpr std::uintptr_t kI2c1Base = 0x40048000u;

template <unsigned Index>
inline I2c<rp2040::HwAtomicOps>& i2c() noexcept {
  static_assert(Index < 2u, "Invalid I2c instance index");
  if constexpr (Index == 0u) {
    return addr::mmio_at<I2c<rp2040::HwAtomicOps>, kI2c0Base>();
  } else if constexpr (Index == 1u) {
    return addr::mmio_at<I2c<rp2040::HwAtomicOps>, kI2c1Base>();
  }
}

using HwI2c = I2c<rp2040::HwAtomicOps>;
static_assert(std::is_standard_layout_v<HwI2c>);
static_assert(sizeof(HwI2c) == 0x0100);
static_assert(offsetof(HwI2c, ic_con) == 0x0000);
static_assert(offsetof(HwI2c, ic_tar) == 0x0004);
static_assert(offsetof(HwI2c, ic_sar) == 0x0008);
static_assert(offsetof(HwI2c, ic_data_cmd) == 0x0010);
static_assert(offsetof(HwI2c, ic_ss_scl_hcnt) == 0x0014);
static_assert(offsetof(HwI2c, ic_ss_scl_lcnt) == 0x0018);
static_assert(offsetof(HwI2c, ic_fs_scl_hcnt) == 0x001c);
static_assert(offsetof(HwI2c, ic_fs_scl_lcnt) == 0x0020);
static_assert(offsetof(HwI2c, ic_intr_stat) == 0x002c);
static_assert(offsetof(HwI2c, ic_intr_mask) == 0x0030);
static_assert(offsetof(HwI2c, ic_raw_intr_stat) == 0x0034);
static_assert(offsetof(HwI2c, ic_rx_tl) == 0x0038);
static_assert(offsetof(HwI2c, ic_tx_tl) == 0x003c);
static_assert(offsetof(HwI2c, ic_clr_intr) == 0x0040);
static_assert(offsetof(HwI2c, ic_clr_rx_under) == 0x0044);
static_assert(offsetof(HwI2c, ic_clr_rx_over) == 0x0048);
static_assert(offsetof(HwI2c, ic_clr_tx_over) == 0x004c);
static_assert(offsetof(HwI2c, ic_clr_rd_req) == 0x0050);
static_assert(offsetof(HwI2c, ic_clr_tx_abrt) == 0x0054);
static_assert(offsetof(HwI2c, ic_clr_rx_done) == 0x0058);
static_assert(offsetof(HwI2c, ic_clr_activity) == 0x005c);
static_assert(offsetof(HwI2c, ic_clr_stop_det) == 0x0060);
static_assert(offsetof(HwI2c, ic_clr_start_det) == 0x0064);
static_assert(offsetof(HwI2c, ic_clr_gen_call) == 0x0068);
static_assert(offsetof(HwI2c, ic_enable) == 0x006c);
static_assert(offsetof(HwI2c, ic_status) == 0x0070);
static_assert(offsetof(HwI2c, ic_txflr) == 0x0074);
static_assert(offsetof(HwI2c, ic_rxflr) == 0x0078);
static_assert(offsetof(HwI2c, ic_sda_hold) == 0x007c);
static_assert(offsetof(HwI2c, ic_tx_abrt_source) == 0x0080);
static_assert(offsetof(HwI2c, ic_slv_data_nack_only) == 0x0084);
static_assert(offsetof(HwI2c, ic_dma_cr) == 0x0088);
static_assert(offsetof(HwI2c, ic_dma_tdlr) == 0x008c);
static_assert(offsetof(HwI2c, ic_dma_rdlr) == 0x0090);
static_assert(offsetof(HwI2c, ic_sda_setup) == 0x0094);
static_assert(offsetof(HwI2c, ic_ack_general_call) == 0x0098);
static_assert(offsetof(HwI2c, ic_enable_status) == 0x009c);
static_assert(offsetof(HwI2c, ic_fs_spklen) == 0x00a0);
static_assert(offsetof(HwI2c, ic_clr_restart_det) == 0x00a8);
static_assert(offsetof(HwI2c, ic_comp_param_1) == 0x00f4);
static_assert(offsetof(HwI2c, ic_comp_version) == 0x00f8);
static_assert(offsetof(HwI2c, ic_comp_type) == 0x00fc);

}  // namespace rp2040::regs::svd

#endif
