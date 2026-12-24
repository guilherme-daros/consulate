#ifndef CONSULATE_RP2040_HAL_LOWPOWER_HPP
#define CONSULATE_RP2040_HAL_LOWPOWER_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Rtc.hpp"
#include "rp2040/regs/svd/Clocks.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Ppb.hpp"
#include "rp2040/regs/svd/Scb.hpp"
#include "rp2040/regs/types/Resets.hpp"

// RP2040 sleep and dormant (datasheet 2.11 "Power Control").
//
// Sleep: the core executes wfi with SCB.SCR.SLEEPDEEP set, and only the clocks named in SLEEP_EN0/1 keep running until
// an interrupt wakes it. The gating applies only while BOTH cores sleep and DMA is idle (core 1 that was never started
// waits in the bootrom, which is fine; a core 1 that is busy keeps every clock on).
// Dormant: the crystal oscillator itself is stopped. Only a GPIO event (or an externally clocked RTC) wakes the chip,
// the system timer and the RTC stop, and USB drops.
//
// Both are meant to be used after run_from_xosc(), which moves everything onto the 12 MHz crystal and holds the PLLs in
// reset; restore_clocks() brings the 125 MHz tree back. UART/SPI/I2C dividers computed for 125 MHz are wrong in
// between. The ring oscillator (ROSC) is left running in both modes, so the current is above the chip's minimum.
// restore_clocks() needs ROSC: if you stop it yourself, start it again first.
//
//   auto power = rp2040::hal::LowPower{};
//   power.run_from_xosc();
//   power.sleep_until(rp2040::hal::kWakeOnRtc, [] { return g_alarm_fired; });  // RTC alarm IRQ sets the flag
//   power.restore_clocks();

namespace rp2040::hal {

// The clocks that stay on while asleep (SLEEP_EN0 / SLEEP_EN1 bits). Combine with |.
struct SleepClocks {
  std::uint32_t en0 = 0u;
  std::uint32_t en1 = 0u;

  friend constexpr SleepClocks operator|(SleepClocks a, SleepClocks b) noexcept {
    return {a.en0 | b.en0, a.en1 | b.en1};
  }
  constexpr bool operator==(const SleepClocks&) const noexcept = default;
};

namespace low_power_detail {
using SleepEn0 = regs::svd::Clocks<mmio::Rp2040AtomicOps>::SleepEn0;
using SleepEn1 = regs::svd::Clocks<mmio::Rp2040AtomicOps>::SleepEn1;
}  // namespace low_power_detail

// RTC alarm interrupt. The RTC needs only its own clock to raise it.
inline constexpr SleepClocks kWakeOnRtc{low_power_detail::SleepEn0::ClkRtcRtc::shifted_mask, 0u};
// System timer alarm interrupt (the 1 MHz tick comes from clk_ref, which is not gated).
inline constexpr SleepClocks kWakeOnTimer{0u, low_power_detail::SleepEn1::ClkSysTimer::shifted_mask};
// IO_BANK0 pin interrupts (edge detection is clocked by clk_sys).
inline constexpr SleepClocks kWakeOnGpio{
    low_power_detail::SleepEn0::ClkSysIo::shifted_mask | low_power_detail::SleepEn0::ClkSysPads::shifted_mask, 0u};

// Not a wake source: keeps the PWM counters running while asleep, so a PWM output keeps toggling.
inline constexpr SleepClocks kKeepPwm{low_power_detail::SleepEn0::ClkSysPwm::shifted_mask, 0u};

namespace low_power_detail {

struct WaitForInterrupt {
  void operator()() const noexcept {
#if defined(__arm__) || defined(__thumb__)
    asm volatile("dsb" ::: "memory");
    asm volatile("wfi" ::: "memory");
    asm volatile("isb" ::: "memory");
#endif
  }
};

// PRIMASK: wfi still wakes on a pending interrupt while it is set, and the handler runs once it is cleared, so a wake
// that arrives between "is it done yet?" and wfi is not lost. The caller's PRIMASK is put back, not forced on.
[[nodiscard]] inline std::uint32_t mask_interrupts() noexcept {
  std::uint32_t primask = 0u;
#if defined(__arm__) || defined(__thumb__)
  asm volatile("mrs %0, primask" : "=r"(primask));
  asm volatile("cpsid i" ::: "memory");
#endif
  return primask;
}

inline void restore_interrupts([[maybe_unused]] std::uint32_t primask) noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("msr primask, %0" ::"r"(primask) : "memory");
  asm volatile("isb" ::: "memory");
#endif
}

}  // namespace low_power_detail

template <typename AtomicOps = mmio::Rp2040AtomicOps>
class LowPower {
 public:
  using ClocksRegs = regs::svd::Clocks<AtomicOps>;
  using XoscRegs = regs::svd::Xosc<AtomicOps>;
  using PllRegs = regs::svd::Pll<AtomicOps>;
  using WatchdogRegs = regs::svd::Watchdog<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;
  using ScbRegs = regs::svd::Scb<AtomicOps>;

  LowPower() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : LowPower(regs::svd::clocks(), regs::svd::xosc(), regs::svd::pll_sys(), regs::svd::pll_usb(),
                 regs::svd::watchdog(), regs::svd::resets(), regs::svd::scb()) {}

  LowPower(ClocksRegs& clocks_regs, XoscRegs& xosc_regs, PllRegs& pll_sys_regs, PllRegs& pll_usb_regs,
           WatchdogRegs& watchdog_regs, ResetsRegs& resets_regs, ScbRegs& scb_regs) noexcept
      : clocks_(clocks_regs, xosc_regs, pll_sys_regs, pll_usb_regs, watchdog_regs, resets_regs),
        clock_regs_(clocks_regs),
        xosc_(xosc_regs),
        resets_(resets_regs),
        scb_(scb_regs) {}

  // clk_ref = clk_sys = clk_peri = 12 MHz crystal, clk_rtc = the same 46875 Hz from the crystal (so a running RTC keeps
  // time), clk_usb and clk_adc stopped, both PLLs held in reset. Disconnect USB first.
  template <typename WaitFn = detail::NoOpClockWait>
  void run_from_xosc(WaitFn&& on_wait = {}) noexcept {
    clocks_.configure_clk_ref(ClkRefSrc::Xosc, ClkRefAuxSrc::PllUsb, 1u, on_wait);
    clocks_.configure_clk_sys(ClkSysSrc::ClkRef, ClkSysAuxSrc::PllSys, 0x100u, on_wait);
    clocks_.stop_clock(ClockId::Usb);
    clocks_.stop_clock(ClockId::Adc);
    clocks_.configure_clk_rtc(ClkUsbAdcRtcAuxSrc::Xosc, kDefaultXoscHz / kDefaultClkRtcHz);
    const Resets<AtomicOps> resets{resets_};
    resets.reset_block(ResetBlock::PllSys);
    resets.reset_block(ResetBlock::PllUsb);
  }

  // The normal 125 MHz clock tree (Clocks::init_default_125mhz).
  template <typename WaitFn = detail::NoOpClockWait>
  void restore_clocks(WaitFn&& on_wait = {}) noexcept {
    clocks_.init_default_125mhz(on_wait);
  }

  // Sleeps with only `keep` clocked until done() is true. done() is typically a flag an interrupt handler sets; other
  // interrupts wake the core too, run their handlers, and it goes back to sleep. The wake interrupt must already be
  // enabled (in the peripheral and the NVIC), and interrupts must not be masked by the caller, or its handler never
  // runs and done() may never turn true. SLEEP_EN0/1 and SLEEPDEEP are put back on return.
  template <typename DoneFn, typename WfiFn = low_power_detail::WaitForInterrupt>
  void sleep_until(SleepClocks keep, DoneFn&& done, WfiFn&& wfi = {}) noexcept {
    constexpr auto kSleepDeep = regs::svd::Ppb<AtomicOps>::Scr::Sleepdeep::shifted_mask;
    const auto saved_en0 = clock_regs_.sleep_en0.read();
    const auto saved_en1 = clock_regs_.sleep_en1.read();
    const auto saved_scr = scb_.scr.read();
    clock_regs_.sleep_en0.write_raw(keep.en0);
    clock_regs_.sleep_en1.write_raw(keep.en1);
    scb_.scr.write_raw(saved_scr | kSleepDeep);
    for (;;) {
      const auto primask = low_power_detail::mask_interrupts();
      const bool finished = done();
      if (!finished) {
        wfi();
      }
      low_power_detail::restore_interrupts(primask);
      if (finished) {
        break;
      }
    }
    scb_.scr.write_raw(saved_scr);
    clock_regs_.sleep_en0.write_raw(saved_en0);
    clock_regs_.sleep_en1.write_raw(saved_en1);
  }

  // Stops the crystal. Returns when a dormant-wake event has restarted it and it is stable again. Call run_from_xosc()
  // first: a clock still fed by a PLL would not survive. With no wake source enabled this never returns.
  template <typename WaitFn = detail::NoOpClockWait>
  void enter_dormant(WaitFn&& on_wait = {}) noexcept {
    xosc_.dormant.write(XoscRegs::Dormant::Value::value(regs::XoscDormantMode::Dormant));
    while (!clocks_.xosc_stable()) {
      on_wait();
    }
  }

  // Dormant until `events` happen on `pin` (configure the pin as an input first).
  template <unsigned Pin, typename WaitFn = detail::NoOpClockWait>
  void dormant_until(GpioPin<Pin, AtomicOps>& pin, IrqEvent events, WaitFn&& on_wait = {}) noexcept {
    pin.set_irq_enabled(events, true, IrqTarget::DormantWake);
    enter_dormant(on_wait);
    pin.set_irq_enabled(events, false, IrqTarget::DormantWake);
  }

 private:
  Clocks<AtomicOps> clocks_;
  ClocksRegs& clock_regs_;
  XoscRegs& xosc_;
  ResetsRegs& resets_;
  ScbRegs& scb_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_LOWPOWER_HPP
