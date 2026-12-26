#ifndef CONSULATE_ASYNC_TIMERQUEUE_HPP
#define CONSULATE_ASYNC_TIMERQUEUE_HPP

#include <concepts>
#include <coroutine>
#include <cstdint>

#include "consulate/async/Async.hpp"
#include "consulate/time/Chrono.hpp"

// Chip-agnostic sleep support for async::Executor tasks.
//
//   auto alarm = HardwareAlarm{timer};   // the chip library's alarm (see AlarmHw)
//   auto sleeper = async::TimerQueue{alarm};
//   void on_timer0_irq() { alarm.acknowledge(); sleeper.on_alarm(); }
//
//   Runtime::Task blink() {
//     while (true) {
//       co_await sleeper.sleep_for(500ms);
//       led.toggle();
//     }
//   }
//
// Sleeping tasks sit in a list sorted by deadline (equal deadlines keep arrival order). One hardware alarm is armed for
// the earliest deadline; when it fires, on_alarm() wakes every task whose deadline has passed and re-arms for the next.
// Nothing is polled: a task is only resumed once its deadline has been reached.

namespace consulate::async {

// The single hardware alarm a TimerQueue drives. All three are called with interrupts masked (or from the alarm ISR).
template <typename T>
concept AlarmHw = requires(T& hw, std::uint64_t target_us) {
  // Monotonic 64-bit microsecond clock; must be readable from the alarm ISR.
  { hw.now_us() } noexcept -> std::convertible_to<std::uint64_t>;
  // Make TimerQueue::on_alarm() run at or before `target_us` (absolute), replacing any previously armed target.
  // A target that is already in the past, or that passes while the hardware is being programmed, must still fire.
  // Firing early is allowed: on_alarm() simply re-arms.
  { hw.arm(target_us) } noexcept;
  { hw.disarm() } noexcept;
};

template <AlarmHw Hw>
class TimerQueue {
 public:
  class Sleep;

  explicit TimerQueue(Hw& hw) noexcept : hw_(hw) {}

  TimerQueue(const TimerQueue&) = delete;
  TimerQueue& operator=(const TimerQueue&) = delete;

  [[nodiscard]] std::uint64_t now_us() const noexcept { return hw_.now_us(); }

  // Suspends the calling task until the clock reaches `deadline_us`. A deadline that has already passed does not
  // suspend. Prefer sleep_until(next += period) over sleep_for() in loops that must not accumulate drift.
  [[nodiscard]] Sleep sleep_until(std::uint64_t deadline_us) noexcept { return Sleep{*this, deadline_us}; }

  template <typename Rep, typename Ratio>
  [[nodiscard]] Sleep sleep_for(std::chrono::duration<Rep, Ratio> duration) noexcept {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    return Sleep{*this, now_us() + (us > 0 ? static_cast<std::uint64_t>(us) : 0u)};
  }

  // Call from the alarm ISR (after acknowledging the hardware). Wakes every task whose deadline has passed and re-arms
  // the alarm for the next sleeper, or disarms it if there is none.
  void on_alarm() noexcept {
    const IrqLock lock;
    const std::uint64_t now = hw_.now_us();
    while (head_ != nullptr && head_->deadline_us_ <= now) {
      Sleep* expired = head_;
      head_ = expired->next_;
      expired->next_ = nullptr;
      expired->linked_ = false;
      expired->task_->wake();
    }
    rearm();
  }

  // Number of tasks currently sleeping.
  [[nodiscard]] std::size_t sleepers() const noexcept {
    const IrqLock lock;
    std::size_t count = 0;
    for (const Sleep* s = head_; s != nullptr; s = s->next_) {
      ++count;
    }
    return count;
  }

  // Lives in the sleeping coroutine's frame. If that coroutine is destroyed while sleeping, the destructor removes it
  // from the queue (and re-arms the alarm if it was the earliest), so on_alarm() never touches a dead task.
  class Sleep {
   public:
    Sleep(const Sleep&) = delete;
    Sleep& operator=(const Sleep&) = delete;

    ~Sleep() noexcept {
      if (linked_) {
        queue_.unlink(this);
      }
    }

    [[nodiscard]] bool await_ready() const noexcept { return queue_.hw_.now_us() >= deadline_us_; }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      // Time may have passed since await_ready(): do not arm an alarm for a deadline that is already behind us.
      if (queue_.hw_.now_us() >= deadline_us_) {
        return false;
      }
      task_ = task;
      queue_.insert(this);
      return true;
    }

    constexpr void await_resume() const noexcept {}

   private:
    friend class TimerQueue;

    Sleep(TimerQueue& queue, std::uint64_t deadline_us) noexcept : queue_(queue), deadline_us_(deadline_us) {}

    TimerQueue& queue_;
    Sleep* next_ = nullptr;
    TaskHeader* task_ = nullptr;
    std::uint64_t deadline_us_;
    bool linked_ = false;
  };

 private:
  // Sorted insert after any sleeper with an equal or earlier deadline; arms the alarm if this is the new earliest.
  void insert(Sleep* sleep) noexcept {
    Sleep** link = &head_;
    while (*link != nullptr && (*link)->deadline_us_ <= sleep->deadline_us_) {
      link = &(*link)->next_;
    }
    sleep->next_ = *link;
    *link = sleep;
    sleep->linked_ = true;
    if (head_ == sleep) {
      hw_.arm(sleep->deadline_us_);
    }
  }

  void unlink(Sleep* sleep) noexcept {
    const IrqLock lock;
    if (!sleep->linked_) {
      return;
    }
    const bool was_earliest = (head_ == sleep);
    Sleep** link = &head_;
    while (*link != nullptr && *link != sleep) {
      link = &(*link)->next_;
    }
    if (*link == sleep) {
      *link = sleep->next_;
    }
    sleep->next_ = nullptr;
    sleep->linked_ = false;
    if (was_earliest) {
      rearm();
    }
  }

  void rearm() noexcept {
    if (head_ != nullptr) {
      hw_.arm(head_->deadline_us_);
    } else {
      hw_.disarm();
    }
  }

  Hw& hw_;
  Sleep* head_ = nullptr;
};

}  // namespace consulate::async

#endif
