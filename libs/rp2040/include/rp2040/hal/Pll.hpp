#ifndef CONSULATE_RP2040_HAL_PLL_HPP
#define CONSULATE_RP2040_HAL_PLL_HPP

#include <cstdint>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/PllConfig.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/regs/svd/Pll.hpp"
#include "rp2040/regs/svd/Resets.hpp"

// One of the two PLLs, PLL_SYS or PLL_USB. Use it through Clocks.

namespace rp2040::hal {

namespace detail {

// What a PLL puts out now, from its registers. 0 if it is off.
template <typename AtomicOps>
[[nodiscard]] std::uint32_t pll_output_hz(const regs::svd::Pll<AtomicOps>& pll, std::uint32_t xosc_hz) noexcept {
  using PllRegs = regs::svd::Pll<AtomicOps>;
  using Cs = typename PllRegs::Cs;
  using Pwr = typename PllRegs::Pwr;
  using FbDiv = typename PllRegs::FbdivInt;
  using Prim = typename PllRegs::Prim;

  if (pll.pwr.template read<typename Pwr::Pd>() || pll.pwr.template read<typename Pwr::Vcopd>() ||
      pll.pwr.template read<typename Pwr::Postdivpd>()) {
    return 0u;
  }
  const std::uint32_t refdiv = pll.cs.template read<typename Cs::Refdiv>();
  const std::uint32_t fbdiv = pll.fbdiv_int.template read<typename FbDiv::Value>();
  const std::uint32_t pd1 = pll.prim.template read<typename Prim::Postdiv1>();
  const std::uint32_t pd2 = pll.prim.template read<typename Prim::Postdiv2>();
  if (refdiv == 0u || pd1 == 0u || pd2 == 0u) {
    return 0u;
  }
  const std::uint64_t vco = (static_cast<std::uint64_t>(xosc_hz) / refdiv) * fbdiv;
  return static_cast<std::uint32_t>(vco / (static_cast<std::uint64_t>(pd1) * pd2));
}

}  // namespace detail

template <typename AtomicOps = rp2040::HwAtomicOps>
class Pll {
 public:
  using Regs = regs::svd::Pll<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;

  constexpr Pll(Regs& pll_regs, ResetsRegs& resets_regs, ResetBlock reset_block) noexcept
      : regs_(pll_regs), resets_(resets_regs), reset_block_(reset_block) {}

  // False, with nothing changed, if `cfg` breaks a limit of the datasheet.
  template <typename WaitFn>
  bool try_configure(const PllConfig& cfg, WaitFn& on_wait) const noexcept {
    if (!cfg.is_valid()) {
      return false;
    }
    configure(cfg, on_wait);
    return true;
  }

  // `cfg` has to be valid.
  template <typename WaitFn>
  void configure(const PllConfig& cfg, WaitFn& on_wait) const noexcept {
    using Cs = typename Regs::Cs;
    using Pwr = typename Regs::Pwr;
    using Prim = typename Regs::Prim;

    if (runs_with(cfg)) {
      return;
    }

    resets_.reset_unreset_block_blocking(reset_block_, on_wait);

    // Load VCO dividers before powering on VCO.
    regs_.cs.write(Cs::Refdiv::value(cfg.refdiv));
    regs_.fbdiv_int.write(Regs::FbdivInt::Value::value(cfg.fbdiv));

    // Power up main PLL and VCO (keep post-dividers powered down until locked).
    regs_.pwr.template clear<typename Pwr::Pd, typename Pwr::Vcopd>();

    while (!regs_.cs.template read<typename Cs::Lock>()) {
      on_wait();
    }

    // Configure post-dividers and enable post-divider output.
    regs_.prim.write(Prim::Postdiv1::value(cfg.postdiv1), Prim::Postdiv2::value(cfg.postdiv2));
    regs_.pwr.template clear<typename Pwr::Postdivpd>();
  }

  void deinit() const noexcept {
    using Pwr = typename Regs::Pwr;
    regs_.pwr.template set<typename Pwr::Pd, typename Pwr::Dsmpd, typename Pwr::Postdivpd, typename Pwr::Vcopd>();
  }

 private:
  // Whether the PLL is already out of reset and locked with these dividers.
  // Checking is_reset_done() first avoids a BusFault on cold boot when PLLs are held in reset.
  [[nodiscard]] bool runs_with(const PllConfig& cfg) const noexcept {
    using Cs = typename Regs::Cs;
    using Prim = typename Regs::Prim;
    return resets_.is_reset_done(reset_block_) && regs_.cs.template read<typename Cs::Lock>() &&
           regs_.cs.template read<typename Cs::Refdiv>() == cfg.refdiv &&
           regs_.fbdiv_int.template read<typename Regs::FbdivInt::Value>() == cfg.fbdiv &&
           regs_.prim.template read<typename Prim::Postdiv1>() == cfg.postdiv1 &&
           regs_.prim.template read<typename Prim::Postdiv2>() == cfg.postdiv2;
  }

  Regs& regs_;
  Resets<AtomicOps> resets_;
  ResetBlock reset_block_;
};

}  // namespace rp2040::hal

#endif
