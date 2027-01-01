#ifndef CONSULATE_RP2040_REGS_SVD_SSI_HPP
#define CONSULATE_RP2040_REGS_SVD_SSI_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/AtomicOps.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: SSI (DW_apb_ssi has the following features: * APB interface – Allows for easy integration into a
// DesignWare Synthesizable Components for AMBA 2 implementation. * APB3 and APB4 protocol support. * Scalable APB data
// bus width – Supports APB data bus widths of 8, 16, and 32 bits. * Serial-master or serial-slave operation – Enables
// serial communication with serial-master or serial-slave peripheral devices. * Programmable Dual/Quad/Octal SPI
// support in Master Mode. * Dual Data Rate (DDR) and Read Data Strobe (RDS) Support - Enables the DW_apb_ssi master to
// perform operations with the device in DDR and RDS modes when working in Dual/Quad/Octal mode of operation. * Data
// Mask Support - Enables the DW_apb_ssi to selectively update the bytes in the device. This feature is applicable only
// in enhanced SPI modes. * eXecute-In-Place (XIP) support - Enables the DW_apb_ssi master to behave as a memory mapped
// I/O and fetches the data from the device based on the APB read request. This feature is applicable only in enhanced
// SPI modes. * DMA Controller Interface – Enables the DW_apb_ssi to interface to a DMA controller over the bus using a
// handshaking interface for transfer requests. * Independent masking of interrupts – Master collision, transmit FIFO
// overflow, transmit FIFO empty, receive FIFO full, receive FIFO underflow, and receive FIFO overflow interrupts can
// all be masked independently. * Multi-master contention detection – Informs the processor of multiple serial-master
// accesses on the serial bus. * Bypass of meta-stability flip-flops for synchronous clocks – When the APB clock (pclk)
// and the DW_apb_ssi serial clock (ssi_clk) are synchronous, meta-stable flip-flops are not used when transferring
// control signals across these clock domains. * Programmable delay on the sample time of the received serial data bit
// (rxd); enables programmable control of routing delays resulting in higher serial data-bit rates. * Programmable
// features: - Serial interface operation – Choice of Motorola SPI, Texas Instruments Synchronous Serial Protocol or
// National Semiconductor Microwire. - Clock bit-rate – Dynamic control of the serial bit rate of the data transfer;
// used in only serial-master mode of operation. - Data Item size (4 to 32 bits) – Item size of each data transfer under
// the control of the programmer. * Configured features: - FIFO depth – 16 words deep. The FIFO width is fixed at 32
// bits. - 1 slave select output. - Hardware slave-select – Dedicated hardware slave-select line. - Combined interrupt
// line - one combined interrupt line from the DW_apb_ssi to the interrupt controller. - Interrupt polarity – active
// high interrupt lines. - Serial clock polarity – low serial-clock polarity directly after reset. - Serial clock phase
// – capture on first edge of serial-clock directly after reset.)

namespace rp2040::regs::svd {

enum class SsiCtrlr0Tmod : std::uint32_t {
  TxAndRx = 0x0u,
  TxOnly = 0x1u,
  RxOnly = 0x2u,
  EepromRead = 0x3u,
};

enum class SsiCtrlr0SpiFrf : std::uint32_t {
  Std = 0x0u,
  Dual = 0x1u,
  Quad = 0x2u,
};

enum class SsiSpiCtrlr0TransType : std::uint32_t {
  V1c1a = 0x0u,
  V1c2a = 0x1u,
  V2c2a = 0x2u,
};

enum class SsiSpiCtrlr0InstL : std::uint32_t {
  None = 0x0u,
  V4b = 0x1u,
  V8b = 0x2u,
  V16b = 0x3u,
};

template <typename AtomicOps = rp2040::HwAtomicOps>
struct Ssi {
  struct Ctrlr0 : mmio::Register<Ctrlr0, mmio::access::Fifo, AtomicOps> {
    using Dfs = mmio::Field<Ctrlr0, 0, 4>;
    using Frf = mmio::Field<Ctrlr0, 4, 2>;
    using Scph = mmio::FlagField<Ctrlr0, 6>;
    using Scpol = mmio::FlagField<Ctrlr0, 7>;
    using Tmod = mmio::EnumField<Ctrlr0, 8, 2, SsiCtrlr0Tmod>;
    using SlvOe = mmio::FlagField<Ctrlr0, 10>;
    using Srl = mmio::FlagField<Ctrlr0, 11>;
    using Cfs = mmio::Field<Ctrlr0, 12, 4>;
    using Dfs32 = mmio::Field<Ctrlr0, 16, 5>;
    using SpiFrf = mmio::EnumField<Ctrlr0, 21, 2, SsiCtrlr0SpiFrf>;
    using Sste = mmio::FlagField<Ctrlr0, 24>;
  };
  struct Ctrlr1 : mmio::Register<Ctrlr1, mmio::access::Fifo, AtomicOps> {
    using Ndf = mmio::Field<Ctrlr1, 0, 16>;
  };
  struct Ssienr : mmio::Register<Ssienr, mmio::access::Fifo, AtomicOps> {
    using SsiEn = mmio::FlagField<Ssienr, 0>;
  };
  struct Mwcr : mmio::Register<Mwcr, mmio::access::Fifo, AtomicOps> {
    using Mwmod = mmio::FlagField<Mwcr, 0>;
    using Mdd = mmio::FlagField<Mwcr, 1>;
    using Mhs = mmio::FlagField<Mwcr, 2>;
  };
  struct Ser : mmio::Register<Ser, mmio::access::Fifo, AtomicOps> {
    using SerField = mmio::FlagField<Ser, 0>;
  };
  struct Baudr : mmio::Register<Baudr, mmio::access::Fifo, AtomicOps> {
    using Sckdv = mmio::Field<Baudr, 0, 16>;
  };
  struct Txftlr : mmio::Register<Txftlr, mmio::access::Fifo, AtomicOps> {
    using Tft = mmio::Field<Txftlr, 0, 8>;
  };
  struct Rxftlr : mmio::Register<Rxftlr, mmio::access::Fifo, AtomicOps> {
    using Rft = mmio::Field<Rxftlr, 0, 8>;
  };
  struct Txflr : mmio::Register<Txflr, mmio::access::RO, AtomicOps> {
    using Tftfl = mmio::Field<Txflr, 0, 8>;
  };
  struct Rxflr : mmio::Register<Rxflr, mmio::access::RO, AtomicOps> {
    using Rxtfl = mmio::Field<Rxflr, 0, 8>;
  };
  struct Sr : mmio::Register<Sr, mmio::access::RO, AtomicOps> {
    using Busy = mmio::FlagField<Sr, 0>;
    using Tfnf = mmio::FlagField<Sr, 1>;
    using Tfe = mmio::FlagField<Sr, 2>;
    using Rfne = mmio::FlagField<Sr, 3>;
    using Rff = mmio::FlagField<Sr, 4>;
    using Txe = mmio::FlagField<Sr, 5>;
    using Dcol = mmio::FlagField<Sr, 6>;
  };
  struct Imr : mmio::Register<Imr, mmio::access::Fifo, AtomicOps> {
    using Txeim = mmio::FlagField<Imr, 0>;
    using Txoim = mmio::FlagField<Imr, 1>;
    using Rxuim = mmio::FlagField<Imr, 2>;
    using Rxoim = mmio::FlagField<Imr, 3>;
    using Rxfim = mmio::FlagField<Imr, 4>;
    using Mstim = mmio::FlagField<Imr, 5>;
  };
  struct Isr : mmio::Register<Isr, mmio::access::RO, AtomicOps> {
    using Txeis = mmio::FlagField<Isr, 0>;
    using Txois = mmio::FlagField<Isr, 1>;
    using Rxuis = mmio::FlagField<Isr, 2>;
    using Rxois = mmio::FlagField<Isr, 3>;
    using Rxfis = mmio::FlagField<Isr, 4>;
    using Mstis = mmio::FlagField<Isr, 5>;
  };
  struct Risr : mmio::Register<Risr, mmio::access::RO, AtomicOps> {
    using Txeir = mmio::FlagField<Risr, 0>;
    using Txoir = mmio::FlagField<Risr, 1>;
    using Rxuir = mmio::FlagField<Risr, 2>;
    using Rxoir = mmio::FlagField<Risr, 3>;
    using Rxfir = mmio::FlagField<Risr, 4>;
    using Mstir = mmio::FlagField<Risr, 5>;
  };
  struct Txoicr : mmio::Register<Txoicr, mmio::access::RO, AtomicOps> {
    using TxoicrField = mmio::FlagField<Txoicr, 0>;
  };
  struct Rxoicr : mmio::Register<Rxoicr, mmio::access::RO, AtomicOps> {
    using RxoicrField = mmio::FlagField<Rxoicr, 0>;
  };
  struct Rxuicr : mmio::Register<Rxuicr, mmio::access::RO, AtomicOps> {
    using RxuicrField = mmio::FlagField<Rxuicr, 0>;
  };
  struct Msticr : mmio::Register<Msticr, mmio::access::RO, AtomicOps> {
    using MsticrField = mmio::FlagField<Msticr, 0>;
  };
  struct Icr : mmio::Register<Icr, mmio::access::RO, AtomicOps> {
    using IcrField = mmio::FlagField<Icr, 0>;
  };
  struct Dmacr : mmio::Register<Dmacr, mmio::access::Fifo, AtomicOps> {
    using Rdmae = mmio::FlagField<Dmacr, 0>;
    using Tdmae = mmio::FlagField<Dmacr, 1>;
  };
  struct Dmatdlr : mmio::Register<Dmatdlr, mmio::access::Fifo, AtomicOps> {
    using Dmatdl = mmio::Field<Dmatdlr, 0, 8>;
  };
  struct Dmardlr : mmio::Register<Dmardlr, mmio::access::Fifo, AtomicOps> {
    using Dmardl = mmio::Field<Dmardlr, 0, 8>;
  };
  struct Idr : mmio::Register<Idr, mmio::access::RO, AtomicOps> {
    using Idcode = mmio::Field<Idr, 0, 32>;
  };
  struct SsiVersionId : mmio::Register<SsiVersionId, mmio::access::RO, AtomicOps> {
    using SsiCompVersion = mmio::Field<SsiVersionId, 0, 32>;
  };
  struct Dr0 : mmio::Register<Dr0, mmio::access::Fifo, AtomicOps> {
    using Dr = mmio::Field<Dr0, 0, 32>;
  };
  struct RxSampleDly : mmio::Register<RxSampleDly, mmio::access::Fifo, AtomicOps> {
    using Rsd = mmio::Field<RxSampleDly, 0, 8>;
  };
  struct SpiCtrlr0 : mmio::Register<SpiCtrlr0, mmio::access::Fifo, AtomicOps> {
    using TransType = mmio::EnumField<SpiCtrlr0, 0, 2, SsiSpiCtrlr0TransType>;
    using AddrL = mmio::Field<SpiCtrlr0, 2, 4>;
    using InstL = mmio::EnumField<SpiCtrlr0, 8, 2, SsiSpiCtrlr0InstL>;
    using WaitCycles = mmio::Field<SpiCtrlr0, 11, 5>;
    using SpiDdrEn = mmio::FlagField<SpiCtrlr0, 16>;
    using InstDdrEn = mmio::FlagField<SpiCtrlr0, 17>;
    using SpiRxdsEn = mmio::FlagField<SpiCtrlr0, 18>;
    using XipCmd = mmio::Field<SpiCtrlr0, 24, 8>;
  };
  struct TxdDriveEdge : mmio::Register<TxdDriveEdge, mmio::access::Fifo, AtomicOps> {
    using Tde = mmio::Field<TxdDriveEdge, 0, 8>;
  };

  Ctrlr0 ctrlr0;  // 0x0000
  Ctrlr1 ctrlr1;  // 0x0004
  Ssienr ssienr;  // 0x0008
  Mwcr mwcr;  // 0x000c
  Ser ser;  // 0x0010
  Baudr baudr;  // 0x0014
  Txftlr txftlr;  // 0x0018
  Rxftlr rxftlr;  // 0x001c
  Txflr txflr;  // 0x0020
  Rxflr rxflr;  // 0x0024
  Sr sr;  // 0x0028
  Imr imr;  // 0x002c
  Isr isr;  // 0x0030
  Risr risr;  // 0x0034
  Txoicr txoicr;  // 0x0038
  Rxoicr rxoicr;  // 0x003c
  Rxuicr rxuicr;  // 0x0040
  Msticr msticr;  // 0x0044
  Icr icr;  // 0x0048
  Dmacr dmacr;  // 0x004c
  Dmatdlr dmatdlr;  // 0x0050
  Dmardlr dmardlr;  // 0x0054
  Idr idr;  // 0x0058
  SsiVersionId ssi_version_id;  // 0x005c
  Dr0 dr0;  // 0x0060
  std::uint32_t _pad0[35];
  RxSampleDly rx_sample_dly;  // 0x00f0
  SpiCtrlr0 spi_ctrlr0;  // 0x00f4
  TxdDriveEdge txd_drive_edge;  // 0x00f8
};

inline constexpr std::uintptr_t kSsiBase = 0x18000000u;
inline Ssi<rp2040::HwAtomicOps>& ssi() noexcept {
  return addr::mmio_at<Ssi<rp2040::HwAtomicOps>, kSsiBase>();
}

using HwSsi = Ssi<rp2040::HwAtomicOps>;
static_assert(std::is_standard_layout_v<HwSsi>);
static_assert(sizeof(HwSsi) == 0x00fc);
static_assert(offsetof(HwSsi, ctrlr0) == 0x0000);
static_assert(offsetof(HwSsi, ctrlr1) == 0x0004);
static_assert(offsetof(HwSsi, ssienr) == 0x0008);
static_assert(offsetof(HwSsi, mwcr) == 0x000c);
static_assert(offsetof(HwSsi, ser) == 0x0010);
static_assert(offsetof(HwSsi, baudr) == 0x0014);
static_assert(offsetof(HwSsi, txftlr) == 0x0018);
static_assert(offsetof(HwSsi, rxftlr) == 0x001c);
static_assert(offsetof(HwSsi, txflr) == 0x0020);
static_assert(offsetof(HwSsi, rxflr) == 0x0024);
static_assert(offsetof(HwSsi, sr) == 0x0028);
static_assert(offsetof(HwSsi, imr) == 0x002c);
static_assert(offsetof(HwSsi, isr) == 0x0030);
static_assert(offsetof(HwSsi, risr) == 0x0034);
static_assert(offsetof(HwSsi, txoicr) == 0x0038);
static_assert(offsetof(HwSsi, rxoicr) == 0x003c);
static_assert(offsetof(HwSsi, rxuicr) == 0x0040);
static_assert(offsetof(HwSsi, msticr) == 0x0044);
static_assert(offsetof(HwSsi, icr) == 0x0048);
static_assert(offsetof(HwSsi, dmacr) == 0x004c);
static_assert(offsetof(HwSsi, dmatdlr) == 0x0050);
static_assert(offsetof(HwSsi, dmardlr) == 0x0054);
static_assert(offsetof(HwSsi, idr) == 0x0058);
static_assert(offsetof(HwSsi, ssi_version_id) == 0x005c);
static_assert(offsetof(HwSsi, dr0) == 0x0060);
static_assert(offsetof(HwSsi, rx_sample_dly) == 0x00f0);
static_assert(offsetof(HwSsi, spi_ctrlr0) == 0x00f4);
static_assert(offsetof(HwSsi, txd_drive_edge) == 0x00f8);

}  // namespace rp2040::regs::svd

#endif
