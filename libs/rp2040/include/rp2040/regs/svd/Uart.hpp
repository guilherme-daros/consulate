#ifndef CONSULATE_RP2040_REGS_SVD_UART_HPP
#define CONSULATE_RP2040_REGS_SVD_UART_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"
#include "rp2040/regs/types/Uart.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: UART0

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Uart {
  struct Dr : mmio::Register<Dr, mmio::access::Fifo, AtomicOps> {
    using Data = mmio::Field<Dr, 0, 8>;
    using Fe = mmio::FlagField<Dr, 8>;
    using Pe = mmio::FlagField<Dr, 9>;
    using Be = mmio::FlagField<Dr, 10>;
    using Oe = mmio::FlagField<Dr, 11>;
  };
  struct Rsr : mmio::Register<Rsr, mmio::access::Fifo, AtomicOps> {
    using Fe = mmio::FlagField<Rsr, 0>;
    using Pe = mmio::FlagField<Rsr, 1>;
    using Be = mmio::FlagField<Rsr, 2>;
    using Oe = mmio::FlagField<Rsr, 3>;
  };
  struct Fr : mmio::Register<Fr, mmio::access::RO, AtomicOps> {
    using Cts = mmio::FlagField<Fr, 0>;
    using Dsr = mmio::FlagField<Fr, 1>;
    using Dcd = mmio::FlagField<Fr, 2>;
    using Busy = mmio::FlagField<Fr, 3>;
    using Rxfe = mmio::FlagField<Fr, 4>;
    using Txff = mmio::FlagField<Fr, 5>;
    using Rxff = mmio::FlagField<Fr, 6>;
    using Txfe = mmio::FlagField<Fr, 7>;
    using Ri = mmio::FlagField<Fr, 8>;
  };
  struct Ilpr : mmio::Register<Ilpr, mmio::access::RW, AtomicOps> {
    using Ilpdvsr = mmio::Field<Ilpr, 0, 8>;
  };
  struct Ibrd : mmio::Register<Ibrd, mmio::access::RW, AtomicOps> {
    using BaudDivint = mmio::Field<Ibrd, 0, 16>;
  };
  struct Fbrd : mmio::Register<Fbrd, mmio::access::RW, AtomicOps> {
    using BaudDivfrac = mmio::Field<Fbrd, 0, 6>;
  };
  struct LcrH : mmio::Register<LcrH, mmio::access::RW, AtomicOps> {
    using Brk = mmio::FlagField<LcrH, 0>;
    using Pen = mmio::FlagField<LcrH, 1>;
    using Eps = mmio::EnumField<LcrH, 2, 1, rp2040::regs::ParitySelect>;
    using Stp2 = mmio::EnumField<LcrH, 3, 1, rp2040::regs::StopBits>;
    using Fen = mmio::FlagField<LcrH, 4>;
    using Wlen = mmio::EnumField<LcrH, 5, 2, rp2040::regs::WordLength>;
    using Sps = mmio::FlagField<LcrH, 7>;
  };
  struct Cr : mmio::Register<Cr, mmio::access::RW, AtomicOps> {
    using Uarten = mmio::FlagField<Cr, 0>;
    using Siren = mmio::FlagField<Cr, 1>;
    using Sirlp = mmio::FlagField<Cr, 2>;
    using Lbe = mmio::FlagField<Cr, 7>;
    using Txe = mmio::FlagField<Cr, 8>;
    using Rxe = mmio::FlagField<Cr, 9>;
    using Dtr = mmio::FlagField<Cr, 10>;
    using Rts = mmio::FlagField<Cr, 11>;
    using Out1 = mmio::FlagField<Cr, 12>;
    using Out2 = mmio::FlagField<Cr, 13>;
    using Rtsen = mmio::FlagField<Cr, 14>;
    using Ctsen = mmio::FlagField<Cr, 15>;
  };
  struct Ifls : mmio::Register<Ifls, mmio::access::RW, AtomicOps> {
    using Txiflsel = mmio::EnumField<Ifls, 0, 3, rp2040::regs::FifoLevel>;
    using Rxiflsel = mmio::EnumField<Ifls, 3, 3, rp2040::regs::FifoLevel>;
  };
  struct Imsc : mmio::Register<Imsc, mmio::access::RW, AtomicOps> {
    using Rimim = mmio::FlagField<Imsc, 0>;
    using Ctsmim = mmio::FlagField<Imsc, 1>;
    using Dcdmim = mmio::FlagField<Imsc, 2>;
    using Dsrmim = mmio::FlagField<Imsc, 3>;
    using Rxim = mmio::FlagField<Imsc, 4>;
    using Txim = mmio::FlagField<Imsc, 5>;
    using Rtim = mmio::FlagField<Imsc, 6>;
    using Feim = mmio::FlagField<Imsc, 7>;
    using Peim = mmio::FlagField<Imsc, 8>;
    using Beim = mmio::FlagField<Imsc, 9>;
    using Oeim = mmio::FlagField<Imsc, 10>;
  };
  struct Ris : mmio::Register<Ris, mmio::access::RO, AtomicOps> {
    using Rirmis = mmio::FlagField<Ris, 0>;
    using Ctsrmis = mmio::FlagField<Ris, 1>;
    using Dcdrmis = mmio::FlagField<Ris, 2>;
    using Dsrrmis = mmio::FlagField<Ris, 3>;
    using Rxris = mmio::FlagField<Ris, 4>;
    using Txris = mmio::FlagField<Ris, 5>;
    using Rtris = mmio::FlagField<Ris, 6>;
    using Feris = mmio::FlagField<Ris, 7>;
    using Peris = mmio::FlagField<Ris, 8>;
    using Beris = mmio::FlagField<Ris, 9>;
    using Oeris = mmio::FlagField<Ris, 10>;
  };
  struct Mis : mmio::Register<Mis, mmio::access::RO, AtomicOps> {
    using Rimmis = mmio::FlagField<Mis, 0>;
    using Ctsmmis = mmio::FlagField<Mis, 1>;
    using Dcdmmis = mmio::FlagField<Mis, 2>;
    using Dsrmmis = mmio::FlagField<Mis, 3>;
    using Rxmis = mmio::FlagField<Mis, 4>;
    using Txmis = mmio::FlagField<Mis, 5>;
    using Rtmis = mmio::FlagField<Mis, 6>;
    using Femis = mmio::FlagField<Mis, 7>;
    using Pemis = mmio::FlagField<Mis, 8>;
    using Bemis = mmio::FlagField<Mis, 9>;
    using Oemis = mmio::FlagField<Mis, 10>;
  };
  struct Icr : mmio::Register<Icr, mmio::access::W1C, AtomicOps> {
    using Rimic = mmio::FlagField<Icr, 0>;
    using Ctsmic = mmio::FlagField<Icr, 1>;
    using Dcdmic = mmio::FlagField<Icr, 2>;
    using Dsrmic = mmio::FlagField<Icr, 3>;
    using Rxic = mmio::FlagField<Icr, 4>;
    using Txic = mmio::FlagField<Icr, 5>;
    using Rtic = mmio::FlagField<Icr, 6>;
    using Feic = mmio::FlagField<Icr, 7>;
    using Peic = mmio::FlagField<Icr, 8>;
    using Beic = mmio::FlagField<Icr, 9>;
    using Oeic = mmio::FlagField<Icr, 10>;
  };
  struct Dmacr : mmio::Register<Dmacr, mmio::access::RW, AtomicOps> {
    using Rxdmae = mmio::FlagField<Dmacr, 0>;
    using Txdmae = mmio::FlagField<Dmacr, 1>;
    using Dmaonerr = mmio::FlagField<Dmacr, 2>;
  };
  struct Periphid0 : mmio::Register<Periphid0, mmio::access::RO, AtomicOps> {
    using Partnumber0 = mmio::Field<Periphid0, 0, 8>;
  };
  struct Periphid1 : mmio::Register<Periphid1, mmio::access::RO, AtomicOps> {
    using Partnumber1 = mmio::Field<Periphid1, 0, 4>;
    using Designer0 = mmio::Field<Periphid1, 4, 4>;
  };
  struct Periphid2 : mmio::Register<Periphid2, mmio::access::RO, AtomicOps> {
    using Designer1 = mmio::Field<Periphid2, 0, 4>;
    using Revision = mmio::Field<Periphid2, 4, 4>;
  };
  struct Periphid3 : mmio::Register<Periphid3, mmio::access::RO, AtomicOps> {
    using Configuration = mmio::Field<Periphid3, 0, 8>;
  };
  struct Pcellid0 : mmio::Register<Pcellid0, mmio::access::RO, AtomicOps> {
    using Value = mmio::Field<Pcellid0, 0, 8>;
  };
  struct Pcellid1 : mmio::Register<Pcellid1, mmio::access::RO, AtomicOps> {
    using Value = mmio::Field<Pcellid1, 0, 8>;
  };
  struct Pcellid2 : mmio::Register<Pcellid2, mmio::access::RO, AtomicOps> {
    using Value = mmio::Field<Pcellid2, 0, 8>;
  };
  struct Pcellid3 : mmio::Register<Pcellid3, mmio::access::RO, AtomicOps> {
    using Value = mmio::Field<Pcellid3, 0, 8>;
  };

  Dr dr;  // 0x0000
  Rsr rsr;  // 0x0004
  std::uint32_t _pad0[4];
  Fr fr;  // 0x0018
  std::uint32_t _pad1;
  Ilpr ilpr;  // 0x0020
  Ibrd ibrd;  // 0x0024
  Fbrd fbrd;  // 0x0028
  LcrH lcr_h;  // 0x002c
  Cr cr;  // 0x0030
  Ifls ifls;  // 0x0034
  Imsc imsc;  // 0x0038
  Ris ris;  // 0x003c
  Mis mis;  // 0x0040
  Icr icr;  // 0x0044
  Dmacr dmacr;  // 0x0048
  std::uint32_t _pad2[997];
  Periphid0 periphid0;  // 0x0fe0
  Periphid1 periphid1;  // 0x0fe4
  Periphid2 periphid2;  // 0x0fe8
  Periphid3 periphid3;  // 0x0fec
  Pcellid0 pcellid0;  // 0x0ff0
  Pcellid1 pcellid1;  // 0x0ff4
  Pcellid2 pcellid2;  // 0x0ff8
  Pcellid3 pcellid3;  // 0x0ffc
};

inline constexpr std::uintptr_t kUart0Base = 0x40034000u;
inline constexpr std::uintptr_t kUart1Base = 0x40038000u;

template <unsigned Index>
inline Uart<mmio::Rp2040AtomicOps>& uart() noexcept {
  static_assert(Index < 2u, "Invalid Uart instance index");
  if constexpr (Index == 0u) {
    return addr::mmio_at<Uart<mmio::Rp2040AtomicOps>, kUart0Base>();
  } else if constexpr (Index == 1u) {
    return addr::mmio_at<Uart<mmio::Rp2040AtomicOps>, kUart1Base>();
  }
}

using HwUart = Uart<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwUart>);
static_assert(sizeof(HwUart) == 0x1000);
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
static_assert(offsetof(HwUart, periphid0) == 0x0fe0);
static_assert(offsetof(HwUart, periphid1) == 0x0fe4);
static_assert(offsetof(HwUart, periphid2) == 0x0fe8);
static_assert(offsetof(HwUart, periphid3) == 0x0fec);
static_assert(offsetof(HwUart, pcellid0) == 0x0ff0);
static_assert(offsetof(HwUart, pcellid1) == 0x0ff4);
static_assert(offsetof(HwUart, pcellid2) == 0x0ff8);
static_assert(offsetof(HwUart, pcellid3) == 0x0ffc);

}  // namespace rp2040::regs::svd

#endif
