#ifndef CONSULATE_RP2040_ADDRESSMAP_HPP
#define CONSULATE_RP2040_ADDRESSMAP_HPP

#include <cstdint>

// Binds a register struct to its address. The addresses themselves are generated with the structs (regs/svd/).

namespace rp2040::addr {

// Centralized zero-overhead MMIO binding helper so register headers don't repeat casts.
template <typename RegBlock, std::uintptr_t Base>
inline RegBlock& mmio_at() noexcept {
  return *reinterpret_cast<RegBlock*>(Base);
}

}  // namespace rp2040::addr

#endif
