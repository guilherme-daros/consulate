#ifndef CONSULATE_RP2040_HAL_TIMERALARM_HPP
#define CONSULATE_RP2040_HAL_TIMERALARM_HPP

#include <cstdint>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Timer.hpp"

namespace rp2040::hal {

// RP2040 TIMER alarm as the hardware policy of consulate::async::TimerQueue (concept AlarmHw).
//
//   auto timer = rp2040::hal::Timer{};
//   auto alarm = rp2040::hal::TimerAlarm<0>{timer};
//   auto sleeper = consulate::async::TimerQueue{alarm};
//   void on_timer0_irq() { alarm.acknowledge(); sleeper.on_alarm(); }       // handler for alarm.irq()
//
// The hardware alarm compares only the low 32 bits of the counter and fires on equality, so this class:
//   - clamps a distant target to kMaxArmDelayUs (the queue re-arms when the early alarm fires), and
//   - forces the interrupt through INTF when the target is already behind the counter, or slips behind it while the
//     alarm register is being written. Without that, the alarm would wait ~71 minutes for the counter to wrap.
template <unsigned AlarmNum, typename AtomicOps = rp2040::HwAtomicOps>
class TimerAlarm {
 public:
  using TimerType = Timer<AtomicOps>;

  // Longest delay programmed into the 32-bit compare; keeps the signed "already passed?" test unambiguous.
  static constexpr std::uint64_t kMaxArmDelayUs = 0x7fff'ffffu;

  explicit TimerAlarm(TimerType& timer) noexcept : timer_(timer) {}

  TimerAlarm(const TimerAlarm&) = delete;
  TimerAlarm& operator=(const TimerAlarm&) = delete;

  [[nodiscard]] static constexpr Irq irq() noexcept { return static_cast<Irq>(AlarmNum); }

  // Unmasks the alarm interrupt at the timer. The NVIC line (irq()) is enabled separately.
  void enable() noexcept { timer_.template enable_alarm_irq<AlarmNum>(); }
  void disable() noexcept { timer_.template disable_alarm_irq<AlarmNum>(); }

  [[nodiscard]] std::uint64_t now_us() const noexcept { return timer_.now_us(); }

  void arm(std::uint64_t target_us) noexcept {
    const std::uint64_t now = timer_.now_us();
    std::uint64_t delay = target_us > now ? target_us - now : 0u;
    if (delay > kMaxArmDelayUs) {
      delay = kMaxArmDelayUs;
    }
    const auto low = static_cast<std::uint32_t>(static_cast<std::uint32_t>(now) + static_cast<std::uint32_t>(delay));
    timer_.template arm_alarm<AlarmNum>(low);
    // If the compare value is not strictly ahead of the counter any more, the hardware will never match it.
    if (static_cast<std::int32_t>(low - timer_.now_us_32()) <= 0) {
      timer_.template force_alarm_irq<AlarmNum>(true);
    }
  }

  void disarm() noexcept {
    timer_.template disarm_alarm<AlarmNum>();
    timer_.template force_alarm_irq<AlarmNum>(false);
  }

  // First thing in the alarm ISR: clears the interrupt flag and any forced interrupt.
  void acknowledge() noexcept {
    timer_.template clear_alarm_irq<AlarmNum>();
    timer_.template force_alarm_irq<AlarmNum>(false);
  }

 private:
  TimerType& timer_;
};

}  // namespace rp2040::hal

#endif
