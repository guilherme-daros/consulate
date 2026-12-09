#ifndef PICO_RP2040_UART_HPP
#define PICO_RP2040_UART_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"

// Real RP2040 PL011 UART peripheral register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/uart.h
//   - src/rp2040/hardware_structs/include/hardware/structs/uart.h

namespace rp2040 {

inline constexpr std::uintptr_t kUart0Base = 0x40034000u;
inline constexpr std::uintptr_t kUart1Base = 0x40038000u;

enum class WordLength : std::uint32_t {
  Bits5 = 0b00,
  Bits6 = 0b01,
  Bits7 = 0b10,
  Bits8 = 0b11,
};

enum class StopBits : std::uint32_t {
  One = 0,
  Two = 1,
};

enum class ParitySelect : std::uint32_t {
  Odd = 0,
  Even = 1,
};

enum class FifoLevel : std::uint32_t {
  Eighth = 0b000,         // >= 1/8 full (RX) or <= 1/8 full (TX)
  Quarter = 0b001,        // >= 1/4 full (RX) or <= 1/4 full (TX)
  Half = 0b010,           // >= 1/2 full (RX) or <= 1/2 full (TX)
  ThreeQuarters = 0b011,  // >= 3/4 full (RX) or <= 3/4 full (TX)
  SevenEighths = 0b100,   // >= 7/8 full (RX) or <= 7/8 full (TX)
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct UartHw {
  // 0x00: Data Register (UARTDR) - FIFO push/pop, no RMW/aliases
  struct Dr : mmio::Register<Dr, mmio::access::Fifo, AtomicOps> {
    using Data = mmio::Field<Dr, 0, 8>;  // [7:0]  DATA
    using Fe = mmio::FlagField<Dr, 8>;   // [8]    FE (Framing error)
    using Pe = mmio::FlagField<Dr, 9>;   // [9]    PE (Parity error)
    using Be = mmio::FlagField<Dr, 10>;  // [10]   BE (Break error)
    using Oe = mmio::FlagField<Dr, 11>;  // [11]   OE (Overrun error)
  };

  // 0x04: Receive Status / Error Clear Register (UARTRSR / UARTECR)
  struct Rsr : mmio::Register<Rsr, mmio::access::Fifo, AtomicOps> {
    using Fe = mmio::FlagField<Rsr, 0>;  // [0] FE
    using Pe = mmio::FlagField<Rsr, 1>;  // [1] PE
    using Be = mmio::FlagField<Rsr, 2>;  // [2] BE
    using Oe = mmio::FlagField<Rsr, 3>;  // [3] OE
  };

  // 0x18: Flag Register (UARTFR) - strictly Read-Only
  struct Fr : mmio::Register<Fr, mmio::access::RO, AtomicOps> {
    using Cts = mmio::FlagField<Fr, 0>;   // [0] CTS
    using Dsr = mmio::FlagField<Fr, 1>;   // [1] DSR
    using Dcd = mmio::FlagField<Fr, 2>;   // [2] DCD
    using Busy = mmio::FlagField<Fr, 3>;  // [3] BUSY
    using RxFe = mmio::FlagField<Fr, 4>;  // [4] RXFE (reset: 1)
    using TxFf = mmio::FlagField<Fr, 5>;  // [5] TXFF
    using RxFf = mmio::FlagField<Fr, 6>;  // [6] RXFF
    using TxFe = mmio::FlagField<Fr, 7>;  // [7] TXFE (reset: 1)
    using Ri = mmio::FlagField<Fr, 8>;    // [8] RI
  };

  // 0x20: IrDA Low-Power Counter Register (UARTILPR)
  struct Ilpr : mmio::Register<Ilpr, mmio::access::RW, AtomicOps> {
    using IlpDvsr = mmio::Field<Ilpr, 0, 8>;  // [7:0] ILPDVSR
  };

  // 0x24: Integer Baud Rate Register (UARTIBRD)
  struct Ibrd : mmio::Register<Ibrd, mmio::access::RW, AtomicOps> {
    using BaudDivInt = mmio::Field<Ibrd, 0, 16>;  // [15:0] BAUD_DIVINT
  };

  // 0x28: Fractional Baud Rate Register (UARTFBRD)
  struct Fbrd : mmio::Register<Fbrd, mmio::access::RW, AtomicOps> {
    using BaudDivFrac = mmio::Field<Fbrd, 0, 6>;  // [5:0] BAUD_DIVFRAC
  };

  // 0x2c: Line Control Register (UARTLCR_H)
  struct LcrH : mmio::Register<LcrH, mmio::access::RW, AtomicOps> {
    using Brk = mmio::FlagField<LcrH, 0>;                   // [0]   BRK
    using Pen = mmio::FlagField<LcrH, 1>;                   // [1]   PEN
    using Eps = mmio::EnumField<LcrH, 2, 1, ParitySelect>;  // [2]   EPS
    using Stp2 = mmio::EnumField<LcrH, 3, 1, StopBits>;     // [3]   STP2
    using Fen = mmio::FlagField<LcrH, 4>;                   // [4]   FEN
    using Wlen = mmio::EnumField<LcrH, 5, 2, WordLength>;   // [6:5] WLEN
    using Sps = mmio::FlagField<LcrH, 7>;                   // [7]   SPS
  };

  // 0x30: Control Register (UARTCR, reset: 0x00000300 -> TXE=1, RXE=1)
  struct Cr : mmio::Register<Cr, mmio::access::RW, AtomicOps> {
    using UartEn = mmio::FlagField<Cr, 0>;  // [0]  UARTEN
    using SirEn = mmio::FlagField<Cr, 1>;   // [1]  SIREN
    using SirLp = mmio::FlagField<Cr, 2>;   // [2]  SIRLP
    using Lbe = mmio::FlagField<Cr, 7>;     // [7]  LBE
    using TxE = mmio::FlagField<Cr, 8>;     // [8]  TXE
    using RxE = mmio::FlagField<Cr, 9>;     // [9]  RXE
    using Dtr = mmio::FlagField<Cr, 10>;    // [10] DTR
    using Rts = mmio::FlagField<Cr, 11>;    // [11] RTS
    using Out1 = mmio::FlagField<Cr, 12>;   // [12] OUT1
    using Out2 = mmio::FlagField<Cr, 13>;   // [13] OUT2
    using RtsEn = mmio::FlagField<Cr, 14>;  // [14] RTSEN
    using CtsEn = mmio::FlagField<Cr, 15>;  // [15] CTSEN
  };

  // 0x34: Interrupt FIFO Level Select Register (UARTIFLS, reset: 0x12)
  struct Ifls : mmio::Register<Ifls, mmio::access::RW, AtomicOps> {
    using TxIflSel = mmio::EnumField<Ifls, 0, 3, FifoLevel>;  // [2:0] TXIFLSEL
    using RxIflSel = mmio::EnumField<Ifls, 3, 3, FifoLevel>;  // [5:3] RXIFLSEL
  };

  // 0x38: Interrupt Mask Set/Clear Register (UARTIMSC)
  struct Imsc : mmio::Register<Imsc, mmio::access::RW, AtomicOps> {
    using RimIm = mmio::FlagField<Imsc, 0>;   // [0]  RIMIM
    using CtsMIm = mmio::FlagField<Imsc, 1>;  // [1]  CTSMIM
    using DcdMIm = mmio::FlagField<Imsc, 2>;  // [2]  DCDMIM
    using DsrMIm = mmio::FlagField<Imsc, 3>;  // [3]  DSRMIM
    using RxIm = mmio::FlagField<Imsc, 4>;    // [4]  RXIM
    using TxIm = mmio::FlagField<Imsc, 5>;    // [5]  TXIM
    using RtIm = mmio::FlagField<Imsc, 6>;    // [6]  RTIM
    using FeIm = mmio::FlagField<Imsc, 7>;    // [7]  FEIM
    using PeIm = mmio::FlagField<Imsc, 8>;    // [8]  PEIM
    using BeIm = mmio::FlagField<Imsc, 9>;    // [9]  BEIM
    using OeIm = mmio::FlagField<Imsc, 10>;   // [10] OEIM
  };

  // 0x3c: Raw Interrupt Status Register (UARTRIS) - Read-Only
  struct Ris : mmio::Register<Ris, mmio::access::RO, AtomicOps> {
    using RiRmis = mmio::FlagField<Ris, 0>;   // [0]  RIRMIS
    using CtsRmis = mmio::FlagField<Ris, 1>;  // [1]  CTSRMIS
    using DcdRmis = mmio::FlagField<Ris, 2>;  // [2]  DCDRMIS
    using DsrRmis = mmio::FlagField<Ris, 3>;  // [3]  DSRRMIS
    using RxRis = mmio::FlagField<Ris, 4>;    // [4]  RXRIS
    using TxRis = mmio::FlagField<Ris, 5>;    // [5]  TXRIS
    using RtRis = mmio::FlagField<Ris, 6>;    // [6]  RTRIS
    using FeRis = mmio::FlagField<Ris, 7>;    // [7]  FERIS
    using PeRis = mmio::FlagField<Ris, 8>;    // [8]  PERIS
    using BeRis = mmio::FlagField<Ris, 9>;    // [9]  BERIS
    using OeRis = mmio::FlagField<Ris, 10>;   // [10] OERIS
  };

  // 0x40: Masked Interrupt Status Register (UARTMIS) - Read-Only
  struct Mis : mmio::Register<Mis, mmio::access::RO, AtomicOps> {
    using RiMmis = mmio::FlagField<Mis, 0>;   // [0]  RIMMIS
    using CtsMmis = mmio::FlagField<Mis, 1>;  // [1]  CTSMMIS
    using DcdMmis = mmio::FlagField<Mis, 2>;  // [2]  DCDMMIS
    using DsrMmis = mmio::FlagField<Mis, 3>;  // [3]  DSRMMIS
    using RxMis = mmio::FlagField<Mis, 4>;    // [4]  RXMIS
    using TxMis = mmio::FlagField<Mis, 5>;    // [5]  TXMIS
    using RtMis = mmio::FlagField<Mis, 6>;    // [6]  RTMIS
    using FeMis = mmio::FlagField<Mis, 7>;    // [7]  FEMIS
    using PeMis = mmio::FlagField<Mis, 8>;    // [8]  PEMIS
    using BeMis = mmio::FlagField<Mis, 9>;    // [9]  BEMIS
    using OeMis = mmio::FlagField<Mis, 10>;   // [10] OEMIS
  };

  // 0x44: Interrupt Clear Register (UARTICR) - Write-1-to-Clear
  struct Icr : mmio::Register<Icr, mmio::access::W1C, AtomicOps> {
    using RimIc = mmio::FlagField<Icr, 0>;   // [0]  RIMIC
    using CtsMIc = mmio::FlagField<Icr, 1>;  // [1]  CTSMIC
    using DcdMIc = mmio::FlagField<Icr, 2>;  // [2]  DCDMIC
    using DsrMIc = mmio::FlagField<Icr, 3>;  // [3]  DSRMIC
    using RxIc = mmio::FlagField<Icr, 4>;    // [4]  RXIC
    using TxIc = mmio::FlagField<Icr, 5>;    // [5]  TXIC
    using RtIc = mmio::FlagField<Icr, 6>;    // [6]  RTIC
    using FeIc = mmio::FlagField<Icr, 7>;    // [7]  FEIC
    using PeIc = mmio::FlagField<Icr, 8>;    // [8]  PEIC
    using BeIc = mmio::FlagField<Icr, 9>;    // [9]  BEIC
    using OeIc = mmio::FlagField<Icr, 10>;   // [10] OEIC
  };

  // 0x48: DMA Control Register (UARTDMACR)
  struct Dmacr : mmio::Register<Dmacr, mmio::access::RW, AtomicOps> {
    using RxDmaE = mmio::FlagField<Dmacr, 0>;    // [0] RXDMAE
    using TxDmaE = mmio::FlagField<Dmacr, 1>;    // [1] TXDMAE
    using DmaOnErr = mmio::FlagField<Dmacr, 2>;  // [2] DMAONERR
  };

  // Exact 1:1 MMIO memory layout matching pico-sdk's uart_hw_t (0x4c bytes)
  Dr dr;
  Rsr rsr;
  std::uint32_t _pad0[4];
  Fr fr;
  std::uint32_t _pad1;
  Ilpr ilpr;
  Ibrd ibrd;
  Fbrd fbrd;
  LcrH lcr_h;
  Cr cr;
  Ifls ifls;
  Imsc imsc;
  Ris ris;
  Mis mis;
  Icr icr;
  Dmacr dmacr;
};

// On actual RP2040 silicon, binds directly to MMIO with zero overhead.
// Templated by instance index (0 or 1) to avoid colliding with pico-sdk's
// global `uart0` / `uart1` preprocessor macros.
template <unsigned Index>
inline UartHw<mmio::Rp2040AtomicOps>& uart() noexcept {
  static_assert(Index < 2u, "RP2040 only has UART0 (0) and UART1 (1)!");
  if constexpr (Index == 0u) {
    return *reinterpret_cast<UartHw<mmio::Rp2040AtomicOps>*>(kUart0Base);
  } else {
    return *reinterpret_cast<UartHw<mmio::Rp2040AtomicOps>*>(kUart1Base);
  }
}

// Verify exact hardware struct layout against pico-sdk's uart_hw_t
using HwUart = UartHw<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwUart>);
static_assert(sizeof(HwUart) == 0x004c);
static_assert(offsetof(HwUart, dr) == 0x0000);
static_assert(offsetof(HwUart, rsr) == 0x0004);
static_assert(offsetof(HwUart, fr) == 0x0018);
static_assert(offsetof(HwUart, ilpr) == 0x0020);
static_assert(offsetof(HwUart, ibrd) == 0x0024);
static_assert(offsetof(HwUart, fbrd) == 0x0028);
static_assert(offsetof(HwUart, lcr_h) == 0x002c);
static_assert(offsetof(HwUart, cr) == 0x0030);
static_assert(offsetof(HwUart, ifls) == 0x0034);
static_assert(offsetof(HwUart, imsc) == 0x0038);
static_assert(offsetof(HwUart, ris) == 0x003c);
static_assert(offsetof(HwUart, mis) == 0x0040);
static_assert(offsetof(HwUart, icr) == 0x0044);
static_assert(offsetof(HwUart, dmacr) == 0x0048);

}  // namespace rp2040

#endif
