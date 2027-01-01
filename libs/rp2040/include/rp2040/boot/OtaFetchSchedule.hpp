#ifndef CONSULATE_RP2040_BOOT_OTA_FETCH_SCHEDULE_HPP
#define CONSULATE_RP2040_BOOT_OTA_FETCH_SCHEDULE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

// When OtaFetcher looks or tries again, and when it has tried often enough.

namespace rp2040::boot::detail {

class OtaFetchSchedule {
 public:
  static constexpr std::uint64_t kPeriodUs = 3'600'000'000u;
  static constexpr std::uint64_t kFirstDelayUs = 5'000'000u;
  static constexpr std::uint64_t kLongestDelayUs = 300'000'000u;
  static constexpr std::uint32_t kMaxTries = 8u;

  [[nodiscard]] bool is_waiting() const noexcept { return is_waiting_; }
  [[nodiscard]] bool is_due(std::uint64_t now_us) const noexcept { return now_us >= due_us_; }
  // How long after a failure the next try is.
  [[nodiscard]] std::uint64_t delay_us() const noexcept { return delay_us_; }

  void wait_until(std::uint64_t due_us) noexcept {
    due_us_ = due_us;
    is_waiting_ = true;
  }

  // Of a wait, if there is one.
  void set_due(std::uint64_t due_us) noexcept { due_us_ = due_us; }
  void end_wait() noexcept { is_waiting_ = false; }

  void begin_look() noexcept {
    tries_ = 0u;
    has_started_over_ = false;
  }

  void begin_try() noexcept { brought_ = 0u; }

  // Bytes of the image have arrived.
  void count(std::size_t bytes, std::uint32_t image_size) noexcept {
    brought_ += static_cast<std::uint32_t>(bytes);
    if (brought_ >= image_size / 16u) {
      tries_ = 0u;  // it gets on
    }
  }

  // After a try that failed: waits for the next one. False if that was the last.
  [[nodiscard]] bool wait_for_retry(std::uint64_t now_us) noexcept {
    if (++tries_ >= kMaxTries) {
      return false;
    }
    delay_us_ = std::min(kFirstDelayUs << (tries_ - 1u), kLongestDelayUs);
    wait_until(now_us + delay_us_);
    return true;
  }

  // Once in each look: every time costs the slot an erase, and whoever is in between could do this without end.
  [[nodiscard]] bool may_start_over() noexcept { return !std::exchange(has_started_over_, true); }

 private:
  bool is_waiting_ = true;
  bool has_started_over_ = false;
  std::uint64_t due_us_ = 0u;
  std::uint64_t delay_us_ = 0u;
  std::uint32_t tries_ = 0u;
  std::uint32_t brought_ = 0u;  // of the image, by this try
};

}  // namespace rp2040::boot::detail

#endif
