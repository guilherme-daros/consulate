#ifndef CONSULATE_RP2040_HAL_CLOCKS_HPP
#define CONSULATE_RP2040_HAL_CLOCKS_HPP

#include <cstdint>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/ClockFrequencies.hpp"
#include "rp2040/hal/ClockGenerators.hpp"
#include "rp2040/hal/ClockRescue.hpp"
#include "rp2040/hal/ClockTypes.hpp"
#include "rp2040/hal/FrequencyCounter.hpp"
#include "rp2040/hal/Pll.hpp"
#include "rp2040/hal/PllConfig.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Xosc.hpp"
#include "rp2040/regs/svd/Clocks.hpp"
#include "rp2040/regs/svd/Pll.hpp"
#include "rp2040/regs/svd/Resets.hpp"
#include "rp2040/regs/svd/Watchdog.hpp"
#include "rp2040/regs/svd/Xosc.hpp"
#include "rp2040/regs/types/Resets.hpp"

// RP2040 Clock Tree, XOSC, PLL (PLL_SYS / PLL_USB), and Watchdog 1 MHz Tick HAL.
// Provides compile-time validated PLL configuration, glitchless clock switching,
// live hardware frequency readback, frequency counter measurement, and full
// 125 MHz bare-metal bring-up matching the RP2040 datasheet.
//
// Clocks is the way in. The work is done by Xosc, Pll, ClockGenerators, ClockRescue, ClockFrequencies and
// FrequencyCounter, each in its own header.

namespace rp2040::hal {

template <typename AtomicOps = rp2040::HwAtomicOps>
class Clocks {
 public:
  using ClocksRegs = regs::svd::Clocks<AtomicOps>;
  using XoscRegs = regs::svd::Xosc<AtomicOps>;
  using PllRegs = regs::svd::Pll<AtomicOps>;
  using WatchdogRegs = regs::svd::Watchdog<AtomicOps>;
  using ResetsRegs = regs::svd::Resets<AtomicOps>;

  constexpr Clocks() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : clocks_(regs::svd::clocks()),
        xosc_(regs::svd::xosc()),
        pll_sys_(regs::svd::pll_sys()),
        pll_usb_(regs::svd::pll_usb()),
        watchdog_(regs::svd::watchdog()),
        resets_(regs::svd::resets()) {}

  constexpr Clocks(ClocksRegs& clocks_regs, XoscRegs& xosc_regs, PllRegs& pll_sys_regs, PllRegs& pll_usb_regs,
                   WatchdogRegs& watchdog_regs, ResetsRegs& resets_regs) noexcept
      : clocks_(clocks_regs),
        xosc_(xosc_regs),
        pll_sys_(pll_sys_regs),
        pll_usb_(pll_usb_regs),
        watchdog_(watchdog_regs),
        resets_(resets_regs) {}

  // --- XOSC ---

  // The startup delay (about 1 ms times `delay_multiplier`) is a 14-bit count of 256 crystal cycles: at 12 MHz a
  // multiplier above 348 traps.
  template <typename WaitFn = detail::NoOpClockWait>
  void start_xosc(std::uint32_t xosc_hz = kDefaultXoscHz, std::uint32_t delay_multiplier = 1u,
                  WaitFn&& on_wait = {}) const noexcept {
    Xosc<AtomicOps>{xosc_}.start(xosc_hz, delay_multiplier, on_wait);
  }

  [[nodiscard]] bool xosc_stable() const noexcept { return Xosc<AtomicOps>{xosc_}.stable(); }

  // --- PLLs ---

  template <PllConfig Cfg, typename WaitFn = detail::NoOpClockWait>
  void configure_pll_sys(WaitFn&& on_wait = {}) const noexcept {
    static_assert(Cfg.is_valid(), "Invalid RP2040 PLL_SYS configuration (check VCO 750-1600 MHz and divider bounds)");
    pll_sys().configure(Cfg, on_wait);
  }

  template <PllConfig Cfg, typename WaitFn = detail::NoOpClockWait>
  void configure_pll_usb(WaitFn&& on_wait = {}) const noexcept {
    static_assert(Cfg.is_valid(), "Invalid RP2040 PLL_USB configuration (check VCO 750-1600 MHz and divider bounds)");
    pll_usb().configure(Cfg, on_wait);
  }

  template <typename WaitFn = detail::NoOpClockWait>
  bool configure_pll_sys(const PllConfig& cfg, WaitFn&& on_wait = {}) const noexcept {
    return pll_sys().try_configure(cfg, on_wait);
  }

  template <typename WaitFn = detail::NoOpClockWait>
  bool configure_pll_usb(const PllConfig& cfg, WaitFn&& on_wait = {}) const noexcept {
    return pll_usb().try_configure(cfg, on_wait);
  }

  void deinit_pll_sys() const noexcept { pll_sys().deinit(); }
  void deinit_pll_usb() const noexcept { pll_usb().deinit(); }

  // --- Clock Mux Configuration ---

  template <typename WaitFn = detail::NoOpClockWait>
  void configure_clk_ref(ClkRefSrc src, ClkRefAuxSrc aux = ClkRefAuxSrc::PllUsb, std::uint32_t int_div = 1u,
                         WaitFn&& on_wait = {}) const noexcept {
    generators().configure(ClockId::Ref, static_cast<std::uint32_t>(src), static_cast<std::uint32_t>(aux),
                           int_div << 8u, on_wait);
  }

  template <typename WaitFn = detail::NoOpClockWait>
  void configure_clk_sys(ClkSysSrc src, ClkSysAuxSrc aux = ClkSysAuxSrc::PllSys, std::uint32_t div_24_8 = 0x100u,
                         WaitFn&& on_wait = {}) const noexcept {
    generators().configure(ClockId::Sys, static_cast<std::uint32_t>(src), static_cast<std::uint32_t>(aux), div_24_8,
                           on_wait);
  }

  void configure_clk_peri(ClkPeriAuxSrc aux) const noexcept {
    generators().configure_aux(ClockId::Peri, static_cast<std::uint32_t>(aux), 0x100u);
  }

  void configure_clk_usb(ClkUsbAdcRtcAuxSrc aux = ClkUsbAdcRtcAuxSrc::PllUsb,
                         std::uint32_t int_div = 1u) const noexcept {
    generators().configure_aux(ClockId::Usb, static_cast<std::uint32_t>(aux), int_div << 8u);
  }

  void configure_clk_adc(ClkUsbAdcRtcAuxSrc aux = ClkUsbAdcRtcAuxSrc::PllUsb,
                         std::uint32_t int_div = 1u) const noexcept {
    generators().configure_aux(ClockId::Adc, static_cast<std::uint32_t>(aux), int_div << 8u);
  }

  void configure_clk_rtc(ClkUsbAdcRtcAuxSrc aux = ClkUsbAdcRtcAuxSrc::PllUsb,
                         std::uint32_t int_div = 1024u) const noexcept {
    generators().configure_aux(ClockId::Rtc, static_cast<std::uint32_t>(aux), int_div << 8u);
  }

  void stop_clock(ClockId id) const noexcept { generators().stop(id); }

  // --- Watchdog 1 MHz Tick (clocks RP2040 TIMER and WATCHDOG) ---

  // `cycles` of the reference clock per microsecond: 1..511, more traps.
  template <typename WaitFn = detail::NoOpClockWait>
  void start_watchdog_tick(std::uint32_t cycles, WaitFn&& on_wait = {}) const noexcept {
    using Tick = typename WatchdogRegs::Tick;
    watchdog_.tick.write(Tick::Cycles::value(cycles), Tick::Enable::value(true));
    while (!watchdog_.tick.template read<typename Tick::Running>()) {
      on_wait();
    }
  }

  [[nodiscard]] bool watchdog_tick_running() const noexcept {
    return watchdog_.tick.template read<typename WatchdogRegs::Tick::Running>();
  }

  // --- Full 125 MHz Bare-Metal Bring-Up ---
  // Matches RP2040 datasheet & pico-sdk runtime_init_clocks():
  //   XOSC (12 MHz) -> PLL_SYS (125 MHz) & PLL_USB (48 MHz)
  //   CLK_REF = 12 MHz, CLK_SYS = 125 MHz, CLK_PERI = 125 MHz,
  //   CLK_USB = 48 MHz, CLK_ADC = 48 MHz, CLK_RTC = 46875 Hz, WATCHDOG_TICK = 1 MHz.
  template <typename WaitFn = detail::NoOpClockWait>
  void init_default_125mhz(WaitFn&& on_wait = {}) const noexcept {
    // 1. End a rescue, which would keep clk_sys away from the PLL, and turn off what previous code may have turned on.
    recover_from_rescue();
    disable_rescue();

    // 2. Start 12 MHz external crystal oscillator and wait for STABLE.
    start_xosc(kDefaultXoscHz, 1u, on_wait);

    // 3. Switch glitchless muxes cleanly away from aux sources before modifying PLLs.
    generators().leave_aux(ClockId::Sys, on_wait);
    generators().leave_aux(ClockId::Ref, on_wait);

    // 4. Configure PLL_SYS (125 MHz) and PLL_USB (48 MHz).
    configure_pll_sys<kPllSys125MHz>(on_wait);
    configure_pll_usb<kPllUsb48MHz>(on_wait);

    // 5. Switch CLK_REF -> XOSC (12 MHz) and CLK_SYS -> PLL_SYS (125 MHz).
    configure_clk_ref(ClkRefSrc::Xosc, ClkRefAuxSrc::PllUsb, 1u, on_wait);
    configure_clk_sys(ClkSysSrc::Aux, ClkSysAuxSrc::PllSys, 0x100u, on_wait);

    // 6. Configure peripheral & auxiliary clocks.
    configure_clk_usb(ClkUsbAdcRtcAuxSrc::PllUsb, 1u);
    configure_clk_adc(ClkUsbAdcRtcAuxSrc::PllUsb, 1u);
    configure_clk_rtc(ClkUsbAdcRtcAuxSrc::PllUsb, 1024u);
    configure_clk_peri(ClkPeriAuxSrc::ClkSys);

    // 7. Start 1 MHz tick generator (12 MHz / 12 = 1 MHz) for TIMER & WATCHDOG.
    start_watchdog_tick(kDefaultXoscHz / 1'000'000u, on_wait);
  }

  // --- Rescue ("resus") ---
  // If clk_sys stops, as when its PLL is turned off, the CPU stops with it and nothing can repair that. With the rescue
  // on, the chip puts clk_sys on clk_ref then, and raises Irq::Clocks:
  //
  //   nvic.attach<hal::Irq::Clocks>([] {
  //     if (hal::Clocks{}.recover_from_rescue()) {
  //       g_rescued = true;
  //     }
  //   });
  //   clocks.enable_rescue();
  //
  // The program goes on, slower. init_default_125mhz() brings the speed back, and turns the rescue off: turn it on
  // again after that.

  // `timeout` is how long clk_sys may stand still, in cycles of clk_ref. It has to be at least twice clk_ref divided by
  // the slowest clk_sys that the program uses, or a healthy clock is taken for a stopped one: 2 if clk_sys is never
  // slower than clk_ref, 24 for 1 MHz with clk_ref at 12 MHz.
  void enable_rescue(std::uint8_t timeout = 0xffu) const noexcept { ClockRescue<AtomicOps>{clocks_}.enable(timeout); }

  void disable_rescue() const noexcept { ClockRescue<AtomicOps>{clocks_}.disable(); }

  // Acts as if clk_sys had stopped, to test the handler. Needs enable_rescue() first.
  void force_rescue() const noexcept { ClockRescue<AtomicOps>{clocks_}.force(); }

  [[nodiscard]] bool rescued() const noexcept { return ClockRescue<AtomicOps>{clocks_}.rescued(); }

  // Call from the Clocks interrupt handler, or it is raised again at once. Leaves clk_sys on clk_ref by choice, instead
  // of by force, with the rescue still on. False if there was nothing to recover from.
  bool recover_from_rescue() const noexcept { return ClockRescue<AtomicOps>{clocks_}.recover(); }

  // --- Live Hardware Frequency Computation (reads silicon registers directly) ---

  [[nodiscard]] std::uint32_t pll_sys_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return detail::pll_output_hz(pll_sys_, xosc_hz);
  }

  [[nodiscard]] std::uint32_t pll_usb_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return detail::pll_output_hz(pll_usb_, xosc_hz);
  }

  [[nodiscard]] std::uint32_t ref_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return frequencies().ref_hz(xosc_hz);
  }

  [[nodiscard]] std::uint32_t sys_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return frequencies().sys_hz(xosc_hz);
  }

  [[nodiscard]] std::uint32_t peri_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return frequencies().peri_hz(xosc_hz);
  }

  [[nodiscard]] std::uint32_t usb_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return frequencies().usb_adc_hz(ClockId::Usb, xosc_hz);
  }

  [[nodiscard]] std::uint32_t adc_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return frequencies().usb_adc_hz(ClockId::Adc, xosc_hz);
  }

  [[nodiscard]] std::uint32_t rtc_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return frequencies().rtc_hz(xosc_hz);
  }

  // --- Hardware Frequency Counter (FC0) ---

  // The counter waits for as long as `src` has no signal, which matters for the clock input pins. An `on_wait` that
  // returns false gives up; the result is then 0.
  template <typename WaitFn = detail::NoOpClockWait>
  [[nodiscard]] std::uint32_t measure_khz(Fc0Src src, std::uint32_t ref_khz = kDefaultXoscHz / 1000u,
                                          std::uint32_t interval = 10u, WaitFn&& on_wait = {}) const noexcept {
    return FrequencyCounter<AtomicOps>{clocks_}.measure_khz(src, ref_khz, interval, on_wait);
  }

 private:
  [[nodiscard]] constexpr Pll<AtomicOps> pll_sys() const noexcept { return {pll_sys_, resets_, ResetBlock::PllSys}; }
  [[nodiscard]] constexpr Pll<AtomicOps> pll_usb() const noexcept { return {pll_usb_, resets_, ResetBlock::PllUsb}; }

  [[nodiscard]] constexpr ClockGenerators<AtomicOps> generators() const noexcept {
    return ClockGenerators<AtomicOps>{clocks_};
  }

  [[nodiscard]] constexpr ClockFrequencies<AtomicOps> frequencies() const noexcept {
    return {clocks_, pll_sys_, pll_usb_};
  }

  ClocksRegs& clocks_;
  XoscRegs& xosc_;
  PllRegs& pll_sys_;
  PllRegs& pll_usb_;
  WatchdogRegs& watchdog_;
  ResetsRegs& resets_;
};

}  // namespace rp2040::hal

#endif
