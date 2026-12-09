#ifndef PICO_RP2040_SIO_HPP
#define PICO_RP2040_SIO_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"

// RP2040 Single-Cycle I/O (SIO) GPIO register block matching pico-sdk:
//   - src/rp2040/hardware_regs/include/hardware/regs/sio.h
//   - src/rp2040/hardware_structs/include/hardware/structs/sio.h
//
// Important hardware note: SIO sits on the Cortex-M0+ IOPORT (0xd0000000) and
// does NOT support RP2040's +0x1000/+0x2000/+0x3000 APB atomic aliases.
// Instead, it exposes dedicated single-cycle write-only SET/CLR/XOR registers.
// Modeling gpio_out/gpio_oe with access::Fifo forbids accidental APB alias
// calls while still allowing direct read/write.

namespace rp2040 {

inline constexpr std::uintptr_t kSioBase = 0xd0000000u;

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct SioHw {
  struct Cpuid : mmio::Register<Cpuid, mmio::access::RO, AtomicOps> {};
  struct GpioIn : mmio::Register<GpioIn, mmio::access::RO, AtomicOps> {};
  struct GpioHiIn : mmio::Register<GpioHiIn, mmio::access::RO, AtomicOps> {};

  struct GpioOut : mmio::Register<GpioOut, mmio::access::Fifo, AtomicOps> {};
  struct GpioSet : mmio::Register<GpioSet, mmio::access::WO, AtomicOps> {};
  struct GpioClr : mmio::Register<GpioClr, mmio::access::WO, AtomicOps> {};
  struct GpioTogl : mmio::Register<GpioTogl, mmio::access::WO, AtomicOps> {};

  struct GpioOe : mmio::Register<GpioOe, mmio::access::Fifo, AtomicOps> {};
  struct GpioOeSet : mmio::Register<GpioOeSet, mmio::access::WO, AtomicOps> {};
  struct GpioOeClr : mmio::Register<GpioOeClr, mmio::access::WO, AtomicOps> {};
  struct GpioOeTogl : mmio::Register<GpioOeTogl, mmio::access::WO, AtomicOps> {};

  Cpuid cpuid;              // 0x00
  GpioIn gpio_in;           // 0x04
  GpioHiIn gpio_hi_in;      // 0x08
  std::uint32_t _pad0;      // 0x0c
  GpioOut gpio_out;         // 0x10
  GpioSet gpio_set;         // 0x14
  GpioClr gpio_clr;         // 0x18
  GpioTogl gpio_togl;       // 0x1c
  GpioOe gpio_oe;           // 0x20
  GpioOeSet gpio_oe_set;    // 0x24
  GpioOeClr gpio_oe_clr;    // 0x28
  GpioOeTogl gpio_oe_togl;  // 0x2c

  // Single-cycle atomic GPIO output / OE operations.
  // Under SimulatedRp2040AtomicOps, also mirrors the hardware effect into
  // gpio_out / gpio_oe so host tests observe identical state to silicon.
  void set_out_mask(std::uint32_t mask) noexcept {
    gpio_set.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      gpio_out.write_raw(gpio_out.read() | mask);
    }
  }

  void clr_out_mask(std::uint32_t mask) noexcept {
    gpio_clr.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      gpio_out.write_raw(gpio_out.read() & ~mask);
    }
  }

  void xor_out_mask(std::uint32_t mask) noexcept {
    gpio_togl.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      gpio_out.write_raw(gpio_out.read() ^ mask);
    }
  }

  void set_oe_mask(std::uint32_t mask) noexcept {
    gpio_oe_set.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      gpio_oe.write_raw(gpio_oe.read() | mask);
    }
  }

  void clr_oe_mask(std::uint32_t mask) noexcept {
    gpio_oe_clr.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      gpio_oe.write_raw(gpio_oe.read() & ~mask);
    }
  }

  void xor_oe_mask(std::uint32_t mask) noexcept {
    gpio_oe_togl.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      gpio_oe.write_raw(gpio_oe.read() ^ mask);
    }
  }
};

inline SioHw<mmio::Rp2040AtomicOps>& sio() noexcept {
  return *reinterpret_cast<SioHw<mmio::Rp2040AtomicOps>*>(kSioBase);
}

using HwSio = SioHw<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwSio>);
static_assert(offsetof(HwSio, cpuid) == 0x0000);
static_assert(offsetof(HwSio, gpio_in) == 0x0004);
static_assert(offsetof(HwSio, gpio_hi_in) == 0x0008);
static_assert(offsetof(HwSio, gpio_out) == 0x0010);
static_assert(offsetof(HwSio, gpio_set) == 0x0014);
static_assert(offsetof(HwSio, gpio_clr) == 0x0018);
static_assert(offsetof(HwSio, gpio_togl) == 0x001c);
static_assert(offsetof(HwSio, gpio_oe) == 0x0020);
static_assert(offsetof(HwSio, gpio_oe_set) == 0x0024);
static_assert(offsetof(HwSio, gpio_oe_clr) == 0x0028);
static_assert(offsetof(HwSio, gpio_oe_togl) == 0x002c);

}  // namespace rp2040

#endif
