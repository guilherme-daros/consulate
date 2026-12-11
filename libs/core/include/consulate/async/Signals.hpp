#ifndef CONSULATE_ASYNC_SIGNALS_HPP
#define CONSULATE_ASYNC_SIGNALS_HPP

#include <concepts>
#include <coroutine>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "consulate/async/Async.hpp"

// Typed notifications between an ISR (or another task) and a task, on top of the waker-driven executor.
//
//   ValueSignal<T>   "latest value wins": a sensor reading, a state. signal(v) from anywhere, `T v = co_await sig;`.
//   EventFlags<Bits> an accumulating bit set: which of several events happened. set(bits) from anywhere,
//                    `Bits got = co_await flags.wait(mask);`.
//
// Both are single-core primitives: every operation runs under an IrqLock (PRIMASK), so an ISR may call signal() /
// set() while a task is anywhere inside the awaiter. Waiters are served in the order they started waiting. T and Bits
// are copied inside the critical section, so they must be small and trivially copyable.

namespace consulate::async {

template <typename T>
  requires std::is_trivially_copyable_v<T>
class ValueSignal {
 public:
  class Awaiter;

  constexpr ValueSignal() noexcept = default;

  ValueSignal(const ValueSignal&) = delete;
  ValueSignal& operator=(const ValueSignal&) = delete;

  // Hands `value` to the longest-waiting task, or latches it (replacing any older latched value) if nobody waits.
  void signal(const T& value) noexcept {
    const IrqLock lock;
    if (detail::WaitNode* waiter = waiters_.pop_front()) {
      static_cast<Awaiter*>(waiter)->result_ = value;
      waiter->task->wake();
      return;
    }
    latched_ = value;
  }

  // Takes the latched value, if any.
  [[nodiscard]] std::optional<T> try_take() noexcept {
    const IrqLock lock;
    return take_locked();
  }

  [[nodiscard]] std::optional<T> peek() const noexcept {
    const IrqLock lock;
    return latched_;
  }

  void reset() noexcept {
    const IrqLock lock;
    latched_.reset();
  }

  // `T value = co_await signal;` Resumes with the next value signalled (or the latched one, without suspending).
  [[nodiscard]] Awaiter operator co_await() noexcept { return Awaiter{*this}; }

  class Awaiter : detail::WaitNode {
   public:
    explicit Awaiter(ValueSignal& signal) noexcept : signal_(signal) {}

    Awaiter(const Awaiter&) = delete;
    Awaiter& operator=(const Awaiter&) = delete;

    ~Awaiter() noexcept { signal_.waiters_.cancel(*this); }

    [[nodiscard]] bool await_ready() noexcept {
      result_ = signal_.try_take();
      return result_.has_value();
    }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      result_ = signal_.take_locked();  // Signalled between await_ready() and now?
      if (result_.has_value()) {
        return false;
      }
      signal_.waiters_.push_back(*this, task);
      return true;
    }

    [[nodiscard]] T await_resume() const noexcept { return *result_; }

   private:
    friend class ValueSignal;

    ValueSignal& signal_;
    std::optional<T> result_{};
  };

 private:
  std::optional<T> take_locked() noexcept {
    std::optional<T> value = latched_;
    latched_.reset();
    return value;
  }

  std::optional<T> latched_{};
  detail::WaitList waiters_{};
};

template <typename Bits = std::uint32_t>
  requires std::unsigned_integral<Bits>
class EventFlags {
 public:
  class Awaiter;

  constexpr EventFlags() noexcept = default;

  EventFlags(const EventFlags&) = delete;
  EventFlags& operator=(const EventFlags&) = delete;

  // ORs `bits` into the pending set, then lets each waiter (in arrival order) claim the pending bits in its mask.
  // A claimed bit is cleared, so it is delivered to exactly one waiter.
  void set(Bits bits) noexcept {
    const IrqLock lock;
    pending_ = static_cast<Bits>(pending_ | bits);
    waiters_.release_if([this](detail::WaitNode& node) {
      auto& waiter = static_cast<Awaiter&>(node);
      const auto matched = static_cast<Bits>(pending_ & waiter.mask_);
      if (matched == 0u) {
        return false;
      }
      pending_ = static_cast<Bits>(pending_ & ~matched);
      waiter.result_ = matched;
      return true;
    });
  }

  void clear(Bits bits) noexcept {
    const IrqLock lock;
    pending_ = static_cast<Bits>(pending_ & ~bits);
  }

  [[nodiscard]] Bits pending() const noexcept {
    const IrqLock lock;
    return pending_;
  }

  // Claims (and clears) the pending bits in `mask`; 0 if none.
  [[nodiscard]] Bits try_wait(Bits mask) noexcept {
    const IrqLock lock;
    return take_locked(mask);
  }

  // `Bits got = co_await flags.wait(mask);` resumes with the non-empty subset of `mask` that was set, cleared on
  // delivery. Bits outside `mask` stay pending for other waiters. An empty mask never waits and returns 0.
  [[nodiscard]] Awaiter wait(Bits mask) noexcept { return Awaiter{*this, mask}; }

  class Awaiter : detail::WaitNode {
   public:
    Awaiter(EventFlags& flags, Bits mask) noexcept : flags_(flags), mask_(mask) {}

    Awaiter(const Awaiter&) = delete;
    Awaiter& operator=(const Awaiter&) = delete;

    ~Awaiter() noexcept { flags_.waiters_.cancel(*this); }

    [[nodiscard]] bool await_ready() noexcept {
      if (mask_ == 0u) {
        return true;
      }
      result_ = flags_.try_wait(mask_);
      return result_ != 0u;
    }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      result_ = flags_.take_locked(mask_);  // Set between await_ready() and now?
      if (result_ != 0u) {
        return false;
      }
      flags_.waiters_.push_back(*this, task);
      return true;
    }

    [[nodiscard]] Bits await_resume() const noexcept { return result_; }

   private:
    friend class EventFlags;

    EventFlags& flags_;
    Bits mask_;
    Bits result_ = 0u;
  };

 private:
  Bits take_locked(Bits mask) noexcept {
    const auto matched = static_cast<Bits>(pending_ & mask);
    pending_ = static_cast<Bits>(pending_ & ~matched);
    return matched;
  }

  Bits pending_ = 0u;
  detail::WaitList waiters_{};
};

}  // namespace consulate::async

#endif
