#ifndef CONSULATE_RP2040_HAL_CLOCKGENERATORS_HPP
#define CONSULATE_RP2040_HAL_CLOCKGENERATORS_HPP

#include <cstdint>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/ClockTypes.hpp"
#include "rp2040/regs/svd/Clocks.hpp"

// The source, the divider and the switch of each clock. Use it through Clocks.

namespace rp2040::hal {

namespace detail {

[[nodiscard]] constexpr bool has_glitchless_mux(ClockId id) noexcept {
  return id == ClockId::Ref || id == ClockId::Sys;
}

}  // namespace detail

template <typename AtomicOps = rp2040::HwAtomicOps>
class ClockGenerators {
 public:
  using Regs = regs::svd::Clocks<AtomicOps>;
  using Slice = typename Regs::ClockSlice;

  constexpr explicit ClockGenerators(Regs& regs) noexcept : regs_(regs) {}

  template <typename WaitFn>
  void configure(ClockId id, std::uint32_t src, std::uint32_t auxsrc, std::uint32_t div_24_8,
                 WaitFn& on_wait) const noexcept {
    using Ctrl = typename Slice::Ctrl;
    auto& slice = regs_.slice(id);
    const bool has_div = (id != ClockId::Peri);

    // If increasing divisor, apply divisor before switching to a potentially faster source.
    if (has_div && div_24_8 > slice.div.read()) {
      slice.div.write_raw(div_24_8);
    }

    if (!detail::has_glitchless_mux(id)) {
      stop_slice(id, slice);
    } else if (src == 1u) {
      // Switch away from aux before changing aux mux so no glitch propagates.
      select_source(slice, 0u, on_wait);
    }

    slice.ctrl.modify(Ctrl::Auxsrc::value(auxsrc));

    if (detail::has_glitchless_mux(id)) {
      select_source(slice, src, on_wait);
    } else {
      slice.ctrl.template set<typename Ctrl::Enable>();
    }

    if (has_div) {
      slice.div.write_raw(div_24_8);
    }
  }

  // For the clocks without a glitchless mux, which never wait.
  void configure_aux(ClockId id, std::uint32_t auxsrc, std::uint32_t div_24_8) const noexcept {
    const auto no_wait = detail::NoOpClockWait{};
    configure(id, 0u, auxsrc, div_24_8, no_wait);
  }

  // Puts a glitchless mux on its first source, away from aux, and waits until only that one is selected.
  template <typename WaitFn>
  void leave_aux(ClockId id, WaitFn& on_wait) const noexcept {
    auto& slice = regs_.slice(id);
    slice.ctrl.modify(Slice::Ctrl::Src::value(0u));
    while (slice.selected.read() != 1u) {
      on_wait();
    }
  }

  void stop(ClockId id) const noexcept { regs_.slice(id).ctrl.template clear<typename Slice::Ctrl::Enable>(); }

 private:
  // Turns a glitchless mux and waits until it has switched.
  template <typename WaitFn>
  static void select_source(Slice& slice, std::uint32_t src, WaitFn& on_wait) noexcept {
    slice.ctrl.modify(Slice::Ctrl::Src::value(src));
    while ((slice.selected.read() & (1u << src)) == 0u) {
      on_wait();
    }
  }

  // Stops a clock without a glitchless mux cleanly, before its aux mux changes.
  static void stop_slice(ClockId id, Slice& slice) noexcept {
    using Enable = typename Slice::Ctrl::Enable;
    const bool was_running = slice.ctrl.template read<Enable>();
    slice.ctrl.template clear<Enable>();
    if (was_running) {
      // The stop takes effect in the generated clock's domain: wait at least 3 of its cycles (pico-sdk does the
      // same). clk_rtc is the slow one: 3 cycles at 46875 Hz are 8000 cycles at 125 MHz.
      detail::spin(id == ClockId::Rtc ? 8192u : 64u);
    }
  }

  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
