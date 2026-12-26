#ifndef CONSULATE_RP2040_HAL_WATCHDOG_HPP
#define CONSULATE_RP2040_HAL_WATCHDOG_HPP

#include <cstdint>
#include <type_traits>

#include "consulate/time/Chrono.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/regs/svd/Psm.hpp"
#include "rp2040/regs/svd/Watchdog.hpp"

// RP2040 Hardware Watchdog HAL driver (zero pico-sdk).
//
// Handles RP2040-E1 (the 24-bit counter decrements by 2 per 1 us tick, giving
// a maximum timeout of 8,388,607 us ~= 8,388 ms), configures PSM.WDSEL to reset
// everything except ROSC & XOSC, and exposes the 8 persistent SCRATCH registers.

namespace rp2040::hal {

// RP2040-E1: hardware decrements the 24-bit counter twice per 1 us tick.
inline constexpr std::uint32_t kWatchdogTickFactor = 2u;
inline constexpr std::uint32_t kWatchdogMaxLoad = 0x00ffffffu;
inline constexpr std::uint32_t kWatchdogMaxDelayUs = kWatchdogMaxLoad / kWatchdogTickFactor;  // 8,388,607 us
inline constexpr std::uint32_t kWatchdogMaxDelayMs = kWatchdogMaxDelayUs / 1000u;             // 8,388 ms

// Magic written to SCRATCH4 by enable() so firmware can distinguish an unhandled
// watchdog timeout from a deliberate software reboot() (matching pico-sdk).
inline constexpr std::uint32_t kWatchdogEnableMagic = 0x6ab73121u;
inline constexpr std::uint32_t kWatchdogRebootMagic = 0xb007c0d3u;

// PSM.WDSEL bits [16:2]: reset all blocks except ROSC (bit 0) and XOSC (bit 1).
inline constexpr std::uint32_t kPsmWdselDefaultMask = 0x0001fffcu;

enum class WatchdogReason : std::uint8_t {
  None = 0u,
  Timer = 1u,
  Force = 2u,
  TimerAndForce = 3u,
};

template <typename AtomicOps = rp2040::HwAtomicOps>
class Watchdog {
 public:
  using Regs = regs::svd::Watchdog<AtomicOps>;
  using PsmRegs = regs::svd::Psm<AtomicOps>;

  constexpr Watchdog() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::watchdog()), psm_(regs::svd::psm()) {}

  constexpr Watchdog(Regs& regs, PsmRegs& psm) noexcept : regs_(regs), psm_(psm) {}

  Watchdog(const Watchdog&) = delete;
  Watchdog& operator=(const Watchdog&) = delete;

  // Arms the watchdog with a timeout in microseconds (clamped to kWatchdogMaxDelayUs).
  // Passing 0 immediately triggers a watchdog reset.
  Watchdog& enable_us(std::uint32_t delay_us, bool pause_on_debug = true) noexcept {
    regs_.scratch[4].write_raw(kWatchdogEnableMagic);
    enable_impl(delay_us, pause_on_debug);
    return *this;
  }

  Watchdog& enable(std::uint32_t delay_ms, bool pause_on_debug = true) noexcept {
    const std::uint32_t clamped_ms = (delay_ms > kWatchdogMaxDelayMs) ? kWatchdogMaxDelayMs : delay_ms;
    enable_us(clamped_ms * 1000u, pause_on_debug);
    return *this;
  }

  template <typename Rep, typename Period>
  Watchdog& enable(std::chrono::duration<Rep, Period> timeout, bool pause_on_debug = true) noexcept {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(timeout).count();
    if (us <= 0) {
      enable_us(0u, pause_on_debug);
    } else if (static_cast<std::uint64_t>(us) > kWatchdogMaxDelayUs) {
      enable_us(kWatchdogMaxDelayUs, pause_on_debug);
    } else {
      enable_us(static_cast<std::uint32_t>(us), pause_on_debug);
    }
    return *this;
  }

  // Reloads ("pets" / "feeds") the watchdog countdown with the last enabled timeout.
  const Watchdog& update() const noexcept {
    regs_.load.write(Regs::Load::Value::value(load_value_));
    return *this;
  }

  // Disables the watchdog countdown without altering scratch registers.
  const Watchdog& disable() const noexcept {
    regs_.ctrl.template clear<typename Regs::Ctrl::Enable>();
    return *this;
  }

  // Schedules a clean full-chip reboot through Flash after `delay_ms` (0 = immediate).
  void reboot(std::uint32_t delay_ms = 0u) noexcept {
    disable();
    regs_.scratch[4].write_raw(0u);
    const std::uint32_t clamped_ms = (delay_ms > kWatchdogMaxDelayMs) ? kWatchdogMaxDelayMs : delay_ms;
    enable_impl(clamped_ms * 1000u, /*pause_on_debug=*/false);
  }

  // Schedules a bootrom SRAM/Flash jump reboot (`pc` with Thumb bit set, `sp` stack pointer).
  void reboot_to(std::uint32_t pc, std::uint32_t sp, std::uint32_t delay_ms = 0u) noexcept {
    disable();
    if (pc != 0u) {
      pc |= 1u;
      regs_.scratch[4].write_raw(kWatchdogRebootMagic);
      regs_.scratch[5].write_raw(pc ^ (0u - kWatchdogRebootMagic));
      regs_.scratch[6].write_raw(sp);
      regs_.scratch[7].write_raw(pc);
    } else {
      regs_.scratch[4].write_raw(0u);
    }
    const std::uint32_t clamped_ms = (delay_ms > kWatchdogMaxDelayMs) ? kWatchdogMaxDelayMs : delay_ms;
    enable_impl(clamped_ms * 1000u, /*pause_on_debug=*/false);
  }

  // --- Status & Time Remaining ---

  [[nodiscard]] bool is_enabled() const noexcept { return regs_.ctrl.template read<typename Regs::Ctrl::Enable>(); }

  [[nodiscard]] std::uint32_t time_remaining_us() const noexcept {
    return regs_.ctrl.template read<typename Regs::Ctrl::Time>() / kWatchdogTickFactor;
  }

  [[nodiscard]] std::uint32_t time_remaining_ms() const noexcept { return time_remaining_us() / 1000u; }

  [[nodiscard]] WatchdogReason reason() const noexcept {
    return static_cast<WatchdogReason>(regs_.reason.read() & 0x3u);
  }

  [[nodiscard]] bool caused_reboot() const noexcept { return regs_.reason.read() != 0u; }

  [[nodiscard]] bool enable_caused_reboot() const noexcept {
    return caused_reboot() && (regs_.scratch[4].read() == kWatchdogEnableMagic);
  }

  // --- Persistent Scratch Registers (SCRATCH0..7 survive watchdog reboot) ---

  template <unsigned Index>
  [[nodiscard]] std::uint32_t read_scratch() const noexcept {
    static_assert(Index < 8u, "RP2040 Watchdog only has 8 scratch registers (0..7)");
    return regs_.scratch[Index].read();
  }

  template <unsigned Index>
  const Watchdog& write_scratch(std::uint32_t value) const noexcept {
    static_assert(Index < 8u, "RP2040 Watchdog only has 8 scratch registers (0..7)");
    regs_.scratch[Index].write_raw(value);
    return *this;
  }

  [[nodiscard]] std::uint32_t load_value() const noexcept { return load_value_; }

  Regs& regs() noexcept { return regs_; }
  const Regs& regs() const noexcept { return regs_; }

 private:
  void enable_impl(std::uint32_t delay_us, bool pause_on_debug) noexcept {
    using Ctrl = typename Regs::Ctrl;
    disable();

    // Ensure PSM resets everything except ROSC and XOSC when watchdog fires.
    psm_.wdsel.set_mask(kPsmWdselDefaultMask);

    if (pause_on_debug) {
      regs_.ctrl.template set<typename Ctrl::PauseDbg0, typename Ctrl::PauseDbg1, typename Ctrl::PauseJtag>();
    } else {
      regs_.ctrl.template clear<typename Ctrl::PauseDbg0, typename Ctrl::PauseDbg1, typename Ctrl::PauseJtag>();
    }

    if (delay_us == 0u) {
      regs_.ctrl.template set<typename Ctrl::Trigger>();
      return;
    }

    const std::uint64_t scaled = static_cast<std::uint64_t>(delay_us) * kWatchdogTickFactor;
    load_value_ = (scaled > kWatchdogMaxLoad) ? kWatchdogMaxLoad : static_cast<std::uint32_t>(scaled);
    update();
    regs_.ctrl.template set<typename Ctrl::Enable>();
  }

  Regs& regs_;
  PsmRegs& psm_;
  std::uint32_t load_value_ = 0u;
};

}  // namespace rp2040::hal

#endif
