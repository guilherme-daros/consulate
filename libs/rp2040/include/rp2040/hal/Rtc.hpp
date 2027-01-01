#ifndef CONSULATE_RP2040_HAL_RTC_HPP
#define CONSULATE_RP2040_HAL_RTC_HPP

#include <cstdint>
#include <expected>
#include <optional>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/regs/svd/Rtc.hpp"
#include "rp2040/regs/types/Resets.hpp"

// RP2040 Real-Time Clock (RTC) HAL driver built on SVD regs::svd::Rtc (zero pico-sdk).
//
// Expects CLK_RTC to be running (Clocks::init_default_125mhz() configures CLK_RTC = 46,875 Hz).
// Enforces the RP2040 datasheet requirement that RTC_0 is always read before RTC_1 so the
// hardware shadow latch returns a tear-free date+time snapshot.

namespace rp2040::hal {

inline constexpr std::uint32_t kDefaultClkRtcHz = 46'875u;  // 48 MHz PLL_USB / 1024

enum class RtcError : std::uint8_t {
  InvalidClockFreq,
  InvalidDateTime,
  NotRunning,
};

struct DateTime {
  std::uint16_t year = 2026u;  // 0..4095
  std::uint8_t month = 1u;     // 1..12
  std::uint8_t day = 1u;       // 1..31
  std::uint8_t dotw = 0u;      // 0 = Sunday .. 6 = Saturday
  std::uint8_t hour = 0u;      // 0..23
  std::uint8_t min = 0u;       // 0..59
  std::uint8_t sec = 0u;       // 0..59

  [[nodiscard]] constexpr bool is_valid() const noexcept {
    return (year <= 4095u) && (month >= 1u && month <= 12u) && (day >= 1u && day <= 31u) && (dotw <= 6u) &&
           (hour <= 23u) && (min <= 59u) && (sec <= 59u);
  }

  constexpr bool operator==(const DateTime&) const noexcept = default;
};

// Alarm match specification: leave any field as std::nullopt to act as a wildcard ("match any").
// If any field is std::nullopt, the alarm is repeating.
struct RtcAlarm {
  std::optional<std::uint16_t> year{};
  std::optional<std::uint8_t> month{};
  std::optional<std::uint8_t> day{};
  std::optional<std::uint8_t> dotw{};
  std::optional<std::uint8_t> hour{};
  std::optional<std::uint8_t> min{};
  std::optional<std::uint8_t> sec{};

  // True for a wildcard too.
  template <typename T>
  [[nodiscard]] static constexpr bool in_field(std::optional<T> value, unsigned lowest, unsigned highest) noexcept {
    return !value || (*value >= lowest && *value <= highest);
  }

  [[nodiscard]] constexpr bool is_valid() const noexcept {
    return in_field(year, 0u, 4095u) && in_field(month, 1u, 12u) && in_field(day, 1u, 31u) && in_field(dotw, 0u, 6u) &&
           in_field(hour, 0u, 23u) && in_field(min, 0u, 59u) && in_field(sec, 0u, 59u) && has_field();
  }

  [[nodiscard]] constexpr bool has_field() const noexcept { return year || month || day || dotw || hour || min || sec; }

  [[nodiscard]] constexpr bool repeats() const noexcept {
    return !year || !month || !day || !dotw || !hour || !min || !sec;
  }
};

namespace rtc_detail {

struct NoOpRtcWait {
  constexpr void operator()() const noexcept {}
};

}  // namespace rtc_detail

template <typename AtomicOps = rp2040::HwAtomicOps>
class Rtc {
 public:
  using Regs = regs::svd::Rtc<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;

  constexpr Rtc() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::rtc()), resets_(regs::svd::resets()) {}

  constexpr Rtc(Regs& regs, ResetsRegs& resets) noexcept : regs_(regs), resets_(resets) {}

  Rtc(const Rtc&) = delete;
  Rtc& operator=(const Rtc&) = delete;

  // Resets and configures the RTC 1 Hz divider from `clk_rtc_hz` (default 46,875 Hz).
  template <typename WaitFn = rtc_detail::NoOpRtcWait>
  [[nodiscard]] std::expected<void, RtcError> init(std::uint32_t clk_rtc_hz = kDefaultClkRtcHz,
                                                   WaitFn&& on_wait = {}) noexcept {
    if (clk_rtc_hz == 0u || (clk_rtc_hz - 1u) > 0xffffu) {
      return std::unexpected(RtcError::InvalidClockFreq);
    }

    Resets<AtomicOps> resets_hal(resets_);
    resets_hal.template reset_unreset_block_blocking<ResetBlock::Rtc>(on_wait);

    regs_.clkdiv_m1.write(Regs::ClkdivM1::ClkdivM1Field::value(clk_rtc_hz - 1u));
    return {};
  }

  [[nodiscard]] bool is_running() const noexcept { return regs_.ctrl.template read<typename Regs::Ctrl::RtcActive>(); }

  // Loads a new calendar date/time and starts the RTC.
  template <typename WaitFn = rtc_detail::NoOpRtcWait>
  [[nodiscard]] std::expected<void, RtcError> set_datetime(const DateTime& dt, WaitFn&& on_wait = {}) noexcept {
    if (!dt.is_valid()) {
      return std::unexpected(RtcError::InvalidDateTime);
    }

    // Stop RTC and wait until the RTC clock domain reports inactive.
    regs_.ctrl.write_raw(0u);
    while (is_running()) {
      on_wait();
    }

    regs_.setup_0.write(Regs::Setup0::Year::value(dt.year), Regs::Setup0::Month::value(dt.month),
                        Regs::Setup0::Day::value(dt.day));
    regs_.setup_1.write(Regs::Setup1::Dotw::value(dt.dotw), Regs::Setup1::Hour::value(dt.hour),
                        Regs::Setup1::Min::value(dt.min), Regs::Setup1::Sec::value(dt.sec));

    // Pulse LOAD to latch SETUP_0/1 into the RTC clock domain, then enable.
    regs_.ctrl.write(Regs::Ctrl::Load::enable());
    regs_.ctrl.write(Regs::Ctrl::RtcEnable::enable());
    while (!is_running()) {
      on_wait();
    }
    return {};
  }

  // Reads a tear-free DateTime snapshot (reads RTC_0 first to latch RTC_1 in hardware).
  [[nodiscard]] std::expected<DateTime, RtcError> get_datetime() const noexcept {
    if (!is_running()) {
      return std::unexpected(RtcError::NotRunning);
    }

    // Hardware requirement: RTC_0 MUST be read before RTC_1.
    const std::uint32_t r0 = regs_.rtc_0.read();
    const std::uint32_t r1 = regs_.rtc_1.read();

    DateTime dt{};
    dt.sec = static_cast<std::uint8_t>((r0 & Regs::Rtc0::Sec::shifted_mask) >> Regs::Rtc0::Sec::offset);
    dt.min = static_cast<std::uint8_t>((r0 & Regs::Rtc0::Min::shifted_mask) >> Regs::Rtc0::Min::offset);
    dt.hour = static_cast<std::uint8_t>((r0 & Regs::Rtc0::Hour::shifted_mask) >> Regs::Rtc0::Hour::offset);
    dt.dotw = static_cast<std::uint8_t>((r0 & Regs::Rtc0::Dotw::shifted_mask) >> Regs::Rtc0::Dotw::offset);
    dt.day = static_cast<std::uint8_t>((r1 & Regs::Rtc1::Day::shifted_mask) >> Regs::Rtc1::Day::offset);
    dt.month = static_cast<std::uint8_t>((r1 & Regs::Rtc1::Month::shifted_mask) >> Regs::Rtc1::Month::offset);
    dt.year = static_cast<std::uint16_t>((r1 & Regs::Rtc1::Year::shifted_mask) >> Regs::Rtc1::Year::offset);
    return dt;
  }

  // --- Alarm & Interrupt Control ---

  [[nodiscard]] bool is_alarm_active() const noexcept {
    return regs_.irq_setup_0.template read<typename Regs::IrqSetup0::MatchActive>();
  }

  template <typename WaitFn = rtc_detail::NoOpRtcWait>
  void enable_alarm(WaitFn&& on_wait = {}) noexcept {
    regs_.irq_setup_0.template set<typename Regs::IrqSetup0::MatchEna>();
    while (!is_alarm_active()) {
      on_wait();
    }
  }

  template <typename WaitFn = rtc_detail::NoOpRtcWait>
  void disable_alarm(WaitFn&& on_wait = {}) noexcept {
    regs_.irq_setup_0.template clear<typename Regs::IrqSetup0::MatchEna>();
    while (is_alarm_active()) {
      on_wait();
    }
  }

  template <typename WaitFn = rtc_detail::NoOpRtcWait>
  [[nodiscard]] std::expected<void, RtcError> set_alarm(const RtcAlarm& alarm, WaitFn&& on_wait = {}) noexcept {
    if (!alarm.is_valid()) {
      return std::unexpected(RtcError::InvalidDateTime);
    }

    disable_alarm(on_wait);

    std::uint32_t s0 = 0u;
    if (alarm.year) {
      s0 |= Regs::IrqSetup0::Year::value(*alarm.year).shifted() | Regs::IrqSetup0::YearEna::shifted_mask;
    }
    if (alarm.month) {
      s0 |= Regs::IrqSetup0::Month::value(*alarm.month).shifted() | Regs::IrqSetup0::MonthEna::shifted_mask;
    }
    if (alarm.day) {
      s0 |= Regs::IrqSetup0::Day::value(*alarm.day).shifted() | Regs::IrqSetup0::DayEna::shifted_mask;
    }
    regs_.irq_setup_0.write_raw(s0);

    std::uint32_t s1 = 0u;
    if (alarm.dotw) {
      s1 |= Regs::IrqSetup1::Dotw::value(*alarm.dotw).shifted() | Regs::IrqSetup1::DotwEna::shifted_mask;
    }
    if (alarm.hour) {
      s1 |= Regs::IrqSetup1::Hour::value(*alarm.hour).shifted() | Regs::IrqSetup1::HourEna::shifted_mask;
    }
    if (alarm.min) {
      s1 |= Regs::IrqSetup1::Min::value(*alarm.min).shifted() | Regs::IrqSetup1::MinEna::shifted_mask;
    }
    if (alarm.sec) {
      s1 |= Regs::IrqSetup1::Sec::value(*alarm.sec).shifted() | Regs::IrqSetup1::SecEna::shifted_mask;
    }
    regs_.irq_setup_1.write_raw(s1);

    alarm_repeats_ = alarm.repeats();
    set_irq_enabled(true);
    enable_alarm(on_wait);
    return {};
  }

  void set_irq_enabled(bool enabled) const noexcept {
    if (enabled) {
      regs_.inte.template set<typename Regs::Inte::Rtc>();
    } else {
      regs_.inte.template clear<typename Regs::Inte::Rtc>();
    }
  }

  [[nodiscard]] bool irq_pending() const noexcept { return regs_.ints.template read<typename Regs::Ints::Rtc>(); }

  // Clears the level-triggered RTC alarm interrupt inside RTC_IRQ_Handler.
  // Re-arms automatically if `rearm_if_repeating` is true and the configured alarm has wildcards.
  template <typename WaitFn = rtc_detail::NoOpRtcWait>
  void acknowledge_alarm(bool rearm_if_repeating = true, WaitFn&& on_wait = {}) noexcept {
    disable_alarm(on_wait);
    if (rearm_if_repeating && alarm_repeats_) {
      enable_alarm(on_wait);
    }
  }

  [[nodiscard]] bool alarm_repeats() const noexcept { return alarm_repeats_; }

  Regs& regs() noexcept { return regs_; }
  const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
  ResetsRegs& resets_;
  bool alarm_repeats_ = false;
};

}  // namespace rp2040::hal

#endif
