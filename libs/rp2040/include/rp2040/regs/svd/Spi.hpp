#ifndef CONSULATE_RP2040_REGS_SVD_SPI_HPP
#define CONSULATE_RP2040_REGS_SVD_SPI_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: SPI0

namespace rp2040::regs::svd {

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Spi {
  struct Sspcr0 : mmio::Register<Sspcr0, mmio::access::RW, AtomicOps> {
    using Dss = mmio::Field<Sspcr0, 0, 4>;
    using Frf = mmio::Field<Sspcr0, 4, 2>;
    using Spo = mmio::FlagField<Sspcr0, 6>;
    using Sph = mmio::FlagField<Sspcr0, 7>;
    using Scr = mmio::Field<Sspcr0, 8, 8>;
  };
  struct Sspcr1 : mmio::Register<Sspcr1, mmio::access::RW, AtomicOps> {
    using Lbm = mmio::FlagField<Sspcr1, 0>;
    using Sse = mmio::FlagField<Sspcr1, 1>;
    using Ms = mmio::FlagField<Sspcr1, 2>;
    using Sod = mmio::FlagField<Sspcr1, 3>;
  };
  struct Sspdr : mmio::Register<Sspdr, mmio::access::Fifo, AtomicOps> {
    using Data = mmio::Field<Sspdr, 0, 16>;
  };
  struct Sspsr : mmio::Register<Sspsr, mmio::access::RO, AtomicOps> {
    using Tfe = mmio::FlagField<Sspsr, 0>;
    using Tnf = mmio::FlagField<Sspsr, 1>;
    using Rne = mmio::FlagField<Sspsr, 2>;
    using Rff = mmio::FlagField<Sspsr, 3>;
    using Bsy = mmio::FlagField<Sspsr, 4>;
  };
  struct Sspcpsr : mmio::Register<Sspcpsr, mmio::access::RW, AtomicOps> {
    using Cpsdvsr = mmio::Field<Sspcpsr, 0, 8>;
  };
  struct Sspimsc : mmio::Register<Sspimsc, mmio::access::RW, AtomicOps> {
    using Rorim = mmio::FlagField<Sspimsc, 0>;
    using Rtim = mmio::FlagField<Sspimsc, 1>;
    using Rxim = mmio::FlagField<Sspimsc, 2>;
    using Txim = mmio::FlagField<Sspimsc, 3>;
  };
  struct Sspris : mmio::Register<Sspris, mmio::access::RO, AtomicOps> {
    using Rorris = mmio::FlagField<Sspris, 0>;
    using Rtris = mmio::FlagField<Sspris, 1>;
    using Rxris = mmio::FlagField<Sspris, 2>;
    using Txris = mmio::FlagField<Sspris, 3>;
  };
  struct Sspmis : mmio::Register<Sspmis, mmio::access::RO, AtomicOps> {
    using Rormis = mmio::FlagField<Sspmis, 0>;
    using Rtmis = mmio::FlagField<Sspmis, 1>;
    using Rxmis = mmio::FlagField<Sspmis, 2>;
    using Txmis = mmio::FlagField<Sspmis, 3>;
  };
  struct Sspicr : mmio::Register<Sspicr, mmio::access::RW1C, AtomicOps> {
    using Roric = mmio::FlagField<Sspicr, 0>;
    using Rtic = mmio::FlagField<Sspicr, 1>;
  };
  struct Sspdmacr : mmio::Register<Sspdmacr, mmio::access::RW, AtomicOps> {
    using Rxdmae = mmio::FlagField<Sspdmacr, 0>;
    using Txdmae = mmio::FlagField<Sspdmacr, 1>;
  };
  struct Sspperiphid0 : mmio::Register<Sspperiphid0, mmio::access::RO, AtomicOps> {
    using Partnumber0 = mmio::Field<Sspperiphid0, 0, 8>;
  };
  struct Sspperiphid1 : mmio::Register<Sspperiphid1, mmio::access::RO, AtomicOps> {
    using Partnumber1 = mmio::Field<Sspperiphid1, 0, 4>;
    using Designer0 = mmio::Field<Sspperiphid1, 4, 4>;
  };
  struct Sspperiphid2 : mmio::Register<Sspperiphid2, mmio::access::RO, AtomicOps> {
    using Designer1 = mmio::Field<Sspperiphid2, 0, 4>;
    using Revision = mmio::Field<Sspperiphid2, 4, 4>;
  };
  struct Sspperiphid3 : mmio::Register<Sspperiphid3, mmio::access::RO, AtomicOps> {
    using Configuration = mmio::Field<Sspperiphid3, 0, 8>;
  };
  struct Ssppcellid0 : mmio::Register<Ssppcellid0, mmio::access::RO, AtomicOps> {
    using Ssppcellid0Field = mmio::Field<Ssppcellid0, 0, 8>;
  };
  struct Ssppcellid1 : mmio::Register<Ssppcellid1, mmio::access::RO, AtomicOps> {
    using Ssppcellid1Field = mmio::Field<Ssppcellid1, 0, 8>;
  };
  struct Ssppcellid2 : mmio::Register<Ssppcellid2, mmio::access::RO, AtomicOps> {
    using Ssppcellid2Field = mmio::Field<Ssppcellid2, 0, 8>;
  };
  struct Ssppcellid3 : mmio::Register<Ssppcellid3, mmio::access::RO, AtomicOps> {
    using Ssppcellid3Field = mmio::Field<Ssppcellid3, 0, 8>;
  };

  Sspcr0 sspcr0;  // 0x0000
  Sspcr1 sspcr1;  // 0x0004
  Sspdr sspdr;  // 0x0008
  Sspsr sspsr;  // 0x000c
  Sspcpsr sspcpsr;  // 0x0010
  Sspimsc sspimsc;  // 0x0014
  Sspris sspris;  // 0x0018
  Sspmis sspmis;  // 0x001c
  Sspicr sspicr;  // 0x0020
  Sspdmacr sspdmacr;  // 0x0024
  std::uint32_t _pad0[1006];
  Sspperiphid0 sspperiphid0;  // 0x0fe0
  Sspperiphid1 sspperiphid1;  // 0x0fe4
  Sspperiphid2 sspperiphid2;  // 0x0fe8
  Sspperiphid3 sspperiphid3;  // 0x0fec
  Ssppcellid0 ssppcellid0;  // 0x0ff0
  Ssppcellid1 ssppcellid1;  // 0x0ff4
  Ssppcellid2 ssppcellid2;  // 0x0ff8
  Ssppcellid3 ssppcellid3;  // 0x0ffc
};

inline constexpr std::uintptr_t kSpi0Base = 0x4003c000u;
inline constexpr std::uintptr_t kSpi1Base = 0x40040000u;

template <unsigned Index>
inline Spi<mmio::Rp2040AtomicOps>& spi() noexcept {
  static_assert(Index < 2u, "Invalid Spi instance index");
  if constexpr (Index == 0u) {
    return addr::mmio_at<Spi<mmio::Rp2040AtomicOps>, kSpi0Base>();
  } else if constexpr (Index == 1u) {
    return addr::mmio_at<Spi<mmio::Rp2040AtomicOps>, kSpi1Base>();
  }
}

using HwSpi = Spi<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwSpi>);
static_assert(sizeof(HwSpi) == 0x1000);
static_assert(offsetof(HwSpi, sspcr0) == 0x0000);
static_assert(offsetof(HwSpi, sspcr1) == 0x0004);
static_assert(offsetof(HwSpi, sspdr) == 0x0008);
static_assert(offsetof(HwSpi, sspsr) == 0x000c);
static_assert(offsetof(HwSpi, sspcpsr) == 0x0010);
static_assert(offsetof(HwSpi, sspimsc) == 0x0014);
static_assert(offsetof(HwSpi, sspris) == 0x0018);
static_assert(offsetof(HwSpi, sspmis) == 0x001c);
static_assert(offsetof(HwSpi, sspicr) == 0x0020);
static_assert(offsetof(HwSpi, sspdmacr) == 0x0024);
static_assert(offsetof(HwSpi, sspperiphid0) == 0x0fe0);
static_assert(offsetof(HwSpi, sspperiphid1) == 0x0fe4);
static_assert(offsetof(HwSpi, sspperiphid2) == 0x0fe8);
static_assert(offsetof(HwSpi, sspperiphid3) == 0x0fec);
static_assert(offsetof(HwSpi, ssppcellid0) == 0x0ff0);
static_assert(offsetof(HwSpi, ssppcellid1) == 0x0ff4);
static_assert(offsetof(HwSpi, ssppcellid2) == 0x0ff8);
static_assert(offsetof(HwSpi, ssppcellid3) == 0x0ffc);

}  // namespace rp2040::regs::svd

#endif
