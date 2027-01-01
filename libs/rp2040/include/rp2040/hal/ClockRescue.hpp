#ifndef CONSULATE_RP2040_HAL_CLOCKRESCUE_HPP
#define CONSULATE_RP2040_HAL_CLOCKRESCUE_HPP

#include <cstdint>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/ClockGenerators.hpp"
#include "rp2040/hal/ClockTypes.hpp"
#include "rp2040/regs/svd/Clocks.hpp"

// The chip's rescue ("resus") of a stopped clk_sys. Use it through Clocks, which says how.

namespace rp2040::hal {

template <typename AtomicOps = rp2040::HwAtomicOps>
class ClockRescue {
 public:
  using Regs = regs::svd::Clocks<AtomicOps>;

  constexpr explicit ClockRescue(Regs& regs) noexcept : regs_(regs) {}

  void enable(std::uint8_t timeout) const noexcept {
    regs_.inte.template set<typename Regs::Inte::ClkSysResus>();
    regs_.resus.ctrl.write(Ctrl::Timeout::value(timeout), Ctrl::Enable::value(true));
  }

  void disable() const noexcept {
    regs_.resus.ctrl.write_raw(0u);
    regs_.inte.template clear<typename Regs::Inte::ClkSysResus>();
  }

  void force() const noexcept { regs_.resus.ctrl.template set<typename Ctrl::Frce>(); }

  [[nodiscard]] bool rescued() const noexcept {
    return regs_.resus.status.template read<typename Regs::Resus::Status::Resussed>();
  }

  bool recover() const noexcept {
    if (!rescued()) {
      return false;
    }
    const auto no_wait = detail::NoOpClockWait{};
    ClockGenerators<AtomicOps>{regs_}.configure(ClockId::Sys, static_cast<std::uint32_t>(ClkSysSrc::ClkRef),
                                                static_cast<std::uint32_t>(ClkSysAuxSrc::PllSys), 0x100u, no_wait);
    regs_.resus.ctrl.template clear<typename Ctrl::Frce>();
    regs_.resus.ctrl.template set<typename Ctrl::Clear>();
    regs_.resus.ctrl.template clear<typename Ctrl::Clear>();
    return true;
  }

 private:
  using Ctrl = typename Regs::Resus::Ctrl;

  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
