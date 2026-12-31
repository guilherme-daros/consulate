#ifndef CONSULATE_RP2040_HAL_CLOCKS_HPP
#define CONSULATE_RP2040_HAL_CLOCKS_HPP

#include <cstdint>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/regs/svd/Clocks.hpp"
#include "rp2040/regs/svd/Pll.hpp"
#include "rp2040/regs/svd/Watchdog.hpp"
#include "rp2040/regs/svd/Xosc.hpp"
#include "rp2040/regs/types/Resets.hpp"

// RP2040 Clock Tree, XOSC, PLL (PLL_SYS / PLL_USB), and Watchdog 1 MHz Tick HAL.
// Provides compile-time validated PLL configuration, glitchless clock switching,
// live hardware frequency readback, frequency counter measurement, and full
// 125 MHz bare-metal bring-up matching the RP2040 datasheet.

namespace rp2040::hal {

using ClockId = regs::ClockId;
using ClkRefSrc = regs::ClkRefSrc;
using ClkRefAuxSrc = regs::ClkRefAuxSrc;
using ClkSysSrc = regs::ClkSysSrc;
using ClkSysAuxSrc = regs::ClkSysAuxSrc;
using ClkPeriAuxSrc = regs::ClkPeriAuxSrc;
using ClkUsbAdcRtcAuxSrc = regs::ClkUsbAdcRtcAuxSrc;
using Fc0Src = regs::Fc0Src;

inline constexpr std::uint32_t kDefaultXoscHz = 12'000'000u;
inline constexpr std::uint32_t kNominalRoscHz = 6'500'000u;
inline constexpr std::uint32_t kPllVcoMinHz = 750'000'000u;
inline constexpr std::uint32_t kPllVcoMaxHz = 1'600'000'000u;
inline constexpr std::uint32_t kPllRefMinHz = 5'000'000u;

struct PllConfig {
  std::uint32_t xosc_hz = kDefaultXoscHz;
  std::uint32_t refdiv = 1u;
  std::uint32_t fbdiv = 125u;
  std::uint32_t postdiv1 = 6u;
  std::uint32_t postdiv2 = 2u;

  [[nodiscard]] constexpr std::uint32_t ref_hz() const noexcept { return (refdiv == 0u) ? 0u : (xosc_hz / refdiv); }

  [[nodiscard]] constexpr std::uint64_t vco_hz_u64() const noexcept {
    return static_cast<std::uint64_t>(ref_hz()) * static_cast<std::uint64_t>(fbdiv);
  }

  [[nodiscard]] constexpr std::uint32_t vco_hz() const noexcept { return static_cast<std::uint32_t>(vco_hz_u64()); }

  [[nodiscard]] constexpr std::uint32_t output_hz() const noexcept {
    if (postdiv1 == 0u || postdiv2 == 0u) {
      return 0u;
    }
    return static_cast<std::uint32_t>(vco_hz_u64() / (static_cast<std::uint64_t>(postdiv1) * postdiv2));
  }

  // Validates all RP2040 datasheet PLL constraints at compile time or runtime.
  [[nodiscard]] constexpr bool is_valid() const noexcept {
    if (xosc_hz < 1'000'000u || xosc_hz > 50'000'000u) {
      return false;
    }
    if (refdiv < 1u || refdiv > 63u) {
      return false;
    }
    if (fbdiv < 16u || fbdiv > 320u) {
      return false;
    }
    if (postdiv1 < 1u || postdiv1 > 7u || postdiv2 < 1u || postdiv2 > 7u) {
      return false;
    }
    if (postdiv1 < postdiv2) {
      return false;
    }
    const std::uint32_t ref = ref_hz();
    if (ref < kPllRefMinHz) {
      return false;
    }
    const std::uint64_t vco = vco_hz_u64();
    if (vco < kPllVcoMinHz || vco > kPllVcoMaxHz) {
      return false;
    }
    if (ref > vco / 16u) {
      return false;
    }
    return true;
  }
};

// Standard Raspberry Pi Pico PLL presets (12 MHz XOSC):
//   PLL_SYS: 12 MHz / 1 * 125 = 1500 MHz VCO -> / (6 * 2) = 125 MHz
//   PLL_USB: 12 MHz / 1 * 100 = 1200 MHz VCO -> / (5 * 5) =  48 MHz
inline constexpr PllConfig kPllSys125MHz{
    .xosc_hz = kDefaultXoscHz,
    .refdiv = 1u,
    .fbdiv = 125u,
    .postdiv1 = 6u,
    .postdiv2 = 2u,
};
inline constexpr PllConfig kPllUsb48MHz{
    .xosc_hz = kDefaultXoscHz,
    .refdiv = 1u,
    .fbdiv = 100u,
    .postdiv1 = 5u,
    .postdiv2 = 5u,
};

static_assert(kPllSys125MHz.is_valid());
static_assert(kPllSys125MHz.vco_hz() == 1'500'000'000u);
static_assert(kPllSys125MHz.output_hz() == 125'000'000u);

static_assert(kPllUsb48MHz.is_valid());
static_assert(kPllUsb48MHz.vco_hz() == 1'200'000'000u);
static_assert(kPllUsb48MHz.output_hz() == 48'000'000u);

namespace detail {

struct NoOpClockWait {
  constexpr void operator()() const noexcept {}
};

[[nodiscard]] constexpr bool has_glitchless_mux(ClockId id) noexcept {
  return id == ClockId::Ref || id == ClockId::Sys;
}

[[nodiscard]] constexpr std::uint32_t xosc_startup_delay(std::uint32_t xosc_hz,
                                                         std::uint32_t multiplier = 1u) noexcept {
  return (((xosc_hz / 1000u) + 128u) / 256u) * multiplier;
}

// 5 or 6 cycles of clk_sys each.
inline void spin(std::uint32_t times) noexcept {
  for (auto i = std::uint32_t{0u}; i < times; ++i) {
#if defined(__arm__) || defined(__thumb__)
    asm volatile("nop");  // keeps the loop from being optimised away
#endif
  }
}

// Calls a wait hook. One that returns bool can end the wait by returning false.
template <typename WaitFn>
[[nodiscard]] bool keep_waiting(WaitFn& on_wait) noexcept {
  if constexpr (std::is_same_v<std::invoke_result_t<WaitFn&>, bool>) {
    return on_wait();
  } else {
    on_wait();
    return true;
  }
}

}  // namespace detail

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
    using Ctrl = typename XoscRegs::Ctrl;
    using Startup = typename XoscRegs::Startup;
    using Status = typename XoscRegs::Status;

    xosc_.ctrl.write(Ctrl::FreqRange::value(regs::XoscFreqRange::Range1To15MHz));
    xosc_.startup.write(Startup::Delay::value(detail::xosc_startup_delay(xosc_hz, delay_multiplier)));
    xosc_.ctrl.modify(Ctrl::Enable::value(regs::XoscEnable::Enable));

    while (!xosc_.status.template read<typename Status::Stable>()) {
      on_wait();
    }
  }

  [[nodiscard]] bool xosc_stable() const noexcept {
    return xosc_.status.template read<typename XoscRegs::Status::Stable>();
  }

  // --- PLLs ---

  template <PllConfig Cfg, typename WaitFn = detail::NoOpClockWait>
  void configure_pll_sys(WaitFn&& on_wait = {}) const noexcept {
    static_assert(Cfg.is_valid(), "Invalid RP2040 PLL_SYS configuration (check VCO 750-1600 MHz and divider bounds)");
    configure_pll_impl(pll_sys_, ResetBlock::PllSys, Cfg, on_wait);
  }

  template <PllConfig Cfg, typename WaitFn = detail::NoOpClockWait>
  void configure_pll_usb(WaitFn&& on_wait = {}) const noexcept {
    static_assert(Cfg.is_valid(), "Invalid RP2040 PLL_USB configuration (check VCO 750-1600 MHz and divider bounds)");
    configure_pll_impl(pll_usb_, ResetBlock::PllUsb, Cfg, on_wait);
  }

  template <typename WaitFn = detail::NoOpClockWait>
  bool configure_pll_sys(const PllConfig& cfg, WaitFn&& on_wait = {}) const noexcept {
    if (!cfg.is_valid()) {
      return false;
    }
    configure_pll_impl(pll_sys_, ResetBlock::PllSys, cfg, on_wait);
    return true;
  }

  template <typename WaitFn = detail::NoOpClockWait>
  bool configure_pll_usb(const PllConfig& cfg, WaitFn&& on_wait = {}) const noexcept {
    if (!cfg.is_valid()) {
      return false;
    }
    configure_pll_impl(pll_usb_, ResetBlock::PllUsb, cfg, on_wait);
    return true;
  }

  void deinit_pll_sys() const noexcept { deinit_pll_impl(pll_sys_); }
  void deinit_pll_usb() const noexcept { deinit_pll_impl(pll_usb_); }

  // --- Clock Mux Configuration ---

  template <typename WaitFn = detail::NoOpClockWait>
  void configure_clk_ref(ClkRefSrc src, ClkRefAuxSrc aux = ClkRefAuxSrc::PllUsb, std::uint32_t int_div = 1u,
                         WaitFn&& on_wait = {}) const noexcept {
    configure_slice(ClockId::Ref, static_cast<std::uint32_t>(src), static_cast<std::uint32_t>(aux), int_div << 8u,
                    on_wait);
  }

  template <typename WaitFn = detail::NoOpClockWait>
  void configure_clk_sys(ClkSysSrc src, ClkSysAuxSrc aux = ClkSysAuxSrc::PllSys, std::uint32_t div_24_8 = 0x100u,
                         WaitFn&& on_wait = {}) const noexcept {
    configure_slice(ClockId::Sys, static_cast<std::uint32_t>(src), static_cast<std::uint32_t>(aux), div_24_8, on_wait);
  }

  void configure_clk_peri(ClkPeriAuxSrc aux) const noexcept {
    configure_slice(ClockId::Peri, 0u, static_cast<std::uint32_t>(aux), 0x100u, detail::NoOpClockWait{});
  }

  void configure_clk_usb(ClkUsbAdcRtcAuxSrc aux = ClkUsbAdcRtcAuxSrc::PllUsb,
                         std::uint32_t int_div = 1u) const noexcept {
    configure_slice(ClockId::Usb, 0u, static_cast<std::uint32_t>(aux), int_div << 8u, detail::NoOpClockWait{});
  }

  void configure_clk_adc(ClkUsbAdcRtcAuxSrc aux = ClkUsbAdcRtcAuxSrc::PllUsb,
                         std::uint32_t int_div = 1u) const noexcept {
    configure_slice(ClockId::Adc, 0u, static_cast<std::uint32_t>(aux), int_div << 8u, detail::NoOpClockWait{});
  }

  void configure_clk_rtc(ClkUsbAdcRtcAuxSrc aux = ClkUsbAdcRtcAuxSrc::PllUsb,
                         std::uint32_t int_div = 1024u) const noexcept {
    configure_slice(ClockId::Rtc, 0u, static_cast<std::uint32_t>(aux), int_div << 8u, detail::NoOpClockWait{});
  }

  void stop_clock(ClockId id) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    clocks_.slice(id).ctrl.template clear<typename Ctrl::Enable>();
  }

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
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;

    // 1. End a rescue, which would keep clk_sys away from the PLL, and turn off what previous code may have turned on.
    recover_from_rescue();
    disable_rescue();

    // 2. Start 12 MHz external crystal oscillator and wait for STABLE.
    start_xosc(kDefaultXoscHz, 1u, on_wait);

    // 3. Switch glitchless muxes cleanly away from aux sources before modifying PLLs.
    auto& sys_slice = clocks_.slice(ClockId::Sys);
    sys_slice.ctrl.modify(Ctrl::Src::value(0u));
    while (sys_slice.selected.read() != 1u) {
      on_wait();
    }

    auto& ref_slice = clocks_.slice(ClockId::Ref);
    ref_slice.ctrl.modify(Ctrl::Src::value(0u));
    while (ref_slice.selected.read() != 1u) {
      on_wait();
    }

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
  void enable_rescue(std::uint8_t timeout = 0xffu) const noexcept {
    using Ctrl = typename ClocksRegs::Resus::Ctrl;
    clocks_.inte.template set<typename ClocksRegs::Inte::ClkSysResus>();
    clocks_.resus.ctrl.write(Ctrl::Timeout::value(timeout), Ctrl::Enable::value(true));
  }

  void disable_rescue() const noexcept {
    clocks_.resus.ctrl.write_raw(0u);
    clocks_.inte.template clear<typename ClocksRegs::Inte::ClkSysResus>();
  }

  // Acts as if clk_sys had stopped, to test the handler. Needs enable_rescue() first.
  void force_rescue() const noexcept { clocks_.resus.ctrl.template set<typename ClocksRegs::Resus::Ctrl::Frce>(); }

  [[nodiscard]] bool rescued() const noexcept {
    return clocks_.resus.status.template read<typename ClocksRegs::Resus::Status::Resussed>();
  }

  // Call from the Clocks interrupt handler, or it is raised again at once. Leaves clk_sys on clk_ref by choice, instead
  // of by force, with the rescue still on. False if there was nothing to recover from.
  bool recover_from_rescue() const noexcept {
    using Ctrl = typename ClocksRegs::Resus::Ctrl;
    if (!rescued()) {
      return false;
    }
    configure_clk_sys(ClkSysSrc::ClkRef);
    clocks_.resus.ctrl.template clear<typename Ctrl::Frce>();
    clocks_.resus.ctrl.template set<typename Ctrl::Clear>();
    clocks_.resus.ctrl.template clear<typename Ctrl::Clear>();
    return true;
  }

  // --- Live Hardware Frequency Computation (reads silicon registers directly) ---

  [[nodiscard]] std::uint32_t pll_sys_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return compute_pll_hz(pll_sys_, xosc_hz);
  }

  [[nodiscard]] std::uint32_t pll_usb_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return compute_pll_hz(pll_usb_, xosc_hz);
  }

  [[nodiscard]] std::uint32_t ref_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    using Div = typename ClocksRegs::ClockSlice::Div;
    const auto& s = clocks_.slice(ClockId::Ref);
    const std::uint32_t sel = s.selected.read();

    std::uint32_t src_hz = kNominalRoscHz;
    if ((sel & (1u << static_cast<std::uint32_t>(ClkRefSrc::Xosc))) != 0u) {
      src_hz = xosc_hz;
    } else if ((sel & (1u << static_cast<std::uint32_t>(ClkRefSrc::Aux))) != 0u) {
      const auto aux = static_cast<ClkRefAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
      src_hz = (aux == ClkRefAuxSrc::PllUsb) ? pll_usb_hz(xosc_hz) : 0u;
    }

    const std::uint32_t div_int = s.div.template read<typename Div::Int_>() & 0x3u;
    return (div_int <= 1u) ? src_hz : (src_hz / div_int);
  }

  [[nodiscard]] std::uint32_t sys_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    const auto& s = clocks_.slice(ClockId::Sys);
    const std::uint32_t sel = s.selected.read();

    std::uint32_t src_hz = 0u;
    if ((sel & (1u << static_cast<std::uint32_t>(ClkSysSrc::Aux))) != 0u) {
      const auto aux = static_cast<ClkSysAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
      switch (aux) {
        case ClkSysAuxSrc::PllSys:
          src_hz = pll_sys_hz(xosc_hz);
          break;
        case ClkSysAuxSrc::PllUsb:
          src_hz = pll_usb_hz(xosc_hz);
          break;
        case ClkSysAuxSrc::Rosc:
          src_hz = kNominalRoscHz;
          break;
        case ClkSysAuxSrc::Xosc:
          src_hz = xosc_hz;
          break;
        default:
          src_hz = 0u;
          break;
      }
    } else {
      src_hz = ref_clock_hz(xosc_hz);
    }

    const std::uint32_t div_24_8 = s.div.read();
    if (div_24_8 == 0u) {
      return src_hz >> 16u;
    }
    return static_cast<std::uint32_t>((static_cast<std::uint64_t>(src_hz) << 8u) / div_24_8);
  }

  [[nodiscard]] std::uint32_t peri_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    const auto& s = clocks_.slice(ClockId::Peri);
    if (!s.ctrl.template read<typename Ctrl::Enable>()) {
      return 0u;
    }
    const auto aux = static_cast<ClkPeriAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
    switch (aux) {
      case ClkPeriAuxSrc::ClkSys:
        return sys_clock_hz(xosc_hz);
      case ClkPeriAuxSrc::PllSys:
        return pll_sys_hz(xosc_hz);
      case ClkPeriAuxSrc::PllUsb:
        return pll_usb_hz(xosc_hz);
      case ClkPeriAuxSrc::Rosc:
        return kNominalRoscHz;
      case ClkPeriAuxSrc::Xosc:
        return xosc_hz;
      default:
        return 0u;
    }
  }

  [[nodiscard]] std::uint32_t usb_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return compute_aux_div2_hz(ClockId::Usb, xosc_hz);
  }

  [[nodiscard]] std::uint32_t adc_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    return compute_aux_div2_hz(ClockId::Adc, xosc_hz);
  }

  [[nodiscard]] std::uint32_t rtc_clock_hz(std::uint32_t xosc_hz = kDefaultXoscHz) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    const auto& s = clocks_.slice(ClockId::Rtc);
    if (!s.ctrl.template read<typename Ctrl::Enable>()) {
      return 0u;
    }
    const auto aux = static_cast<ClkUsbAdcRtcAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
    std::uint32_t src_hz = 0u;
    switch (aux) {
      case ClkUsbAdcRtcAuxSrc::PllUsb:
        src_hz = pll_usb_hz(xosc_hz);
        break;
      case ClkUsbAdcRtcAuxSrc::PllSys:
        src_hz = pll_sys_hz(xosc_hz);
        break;
      case ClkUsbAdcRtcAuxSrc::Rosc:
        src_hz = kNominalRoscHz;
        break;
      case ClkUsbAdcRtcAuxSrc::Xosc:
        src_hz = xosc_hz;
        break;
      default:
        return 0u;
    }
    const std::uint32_t div_24_8 = s.div.read();
    if (div_24_8 == 0u) {
      return src_hz >> 16u;
    }
    return static_cast<std::uint32_t>((static_cast<std::uint64_t>(src_hz) << 8u) / div_24_8);
  }

  // --- Hardware Frequency Counter (FC0) ---

  // The counter waits for as long as `src` has no signal, which matters for the clock input pins. An `on_wait` that
  // returns false gives up; the result is then 0.
  template <typename WaitFn = detail::NoOpClockWait>
  [[nodiscard]] std::uint32_t measure_khz(Fc0Src src, std::uint32_t ref_khz = kDefaultXoscHz / 1000u,
                                          std::uint32_t interval = 10u, WaitFn&& on_wait = {}) const noexcept {
    using FcStatus = typename ClocksRegs::FreqCounter::Status;
    using FcResult = typename ClocksRegs::FreqCounter::Result;

    while (clocks_.fc0.status.template read<typename FcStatus::Running>()) {
      if (!detail::keep_waiting(on_wait)) {
        return 0u;
      }
    }
    clocks_.fc0.ref_khz.write_raw(ref_khz);
    clocks_.fc0.interval.write_raw(interval);
    clocks_.fc0.min_khz.write_raw(0u);
    clocks_.fc0.max_khz.write_raw(0x01ffffffu);
    clocks_.fc0.src.write(ClocksRegs::FreqCounter::Src::Value::value(src));

    while (!clocks_.fc0.status.template read<typename FcStatus::Done>()) {
      if (!detail::keep_waiting(on_wait)) {
        // Counts a clock that always runs instead, so that it ends and the counter is free again.
        clocks_.fc0.src.write(ClocksRegs::FreqCounter::Src::Value::value(Fc0Src::ClkRef));
        return 0u;
      }
    }
    return clocks_.fc0.result.template read<typename FcResult::Khz>();
  }

 private:
  template <typename WaitFn>
  void configure_pll_impl(PllRegs& pll, ResetBlock reset_block, const PllConfig& cfg, WaitFn&& on_wait) const noexcept {
    using Cs = typename PllRegs::Cs;
    using Pwr = typename PllRegs::Pwr;
    using FbDiv = typename PllRegs::FbdivInt;
    using Prim = typename PllRegs::Prim;

    Resets<AtomicOps> resets_hal(resets_);

    // Skip reconfiguration if the PLL is already out of reset and locked with identical parameters.
    // Checking is_reset_done() first avoids a BusFault on cold boot when PLLs are held in reset.
    if (resets_hal.is_reset_done(reset_block) && pll.cs.template read<typename Cs::Lock>() &&
        pll.cs.template read<typename Cs::Refdiv>() == cfg.refdiv &&
        pll.fbdiv_int.template read<typename FbDiv::Value>() == cfg.fbdiv &&
        pll.prim.template read<typename Prim::Postdiv1>() == cfg.postdiv1 &&
        pll.prim.template read<typename Prim::Postdiv2>() == cfg.postdiv2) {
      return;
    }

    resets_hal.reset_unreset_block_blocking(reset_block, on_wait);

    // Load VCO dividers before powering on VCO.
    pll.cs.write(Cs::Refdiv::value(cfg.refdiv));
    pll.fbdiv_int.write(FbDiv::Value::value(cfg.fbdiv));

    // Power up main PLL and VCO (keep post-dividers powered down until locked).
    pll.pwr.template clear<typename Pwr::Pd, typename Pwr::Vcopd>();

    while (!pll.cs.template read<typename Cs::Lock>()) {
      on_wait();
    }

    // Configure post-dividers and enable post-divider output.
    pll.prim.write(Prim::Postdiv1::value(cfg.postdiv1), Prim::Postdiv2::value(cfg.postdiv2));
    pll.pwr.template clear<typename Pwr::Postdivpd>();
  }

  void deinit_pll_impl(PllRegs& pll) const noexcept {
    using Pwr = typename PllRegs::Pwr;
    pll.pwr.template set<typename Pwr::Pd, typename Pwr::Dsmpd, typename Pwr::Postdivpd, typename Pwr::Vcopd>();
  }

  // Turns a glitchless mux and waits until it has switched.
  template <typename WaitFn>
  static void select_source(typename ClocksRegs::ClockSlice& slice, std::uint32_t src, WaitFn& on_wait) noexcept {
    slice.ctrl.modify(ClocksRegs::ClockSlice::Ctrl::Src::value(src));
    while ((slice.selected.read() & (1u << src)) == 0u) {
      on_wait();
    }
  }

  // Stops a clock without a glitchless mux cleanly, before its aux mux changes.
  static void stop_slice(ClockId id, typename ClocksRegs::ClockSlice& slice) noexcept {
    using Enable = typename ClocksRegs::ClockSlice::Ctrl::Enable;
    const bool was_running = slice.ctrl.template read<Enable>();
    slice.ctrl.template clear<Enable>();
    if (was_running) {
      // The stop takes effect in the generated clock's domain: wait at least 3 of its cycles (pico-sdk does the
      // same). clk_rtc is the slow one: 3 cycles at 46875 Hz are 8000 cycles at 125 MHz.
      detail::spin(id == ClockId::Rtc ? 8192u : 64u);
    }
  }

  template <typename WaitFn>
  void configure_slice(ClockId id, std::uint32_t src, std::uint32_t auxsrc, std::uint32_t div_24_8,
                       WaitFn&& on_wait) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    auto& slice = clocks_.slice(id);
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

  [[nodiscard]] std::uint32_t compute_pll_hz(const PllRegs& pll, std::uint32_t xosc_hz) const noexcept {
    using Cs = typename PllRegs::Cs;
    using Pwr = typename PllRegs::Pwr;
    using FbDiv = typename PllRegs::FbdivInt;
    using Prim = typename PllRegs::Prim;

    if (pll.pwr.template read<typename Pwr::Pd>() || pll.pwr.template read<typename Pwr::Vcopd>() ||
        pll.pwr.template read<typename Pwr::Postdivpd>()) {
      return 0u;
    }
    const std::uint32_t refdiv = pll.cs.template read<typename Cs::Refdiv>();
    const std::uint32_t fbdiv = pll.fbdiv_int.template read<typename FbDiv::Value>();
    const std::uint32_t pd1 = pll.prim.template read<typename Prim::Postdiv1>();
    const std::uint32_t pd2 = pll.prim.template read<typename Prim::Postdiv2>();
    if (refdiv == 0u || pd1 == 0u || pd2 == 0u) {
      return 0u;
    }
    const std::uint64_t vco = (static_cast<std::uint64_t>(xosc_hz) / refdiv) * fbdiv;
    return static_cast<std::uint32_t>(vco / (static_cast<std::uint64_t>(pd1) * pd2));
  }

  [[nodiscard]] std::uint32_t compute_aux_div2_hz(ClockId id, std::uint32_t xosc_hz) const noexcept {
    using Ctrl = typename ClocksRegs::ClockSlice::Ctrl;
    using Div = typename ClocksRegs::ClockSlice::Div;
    const auto& s = clocks_.slice(id);
    if (!s.ctrl.template read<typename Ctrl::Enable>()) {
      return 0u;
    }
    const auto aux = static_cast<ClkUsbAdcRtcAuxSrc>(s.ctrl.template read<typename Ctrl::Auxsrc>());
    std::uint32_t src_hz = 0u;
    switch (aux) {
      case ClkUsbAdcRtcAuxSrc::PllUsb:
        src_hz = pll_usb_hz(xosc_hz);
        break;
      case ClkUsbAdcRtcAuxSrc::PllSys:
        src_hz = pll_sys_hz(xosc_hz);
        break;
      case ClkUsbAdcRtcAuxSrc::Rosc:
        src_hz = kNominalRoscHz;
        break;
      case ClkUsbAdcRtcAuxSrc::Xosc:
        src_hz = xosc_hz;
        break;
      default:
        src_hz = 0u;
        break;
    }
    const std::uint32_t div_int = s.div.template read<typename Div::Int_>() & 0x3u;
    return (div_int <= 1u) ? src_hz : (src_hz / div_int);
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
