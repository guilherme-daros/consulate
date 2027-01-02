#ifndef CONSULATE_RP2040_HAL_XIPCACHE_HPP
#define CONSULATE_RP2040_HAL_XIPCACHE_HPP

#include <cstdint>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/regs/svd/XipCtrl.hpp"

namespace rp2040::hal {

namespace detail {

// What follows, instructions included, sees the cache as it is now.
inline void cache_barrier() noexcept {
#if defined(__arm__)
  asm volatile("dsb\n\tisb" ::: "memory");
#endif
}

// Reading the register back holds the bus until the flush is done.
template <typename AtomicOps>
[[gnu::always_inline]] inline void flush_and_wait(regs::svd::XipCtrl<AtomicOps>& regs) noexcept {
  regs.flush.clear_flags_mask(1u);
  static_cast<void>(regs.flush.read());
  cache_barrier();
}

// In RAM: code in flash would be read through the cache that is being flushed.
[[gnu::noinline, gnu::section(".time_critical.xip_cache.flush")]] inline void flush_in_sram(
    regs::svd::XipCtrl<rp2040::HwAtomicOps>& regs) noexcept {
  flush_and_wait(regs);
}

}  // namespace detail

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

// The 16 KB cache in front of the flash, and its counters. The hit rate says how well a loop fits. A cache line is 8
// bytes, but each half is valid on its own: a miss reads 4 bytes, and the other half of the line misses too.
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
    if constexpr (std::is_same_v<AtomicOps, rp2040::HwAtomicOps>) {
      detail::flush_in_sram(regs_);
    } else {
      detail::flush_and_wait(regs_);
    }
  }

  // Forgets the 8 bytes of flash that `address` is in. Writing to the cached address does that, for each half of the
  // line on its own; the flash itself does not change. Does nothing for an address outside flash, which is not in the
  // cache.
  void invalidate(const void* address) const noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
  {
    if (const auto line = cache_line(reinterpret_cast<std::uintptr_t>(address)); line != 0u) {
      auto* halves = reinterpret_cast<volatile std::uint32_t*>(line);
      halves[0] = 0u;
      halves[1] = 0u;
      detail::cache_barrier();
    }
  }

  // The cached address of the 8 bytes that `address` is in, 0 if it is not in flash. Flash is at 0x10000000 and again,
  // read past the cache or without filling it, at 0x11000000, 0x12000000 and 0x13000000. A write there faults.
  [[nodiscard]] static constexpr std::uintptr_t cache_line(std::uintptr_t address) noexcept {
    return (address >> 26u) == (0x10000000u >> 26u) ? (address & ~std::uintptr_t{0x03000007u}) : 0u;
  }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
