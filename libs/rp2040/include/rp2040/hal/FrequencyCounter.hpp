#ifndef CONSULATE_RP2040_HAL_FREQUENCYCOUNTER_HPP
#define CONSULATE_RP2040_HAL_FREQUENCYCOUNTER_HPP

#include <cstdint>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/ClockTypes.hpp"
#include "rp2040/regs/svd/Clocks.hpp"

// The hardware frequency counter, FC0. Use it through Clocks.

namespace rp2040::hal {

template <typename AtomicOps = rp2040::HwAtomicOps>
class FrequencyCounter {
 public:
  using Regs = regs::svd::Clocks<AtomicOps>;

  constexpr explicit FrequencyCounter(Regs& regs) noexcept : regs_(regs) {}

  // See Clocks::measure_khz for when `on_wait` ends it.
  template <typename WaitFn>
  [[nodiscard]] std::uint32_t measure_khz(Fc0Src src, std::uint32_t ref_khz, std::uint32_t interval,
                                          WaitFn& on_wait) const noexcept {
    using FcStatus = typename Regs::FreqCounter::Status;
    using FcResult = typename Regs::FreqCounter::Result;

    while (regs_.fc0.status.template read<typename FcStatus::Running>()) {
      if (!detail::keep_waiting(on_wait)) {
        return 0u;
      }
    }
    regs_.fc0.ref_khz.write_raw(ref_khz);
    regs_.fc0.interval.write_raw(interval);
    regs_.fc0.min_khz.write_raw(0u);
    regs_.fc0.max_khz.write_raw(0x01ffffffu);
    regs_.fc0.src.write(Regs::FreqCounter::Src::Value::value(src));

    while (!regs_.fc0.status.template read<typename FcStatus::Done>()) {
      if (!detail::keep_waiting(on_wait)) {
        // Counts a clock that always runs instead, so that it ends and the counter is free again.
        regs_.fc0.src.write(Regs::FreqCounter::Src::Value::value(Fc0Src::ClkRef));
        return 0u;
      }
    }
    return regs_.fc0.result.template read<typename FcResult::Khz>();
  }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
