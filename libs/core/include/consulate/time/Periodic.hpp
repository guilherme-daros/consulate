#ifndef CONSULATE_TIME_PERIODIC_HPP
#define CONSULATE_TIME_PERIODIC_HPP

#include <cstdint>

#include "consulate/time/Chrono.hpp"

// Zero-heap, chip-agnostic "every N microseconds" helper for polling main loops.
//
// Replaces hand-rolled `next_x_us` / `last_x_us` bookkeeping:
//
//   auto heartbeat = time::Periodic{1s, timer.now_us()};
//   while (true) {
//     if (heartbeat.due(timer.now_us())) { led.toggle(); }
//   }
//
// It only needs a timestamp, never a hardware timer, so it works on any clock (and with a fake clock in host tests).
//
// Semantics of due(now_us):
//   - Fires at most once per call; the first deadline is `start + period`.
//   - Fixed rate: the next deadline advances from the previous deadline, not from `now`, so loop latency does not
//     accumulate as drift.
//   - No bursts: if the loop stalled for more than one period, the deadline resynchronizes to `now + period`
//     instead of firing on every pass until it catches up.
//   - Uses no division, so it stays cheap on small cores (no 64-bit software divide).

namespace consulate::time {

class Periodic {
 public:
  constexpr Periodic() noexcept = default;

  // First deadline is `now_us + period_us`. A period of 0 is due on every call.
  constexpr Periodic(std::uint64_t period_us, std::uint64_t now_us) noexcept
      : period_us_(period_us), next_us_(now_us + period_us) {}

  template <typename Rep, typename Ratio>
  constexpr Periodic(std::chrono::duration<Rep, Ratio> period, std::uint64_t now_us) noexcept
      : Periodic(to_us(period), now_us) {}

  // True (once) when `now_us` has reached the current deadline; then schedules the next one.
  [[nodiscard]] constexpr bool due(std::uint64_t now_us) noexcept {
    if (now_us < next_us_) {
      return false;
    }
    next_us_ += period_us_;
    if (next_us_ <= now_us) {
      // Stalled for more than one period (or period == 0): resynchronize instead of bursting.
      next_us_ = now_us + period_us_;
    }
    return true;
  }

  // Restarts the interval: the next deadline becomes `now_us + period`.
  constexpr void restart(std::uint64_t now_us) noexcept { next_us_ = now_us + period_us_; }

  // Changes the period; the current deadline is kept and the new period applies from the next one.
  constexpr void set_period(std::uint64_t period_us) noexcept { period_us_ = period_us; }

  template <typename Rep, typename Ratio>
  constexpr void set_period(std::chrono::duration<Rep, Ratio> period) noexcept {
    set_period(to_us(period));
  }

  [[nodiscard]] constexpr std::uint64_t period_us() const noexcept { return period_us_; }
  [[nodiscard]] constexpr std::uint64_t next_deadline_us() const noexcept { return next_us_; }

 private:
  template <typename Rep, typename Ratio>
  [[nodiscard]] static constexpr std::uint64_t to_us(std::chrono::duration<Rep, Ratio> period) noexcept {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(period).count();
    return us > 0 ? static_cast<std::uint64_t>(us) : 0u;
  }

  std::uint64_t period_us_ = 0u;
  std::uint64_t next_us_ = 0u;
};

}  // namespace consulate::time

#endif
