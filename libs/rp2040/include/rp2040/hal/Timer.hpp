#ifndef CONSULATE_RP2040_HAL_TIMER_HPP
#define CONSULATE_RP2040_HAL_TIMER_HPP

#include <cstdint>
#include <limits>
#include <type_traits>

#include "consulate/time/Chrono.hpp"
#include "drivers/Concepts.hpp"
#include "mmio/Field.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/regs/svd/Timer.hpp"

namespace rp2040::hal {

namespace detail {
struct NoOpWait {
  constexpr void operator()() const noexcept {}
};
}  // namespace detail

// RP2040 1 us Hardware Timer driver with std::chrono support.
template <typename AtomicOps = rp2040::HwAtomicOps>
class Timer {
 public:
  using Regs = regs::svd::Timer<AtomicOps>;

  Timer() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::timer()) {}

  explicit Timer(Regs& regs) noexcept : regs_(regs) {}

  Timer(const Timer&) = delete;
  Timer& operator=(const Timer&) = delete;

  // Low 32 bits of the 1 us timer (wraps every ~71.58 minutes)
  std::uint32_t now_us_32() const noexcept { return regs_.timerawl.read(); }

  // Rollover-safe, dual-core/ISR-safe 64-bit microsecond timestamp
  std::uint64_t now_us() const noexcept {
    std::uint32_t hi = regs_.timerawh.read();
    std::uint32_t lo = 0;
    for (;;) {
      lo = regs_.timerawl.read();
      const std::uint32_t next_hi = regs_.timerawh.read();
      if (hi == next_hi) {
        break;
      }
      hi = next_hi;
    }
    return (static_cast<std::uint64_t>(hi) << 32u) | static_cast<std::uint64_t>(lo);
  }

  std::chrono::microseconds now() const noexcept { return std::chrono::microseconds{now_us()}; }

  bool has_elapsed(std::uint64_t deadline_us) const noexcept { return now_us() >= deadline_us; }

  template <typename OnWait = detail::NoOpWait>
  void busy_wait_until(std::uint64_t target_us, OnWait&& on_wait = {}) const noexcept {
    const auto hi_target = static_cast<std::uint32_t>(target_us >> 32u);
    const auto lo_target = static_cast<std::uint32_t>(target_us);

    std::uint32_t hi = regs_.timerawh.read();
    while (hi < hi_target) {
      on_wait();
      hi = regs_.timerawh.read();
    }
    while (hi == hi_target && regs_.timerawl.read() < lo_target) {
      on_wait();
      hi = regs_.timerawh.read();
    }
  }

  template <typename OnWait = detail::NoOpWait>
  void busy_wait_us(std::uint64_t delay_us, OnWait&& on_wait = {}) const noexcept {
    if (delay_us == 0u) {
      return;
    }
    // Fast 32-bit path for delays < 2^31 us (~35.7 minutes), matching pico-sdk
    if (delay_us <= 0x7fffffffu) {
      const std::uint32_t start = regs_.timerawl.read();
      const auto delta = static_cast<std::uint32_t>(delay_us);
      while (static_cast<std::uint32_t>(regs_.timerawl.read() - start) < delta) {
        on_wait();
      }
      return;
    }

    const std::uint64_t base = now_us();
    const std::uint64_t target = (base > std::numeric_limits<std::uint64_t>::max() - delay_us)
                                     ? std::numeric_limits<std::uint64_t>::max()
                                     : base + delay_us;
    busy_wait_until(target, on_wait);
  }

  template <typename Rep, typename Period, typename OnWait = detail::NoOpWait>
  void busy_wait(std::chrono::duration<Rep, Period> duration, OnWait&& on_wait = {}) const noexcept {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    if (us > 0) {
      busy_wait_us(static_cast<std::uint64_t>(us), on_wait);
    }
  }

  // Hardware alarm control (AlarmNum = 0..3)
  template <unsigned AlarmNum>
  void arm_alarm(std::uint32_t target_low_us) noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    regs_.alarm[AlarmNum].write_raw(target_low_us);
  }

  template <unsigned AlarmNum, typename Rep, typename Period>
  void arm_alarm_in(std::chrono::duration<Rep, Period> delay) noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(delay).count();
    const std::uint32_t delta = (us > 0) ? static_cast<std::uint32_t>(us) : 0u;
    arm_alarm<AlarmNum>(now_us_32() + delta);
  }

  template <unsigned AlarmNum>
  void disarm_alarm() noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    regs_.armed.template clear_flags<mmio::FlagField<typename Regs::Armed, AlarmNum>>();
  }

  template <unsigned AlarmNum>
  bool is_alarm_armed() const noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    return regs_.armed.template read<mmio::FlagField<typename Regs::Armed, AlarmNum>>();
  }

  template <unsigned AlarmNum>
  void enable_alarm_irq() noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    regs_.inte.template set<mmio::FlagField<typename Regs::Inte, AlarmNum>>();
  }

  template <unsigned AlarmNum>
  void disable_alarm_irq() noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    regs_.inte.template clear<mmio::FlagField<typename Regs::Inte, AlarmNum>>();
  }

  template <unsigned AlarmNum>
  void clear_alarm_irq() noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    regs_.intr.template clear_flags<mmio::FlagField<typename Regs::Intr, AlarmNum>>();
  }

  // Forces (or releases) the alarm interrupt through TIMER INTF regardless of the counter. A forced interrupt stays
  // pending until force_alarm_irq<N>(false); the usual clear_alarm_irq<N>() does not release it.
  template <unsigned AlarmNum>
  void force_alarm_irq(bool forced) noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    if (forced) {
      regs_.intf.template set<mmio::FlagField<typename Regs::Intf, AlarmNum>>();
    } else {
      regs_.intf.template clear<mmio::FlagField<typename Regs::Intf, AlarmNum>>();
    }
  }

  template <unsigned AlarmNum>
  bool is_alarm_irq_pending() const noexcept {
    static_assert(AlarmNum < regs::kNumTimerAlarms, "RP2040 Timer only has alarms 0..3!");
    return regs_.ints.template read<mmio::FlagField<typename Regs::Ints, AlarmNum>>();
  }

  void set_paused(bool paused) noexcept { regs_.pause.modify(Regs::Pause::Value::value(paused)); }

  void set_debug_pause(bool core0, bool core1) noexcept {
    regs_.dbgpause.modify(Regs::Dbgpause::Dbg0::value(core0), Regs::Dbgpause::Dbg1::value(core1));
  }

  Regs& regs() noexcept { return regs_; }
  const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

static_assert(drivers::DelayTimer<Timer<rp2040::HwAtomicOps>>);

// std::chrono TrivialClock backed directly by RP2040's 1 us hardware timer.
struct SteadyClock {
  using rep = std::int64_t;
  using period = std::micro;
  using duration = std::chrono::microseconds;
  using time_point = std::chrono::time_point<SteadyClock>;
  static constexpr bool is_steady = true;

  static time_point now() noexcept {
    const Timer<rp2040::HwAtomicOps> t;
    return time_point{duration{static_cast<rep>(t.now_us())}};
  }
};

}  // namespace rp2040::hal

#endif
