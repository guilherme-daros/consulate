#ifndef CONSULATE_RP2040_HAL_PINWAIT_HPP
#define CONSULATE_RP2040_HAL_PINWAIT_HPP

#include <cstdint>

#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/LowPower.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/TimerAlarm.hpp"

namespace rp2040::hal {

// Sleeps until `pin` is high, an interrupt comes that the program has enabled, or `max_us` have passed (35 minutes at
// most). For a main loop that has nothing to do until a device asks for it.
//
// It needs no interrupt handler, and calls none for the pin or the alarm: both are switched on with interrupts masked,
// which wakes the core all the same, and are off again before anything can be handled. So the pin may be one that is
// something else at other times, and the program may have a handler for its other pins. Nothing else may use the alarm.
//
// - Not from an interrupt handler: only an interrupt of a higher priority would wake the core there.
// - An interrupt that was handled before the call does not end the sleep. If its handler leaves a flag for the loop,
//   mask interrupts, look at the flag, and call this with them masked: they still wake the core.
// - Events of other pins that the program has switched on wake the core too, also if it keeps IO_IRQ_BANK0 off and
//   polls them. One that nobody has acknowledged ends every sleep at once.
//
// `Masked` and `wfi` are for tests.
template <typename Masked = ScopedIrqDisable, typename Pin, unsigned AlarmNum, typename AtomicOps,
          typename WfiFn = low_power_detail::WaitForInterrupt>
void wait_for_high(Pin& pin, TimerAlarm<AlarmNum, AtomicOps>& alarm, const Nvic<AtomicOps>& nvic, std::uint32_t max_us,
                   WfiFn&& wfi = {}) noexcept {
  constexpr auto kPins = Irq::IoBank0;
  constexpr auto kAlarm = TimerAlarm<AlarmNum, AtomicOps>::irq();
  const auto masked = Masked{};
  if (pin.read_in() || max_us == 0u) {
    return;
  }
  const auto had_pins = nvic.is_enabled(kPins);
  alarm.acknowledge();
  alarm.enable();
  nvic.enable(kAlarm);
  alarm.arm(alarm.now_us() + max_us);
  nvic.enable(kPins);
  pin.set_irq_enabled(IrqEvent::LevelHigh, true);

  wfi();

  pin.set_irq_enabled(IrqEvent::LevelHigh, false);
  if (!had_pins) {
    nvic.disable(kPins);
  }
  nvic.clear_pending(kPins);  // comes back at once if it is another pin's
  alarm.disarm();
  alarm.disable();
  alarm.acknowledge();
  nvic.disable(kAlarm);
  nvic.clear_pending(kAlarm);
}

}  // namespace rp2040::hal

#endif
