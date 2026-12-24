#ifndef CONSULATE_RP2040_REGS_TYPES_SIO_HPP
#define CONSULATE_RP2040_REGS_TYPES_SIO_HPP

#include <cstdint>
#include <type_traits>
#include "mmio/AtomicOps.hpp"

// SIO sits on the IOPORT and has no APB atomic aliases: it has SET/CLR/XOR registers instead. These helpers write them,
// and on the host also mirror the effect into gpio_out / gpio_oe, which the silicon would do.

namespace rp2040::regs {

// Mixed into svd::Sio.
template <typename Derived, typename AtomicOps>
struct SioGpioOps {
  void set_out_mask(std::uint32_t mask) noexcept {
    self().gpio_out_set.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      self().gpio_out.write_raw(self().gpio_out.read() | mask);
    }
  }

  void clr_out_mask(std::uint32_t mask) noexcept {
    self().gpio_out_clr.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      self().gpio_out.write_raw(self().gpio_out.read() & ~mask);
    }
  }

  void xor_out_mask(std::uint32_t mask) noexcept {
    self().gpio_out_xor.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      self().gpio_out.write_raw(self().gpio_out.read() ^ mask);
    }
  }

  void set_oe_mask(std::uint32_t mask) noexcept {
    self().gpio_oe_set.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      self().gpio_oe.write_raw(self().gpio_oe.read() | mask);
    }
  }

  void clr_oe_mask(std::uint32_t mask) noexcept {
    self().gpio_oe_clr.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      self().gpio_oe.write_raw(self().gpio_oe.read() & ~mask);
    }
  }

  void xor_oe_mask(std::uint32_t mask) noexcept {
    self().gpio_oe_xor.write_raw(mask);
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      self().gpio_oe.write_raw(self().gpio_oe.read() ^ mask);
    }
  }

 private:
  [[nodiscard]] Derived& self() noexcept { return static_cast<Derived&>(*this); }
};

}  // namespace rp2040::regs

#endif
