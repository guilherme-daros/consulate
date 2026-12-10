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

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: UART0

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Uart {
  struct Uartdr : mmio::Register<Uartdr, mmio::access::Fifo, AtomicOps> {
    using Data = mmio::Field<Uartdr, 0, 8>;
    using Fe = mmio::FlagField<Uartdr, 8>;
    using Pe = mmio::FlagField<Uartdr, 9>;
    using Be = mmio::FlagField<Uartdr, 10>;
    using Oe = mmio::FlagField<Uartdr, 11>;
  };
  struct Uartrsr : mmio::Register<Uartrsr, mmio::access::RW1C, AtomicOps> {
    using Fe = mmio::FlagField<Uartrsr, 0>;
    using Pe = mmio::FlagField<Uartrsr, 1>;
    using Be = mmio::FlagField<Uartrsr, 2>;
    using Oe = mmio::FlagField<Uartrsr, 3>;
  };
  struct Uartfr : mmio::Register<Uartfr, mmio::access::RO, AtomicOps> {
    using Cts = mmio::FlagField<Uartfr, 0>;
    using Dsr = mmio::FlagField<Uartfr, 1>;
    using Dcd = mmio::FlagField<Uartfr, 2>;
    using Busy = mmio::FlagField<Uartfr, 3>;
    using Rxfe = mmio::FlagField<Uartfr, 4>;
    using Txff = mmio::FlagField<Uartfr, 5>;
    using Rxff = mmio::FlagField<Uartfr, 6>;
    using Txfe = mmio::FlagField<Uartfr, 7>;
    using Ri = mmio::FlagField<Uartfr, 8>;
  };
  struct Uartilpr : mmio::Register<Uartilpr, mmio::access::RW, AtomicOps> {
    using Ilpdvsr = mmio::Field<Uartilpr, 0, 8>;
  };
  struct Uartibrd : mmio::Register<Uartibrd, mmio::access::RW, AtomicOps> {
    using BaudDivint = mmio::Field<Uartibrd, 0, 16>;
  };
  struct Uartfbrd : mmio::Register<Uartfbrd, mmio::access::RW, AtomicOps> {
    using BaudDivfrac = mmio::Field<Uartfbrd, 0, 6>;
  };
  struct UartlcrH : mmio::Register<UartlcrH, mmio::access::RW, AtomicOps> {
    using Brk = mmio::FlagField<UartlcrH, 0>;
    using Pen = mmio::FlagField<UartlcrH, 1>;
    using Eps = mmio::FlagField<UartlcrH, 2>;
    using Stp2 = mmio::FlagField<UartlcrH, 3>;
    using Fen = mmio::FlagField<UartlcrH, 4>;
    using Wlen = mmio::Field<UartlcrH, 5, 2>;
    using Sps = mmio::FlagField<UartlcrH, 7>;
  };
  struct Uartcr : mmio::Register<Uartcr, mmio::access::RW, AtomicOps> {
    using Uarten = mmio::FlagField<Uartcr, 0>;
    using Siren = mmio::FlagField<Uartcr, 1>;
    using Sirlp = mmio::FlagField<Uartcr, 2>;
    using Lbe = mmio::FlagField<Uartcr, 7>;
    using Txe = mmio::FlagField<Uartcr, 8>;
    using Rxe = mmio::FlagField<Uartcr, 9>;
    using Dtr = mmio::FlagField<Uartcr, 10>;
    using Rts = mmio::FlagField<Uartcr, 11>;
    using Out1 = mmio::FlagField<Uartcr, 12>;
    using Out2 = mmio::FlagField<Uartcr, 13>;
    using Rtsen = mmio::FlagField<Uartcr, 14>;
    using Ctsen = mmio::FlagField<Uartcr, 15>;
  };
  struct Uartifls : mmio::Register<Uartifls, mmio::access::RW, AtomicOps> {
    using Txiflsel = mmio::Field<Uartifls, 0, 3>;
    using Rxiflsel = mmio::Field<Uartifls, 3, 3>;
  };
  struct Uartimsc : mmio::Register<Uartimsc, mmio::access::RW, AtomicOps> {
    using Rimim = mmio::FlagField<Uartimsc, 0>;
    using Ctsmim = mmio::FlagField<Uartimsc, 1>;
    using Dcdmim = mmio::FlagField<Uartimsc, 2>;
    using Dsrmim = mmio::FlagField<Uartimsc, 3>;
    using Rxim = mmio::FlagField<Uartimsc, 4>;
    using Txim = mmio::FlagField<Uartimsc, 5>;
    using Rtim = mmio::FlagField<Uartimsc, 6>;
    using Feim = mmio::FlagField<Uartimsc, 7>;
    using Peim = mmio::FlagField<Uartimsc, 8>;
    using Beim = mmio::FlagField<Uartimsc, 9>;
    using Oeim = mmio::FlagField<Uartimsc, 10>;
  };
  struct Uartris : mmio::Register<Uartris, mmio::access::RO, AtomicOps> {
    using Rirmis = mmio::FlagField<Uartris, 0>;
    using Ctsrmis = mmio::FlagField<Uartris, 1>;
    using Dcdrmis = mmio::FlagField<Uartris, 2>;
    using Dsrrmis = mmio::FlagField<Uartris, 3>;
    using Rxris = mmio::FlagField<Uartris, 4>;
    using Txris = mmio::FlagField<Uartris, 5>;
    using Rtris = mmio::FlagField<Uartris, 6>;
    using Feris = mmio::FlagField<Uartris, 7>;
    using Peris = mmio::FlagField<Uartris, 8>;
    using Beris = mmio::FlagField<Uartris, 9>;
    using Oeris = mmio::FlagField<Uartris, 10>;
  };
  struct Uartmis : mmio::Register<Uartmis, mmio::access::RO, AtomicOps> {
    using Rimmis = mmio::FlagField<Uartmis, 0>;
    using Ctsmmis = mmio::FlagField<Uartmis, 1>;
    using Dcdmmis = mmio::FlagField<Uartmis, 2>;
    using Dsrmmis = mmio::FlagField<Uartmis, 3>;
    using Rxmis = mmio::FlagField<Uartmis, 4>;
    using Txmis = mmio::FlagField<Uartmis, 5>;
    using Rtmis = mmio::FlagField<Uartmis, 6>;
    using Femis = mmio::FlagField<Uartmis, 7>;
    using Pemis = mmio::FlagField<Uartmis, 8>;
    using Bemis = mmio::FlagField<Uartmis, 9>;
    using Oemis = mmio::FlagField<Uartmis, 10>;
  };
  struct Uarticr : mmio::Register<Uarticr, mmio::access::RW1C, AtomicOps> {
    using Rimic = mmio::FlagField<Uarticr, 0>;
    using Ctsmic = mmio::FlagField<Uarticr, 1>;
    using Dcdmic = mmio::FlagField<Uarticr, 2>;
    using Dsrmic = mmio::FlagField<Uarticr, 3>;
    using Rxic = mmio::FlagField<Uarticr, 4>;
    using Txic = mmio::FlagField<Uarticr, 5>;
    using Rtic = mmio::FlagField<Uarticr, 6>;
    using Feic = mmio::FlagField<Uarticr, 7>;
    using Peic = mmio::FlagField<Uarticr, 8>;
    using Beic = mmio::FlagField<Uarticr, 9>;
    using Oeic = mmio::FlagField<Uarticr, 10>;
  };
  struct Uartdmacr : mmio::Register<Uartdmacr, mmio::access::RW, AtomicOps> {
    using Rxdmae = mmio::FlagField<Uartdmacr, 0>;
    using Txdmae = mmio::FlagField<Uartdmacr, 1>;
    using Dmaonerr = mmio::FlagField<Uartdmacr, 2>;
  };
  struct Uartperiphid0 : mmio::Register<Uartperiphid0, mmio::access::RO, AtomicOps> {
    using Partnumber0 = mmio::Field<Uartperiphid0, 0, 8>;
  };
  struct Uartperiphid1 : mmio::Register<Uartperiphid1, mmio::access::RO, AtomicOps> {
    using Partnumber1 = mmio::Field<Uartperiphid1, 0, 4>;
    using Designer0 = mmio::Field<Uartperiphid1, 4, 4>;
  };
  struct Uartperiphid2 : mmio::Register<Uartperiphid2, mmio::access::RO, AtomicOps> {
    using Designer1 = mmio::Field<Uartperiphid2, 0, 4>;
    using Revision = mmio::Field<Uartperiphid2, 4, 4>;
  };
  struct Uartperiphid3 : mmio::Register<Uartperiphid3, mmio::access::RO, AtomicOps> {
    using Configuration = mmio::Field<Uartperiphid3, 0, 8>;
  };
  struct Uartpcellid0 : mmio::Register<Uartpcellid0, mmio::access::RO, AtomicOps> {
    using Uartpcellid0Field = mmio::Field<Uartpcellid0, 0, 8>;
  };
  struct Uartpcellid1 : mmio::Register<Uartpcellid1, mmio::access::RO, AtomicOps> {
    using Uartpcellid1Field = mmio::Field<Uartpcellid1, 0, 8>;
  };
  struct Uartpcellid2 : mmio::Register<Uartpcellid2, mmio::access::RO, AtomicOps> {
    using Uartpcellid2Field = mmio::Field<Uartpcellid2, 0, 8>;
  };
  struct Uartpcellid3 : mmio::Register<Uartpcellid3, mmio::access::RO, AtomicOps> {
    using Uartpcellid3Field = mmio::Field<Uartpcellid3, 0, 8>;
  };

  Uartdr uartdr;  // 0x0000
  Uartrsr uartrsr;  // 0x0004
  std::uint32_t _pad0[4];
  Uartfr uartfr;  // 0x0018
  std::uint32_t _pad1;
  Uartilpr uartilpr;  // 0x0020
  Uartibrd uartibrd;  // 0x0024
  Uartfbrd uartfbrd;  // 0x0028
  UartlcrH uartlcr_h;  // 0x002c
  Uartcr uartcr;  // 0x0030
  Uartifls uartifls;  // 0x0034
  Uartimsc uartimsc;  // 0x0038
  Uartris uartris;  // 0x003c
  Uartmis uartmis;  // 0x0040
  Uarticr uarticr;  // 0x0044
  Uartdmacr uartdmacr;  // 0x0048
  std::uint32_t _pad2[997];
  Uartperiphid0 uartperiphid0;  // 0x0fe0
  Uartperiphid1 uartperiphid1;  // 0x0fe4
  Uartperiphid2 uartperiphid2;  // 0x0fe8
  Uartperiphid3 uartperiphid3;  // 0x0fec
  Uartpcellid0 uartpcellid0;  // 0x0ff0
  Uartpcellid1 uartpcellid1;  // 0x0ff4
  Uartpcellid2 uartpcellid2;  // 0x0ff8
  Uartpcellid3 uartpcellid3;  // 0x0ffc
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
static_assert(offsetof(HwUart, uartdr) == 0x0000);
static_assert(offsetof(HwUart, uartrsr) == 0x0004);
static_assert(offsetof(HwUart, uartfr) == 0x0018);
static_assert(offsetof(HwUart, uartilpr) == 0x0020);
static_assert(offsetof(HwUart, uartibrd) == 0x0024);
static_assert(offsetof(HwUart, uartfbrd) == 0x0028);
static_assert(offsetof(HwUart, uartlcr_h) == 0x002c);
static_assert(offsetof(HwUart, uartcr) == 0x0030);
static_assert(offsetof(HwUart, uartifls) == 0x0034);
static_assert(offsetof(HwUart, uartimsc) == 0x0038);
static_assert(offsetof(HwUart, uartris) == 0x003c);
static_assert(offsetof(HwUart, uartmis) == 0x0040);
static_assert(offsetof(HwUart, uarticr) == 0x0044);
static_assert(offsetof(HwUart, uartdmacr) == 0x0048);
static_assert(offsetof(HwUart, uartperiphid0) == 0x0fe0);
static_assert(offsetof(HwUart, uartperiphid1) == 0x0fe4);
static_assert(offsetof(HwUart, uartperiphid2) == 0x0fe8);
static_assert(offsetof(HwUart, uartperiphid3) == 0x0fec);
static_assert(offsetof(HwUart, uartpcellid0) == 0x0ff0);
static_assert(offsetof(HwUart, uartpcellid1) == 0x0ff4);
static_assert(offsetof(HwUart, uartpcellid2) == 0x0ff8);
static_assert(offsetof(HwUart, uartpcellid3) == 0x0ffc);

}  // namespace rp2040::regs::svd

#endif
