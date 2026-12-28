#ifndef CONSULATE_RP2040_HAL_XIPCACHE_HPP
#define CONSULATE_RP2040_HAL_XIPCACHE_HPP

#include <cstdint>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/regs/svd/XipCtrl.hpp"

namespace rp2040::hal {

// What the flash cache did since reset_counters(). Both numbers stop at 0xffffffff instead of wrapping.
struct XipCounts {
  std::uint32_t hits = 0u;
  std::uint32_t accesses = 0u;

  [[nodiscard]] constexpr std::uint32_t misses() const noexcept { return accesses - hits; }

  // 1000 when nothing was read: nothing missed.
  [[nodiscard]] constexpr std::uint32_t hit_permille() const noexcept {
    return accesses == 0u ? 1000u : static_cast<std::uint32_t>(std::uint64_t{hits} * 1000u / accesses);
  }
};

// The 16 KB cache in front of the flash, and its counters. Code and constants are read through it 8 bytes at a time, so
// the hit rate says how well a loop fits.
//
// The counters see every read of flash, by both cores and by DMA, including the code that reads the counters. For exact
// numbers measure from a function in RAM with interrupts disabled, and give it [[gnu::flatten]] so that the calls below
// are in RAM too (demo/counters does).
template <typename AtomicOps = rp2040::HwAtomicOps>
class XipCache {
 public:
  using Regs = regs::svd::XipCtrl<AtomicOps>;

  XipCache() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::xipctrl()) {}

  explicit XipCache(Regs& regs) noexcept : regs_(regs) {}

  void reset_counters() const noexcept {
    regs_.ctr_acc.clear_flags_mask(1u);  // any value clears
    regs_.ctr_hit.clear_flags_mask(1u);
  }

  // Hits first: a read of flash between the two makes a hit look like a miss, never more hits than accesses.
  [[nodiscard]] std::uint32_t hits() const noexcept { return regs_.ctr_hit.read(); }
  [[nodiscard]] std::uint32_t accesses() const noexcept { return regs_.ctr_acc.read(); }
  [[nodiscard]] XipCounts counts() const noexcept {
    const auto hit = hits();
    return {.hits = hit, .accesses = accesses()};
  }

  // Forgets everything in the cache, and waits until it has.
  void flush() const noexcept {
    regs_.flush.clear_flags_mask(1u);
    while (!regs_.stat.template read<typename Regs::Stat::FlushReady>()) {
    }
  }

  // Forgets the 8 bytes of flash that `address` is in. Writing to the cached address does that; the flash itself does
  // not change.
  void invalidate(const void* address) const noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  {
    *reinterpret_cast<volatile std::uint32_t*>(reinterpret_cast<std::uintptr_t>(address) & ~std::uintptr_t{7u}) = 0u;
  }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
