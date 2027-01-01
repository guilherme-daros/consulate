#ifndef CONSULATE_RP2040_HAL_GPIOEVENTS_HPP
#define CONSULATE_RP2040_HAL_GPIOEVENTS_HPP

#include <array>
#include <cstdint>

#include "consulate/async/Signals.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/IoBank0.hpp"
#include "rp2040/regs/types/IoBank0.hpp"

namespace rp2040::hal {

// Turns the shared IO_IRQ_BANK0 interrupt into per-pin awaitables for consulate::async tasks.
//
//   auto port = rp2040::hal::GpioPort{};
//   auto gpio_events = rp2040::hal::GpioEvents{port};
//   void on_io_bank0_irq() { gpio_events.on_irq(); }                      // handler for Irq::IoBank0
//
//   button.set_irq_enabled(IrqEvent::EdgeFall, true);                      // arm the pin as usual
//   Runtime::Task on_press() {
//     while (true) {
//       const IrqEvent got = co_await gpio_events.wait_for<14>(IrqEvent::EdgeFall);
//       ...
//     }
//   }
//
// on_irq() acknowledges every pending event (GpioPort::dispatch_irqs) and ORs it into that pin's EventFlags, so an edge
// is never lost between two awaits: it stays pending until a task claims it. Claimed bits are cleared, and each event
// goes to exactly one waiter. Level events are acknowledged too, but they re-raise while the line stays asserted, so
// prefer edges (or disable the level interrupt after the first hit).
template <typename AtomicOps = rp2040::HwAtomicOps>
class GpioEvents {
 public:
  using Port = GpioPort<AtomicOps>;
  using Flags = consulate::async::EventFlags<std::uint8_t>;

  // Resumes with the subset of the requested events that fired.
  class EventAwaiter : public Flags::Awaiter {
   public:
    EventAwaiter(Flags& flags, IrqEvent events) noexcept : Flags::Awaiter(flags, static_cast<std::uint8_t>(events)) {}

    [[nodiscard]] IrqEvent await_resume() const noexcept {
      return static_cast<IrqEvent>(Flags::Awaiter::await_resume());
    }
  };

  explicit GpioEvents(Port& port) noexcept : port_(port) {}

  GpioEvents(const GpioEvents&) = delete;
  GpioEvents& operator=(const GpioEvents&) = delete;

  // Call from the IO_IRQ_BANK0 handler.
  void on_irq(IrqTarget target = IrqTarget::CurrentCore) noexcept {
    port_.dispatch_irqs(
        [this](unsigned pin, IrqEvent events) {
          flags_[pin].set(static_cast<std::uint8_t>(events));
        },
        target);
  }

  // `IrqEvent got = co_await gpio_events.wait_for<Pin>(IrqEvent::EdgeFall);` Returns at once if a requested event is
  // already pending. An empty `events` returns IrqEvent::None immediately.
  template <unsigned Pin>
  [[nodiscard]] EventAwaiter wait_for(IrqEvent events) noexcept {
    static_assert(Pin < regs::kNumBank0Gpios, "RP2040 Bank 0 only has GPIO 0..29!");
    return EventAwaiter{flags_[Pin], events};
  }

  // Claims (and clears) the pending requested events without waiting.
  template <unsigned Pin>
  [[nodiscard]] IrqEvent try_take(IrqEvent events) noexcept {
    static_assert(Pin < regs::kNumBank0Gpios, "RP2040 Bank 0 only has GPIO 0..29!");
    return static_cast<IrqEvent>(flags_[Pin].try_wait(static_cast<std::uint8_t>(events)));
  }

  // Forgets pending events, e.g. contact bounce that arrived while a debounce delay was running.
  template <unsigned Pin>
  void discard(IrqEvent events) noexcept {
    static_assert(Pin < regs::kNumBank0Gpios, "RP2040 Bank 0 only has GPIO 0..29!");
    flags_[Pin].clear(static_cast<std::uint8_t>(events));
  }

  template <unsigned Pin>
  [[nodiscard]] IrqEvent pending() const noexcept {
    static_assert(Pin < regs::kNumBank0Gpios, "RP2040 Bank 0 only has GPIO 0..29!");
    return static_cast<IrqEvent>(flags_[Pin].pending());
  }

 private:
  Port& port_;
  std::array<Flags, regs::kNumBank0Gpios> flags_{};
};

}  // namespace rp2040::hal

#endif
