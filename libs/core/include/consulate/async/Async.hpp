#ifndef CONSULATE_ASYNC_ASYNC_HPP
#define CONSULATE_ASYNC_ASYNC_HPP

#include <array>
#include <atomic>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <utility>

// Zero-heap-allocation C++23 coroutine runtime & cooperative WFI executor.
//
// Designed for bare-metal ARM Cortex-M0+ (-nostdlib -fno-exceptions):
//   - Coroutine frames are allocated out of a fixed-size static slot pool
//     (StaticFramePool<SlotBytes, MaxSlots>) — never calls malloc or global new.
//   - Signal uses single-copy atomic load/store (lock-free on ARMv6-M, ISR-safe).
//   - Executor polls ready tasks and invokes an idle hook (e.g. WFI or host step).

namespace consulate::async {

template <std::size_t SlotBytes, std::size_t MaxSlots>
class StaticFramePool {
 public:
  static void* allocate(std::size_t bytes) noexcept {
    if (bytes > SlotBytes) {
      return nullptr;
    }
    for (std::size_t i = 0; i < MaxSlots; ++i) {
      if (!used_[i]) {
        used_[i] = true;
        return storage_[i].data();
      }
    }
    return nullptr;
  }

  static void deallocate(void* ptr) noexcept {
    if (ptr == nullptr) {
      return;
    }
    for (std::size_t i = 0; i < MaxSlots; ++i) {
      if (storage_[i].data() == ptr) {
        used_[i] = false;
        return;
      }
    }
  }

  [[nodiscard]] static std::size_t active_slots() noexcept {
    std::size_t count = 0;
    for (bool in_use : used_) {
      if (in_use) {
        ++count;
      }
    }
    return count;
  }

 private:
  struct alignas(std::max_align_t) Slot {
    std::array<std::byte, SlotBytes> bytes{};
    std::byte* data() noexcept { return bytes.data(); }
  };

  inline static std::array<Slot, MaxSlots> storage_{};
  inline static std::array<bool, MaxSlots> used_{};
};

// Cooperative yield awaiter: suspends once and resumes on the next executor poll.
struct YieldAwaiter {
  [[nodiscard]] constexpr bool await_ready() const noexcept { return false; }
  constexpr void await_suspend(std::coroutine_handle<void>) const noexcept {}
  constexpr void await_resume() const noexcept {}
};

[[nodiscard]] constexpr YieldAwaiter yield() noexcept { return {}; }

// ISR-safe single-producer / single-consumer async notification signal.
class Signal {
 public:
  constexpr Signal() noexcept = default;

  // Callable from an ISR or another coroutine.
  void notify() noexcept { signaled_.store(true, std::memory_order_release); }

  void reset() noexcept { signaled_.store(false, std::memory_order_release); }

  [[nodiscard]] bool is_signaled() const noexcept { return signaled_.load(std::memory_order_acquire); }

  [[nodiscard]] bool consume() noexcept {
    if (!signaled_.load(std::memory_order_acquire)) {
      return false;
    }
    signaled_.store(false, std::memory_order_release);
    return true;
  }

 private:
  std::atomic<bool> signaled_{false};
};

// Move-only zero-heap coroutine task backed by StaticFramePool<FrameBytes, MaxSlots>.
template <std::size_t FrameBytes = 128u, std::size_t MaxSlots = 8u>
class StaticTask {
 public:
  using Pool = StaticFramePool<FrameBytes, MaxSlots>;

  struct promise_type {
    StaticTask get_return_object() noexcept {
      return StaticTask{std::coroutine_handle<promise_type>::from_promise(*this)};
    }

    static StaticTask get_return_object_on_allocation_failure() noexcept { return StaticTask{}; }

    std::suspend_always initial_suspend() const noexcept { return {}; }
    std::suspend_always final_suspend() const noexcept { return {}; }
    void return_void() const noexcept {}

    void unhandled_exception() const noexcept {
#if defined(__arm__) || defined(__thumb__)
      while (true) {
        asm volatile("bkpt #0");
      }
#endif
    }

    static void* operator new(std::size_t n) noexcept { return Pool::allocate(n); }
    static void operator delete(void* ptr, std::size_t) noexcept { Pool::deallocate(ptr); }
  };

  using Handle = std::coroutine_handle<promise_type>;

  constexpr StaticTask() noexcept = default;
  explicit constexpr StaticTask(Handle h) noexcept : handle_(h) {}

  ~StaticTask() noexcept { destroy(); }

  StaticTask(const StaticTask&) = delete;
  StaticTask& operator=(const StaticTask&) = delete;

  StaticTask(StaticTask&& other) noexcept : handle_(std::exchange(other.handle_, Handle{})) {}

  StaticTask& operator=(StaticTask&& other) noexcept {
    if (this != &other) {
      destroy();
      handle_ = std::exchange(other.handle_, Handle{});
    }
    return *this;
  }

  [[nodiscard]] bool valid() const noexcept { return static_cast<bool>(handle_); }

  [[nodiscard]] bool done() const noexcept { return !handle_ || handle_.done(); }

  // Resumes the coroutine once if not done; returns true once finished.
  bool poll() noexcept {
    if (done()) {
      return true;
    }
    handle_.resume();
    return handle_.done();
  }

  void destroy() noexcept {
    if (handle_) {
      handle_.destroy();
      handle_ = Handle{};
    }
  }

 private:
  Handle handle_{};
};

// Cooperative deadline sleep helper for use inside StaticTask coroutines:
//   co_await async::sleep_us(now_us_fn, 500'000u);
// Implemented as a helper function returning a StaticTask or an inline polling loop.
// For zero extra frame overhead, coroutines can directly await `until_ready(pred)`:
template <typename ReadyPred>
struct PollUntilAwaiter {
  ReadyPred pred;

  [[nodiscard]] bool await_ready() noexcept { return pred(); }
  constexpr void await_suspend(std::coroutine_handle<void>) const noexcept {}
  constexpr void await_resume() const noexcept {}
};

// Helper coroutine-friendly macros/patterns: wait until a predicate becomes true,
// yielding cooperatively to sibling tasks on every poll.
// Usage inside a StaticTask:
//   const uint64_t deadline = timer.now_us() + 500'000u;
//   while (timer.now_us() < deadline) { co_await async::yield(); }
// Or wait on an ISR Signal:
//   while (!sig.consume()) { co_await async::yield(); }

// Fixed-capacity cooperative executor for zero-allocation StaticTasks.
template <std::size_t MaxTasks = 8u, std::size_t FrameBytes = 128u>
class Executor {
 public:
  using Task = StaticTask<FrameBytes, MaxTasks>;

  constexpr Executor() noexcept = default;

  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  [[nodiscard]] bool spawn(Task task) noexcept {
    if (!task.valid()) {
      return false;
    }
    for (auto& slot : tasks_) {
      if (!slot.valid()) {
        slot = std::move(task);
        return true;
      }
    }
    return false;
  }

  // Polls every active task once and reclaims finished task frames.
  // Returns the number of tasks still active.
  std::size_t poll_once() noexcept {
    std::size_t active = 0;
    for (auto& slot : tasks_) {
      if (!slot.valid()) {
        continue;
      }
      if (slot.poll()) {
        slot.destroy();
      } else {
        ++active;
      }
    }
    return active;
  }

  template <typename IdleFn>
  void run_until_complete(IdleFn&& on_idle) noexcept {
    while (poll_once() > 0u) {
      on_idle();
    }
  }

  void run_until_complete() noexcept {
    run_until_complete([] {});
  }

  template <typename IdleFn>
  [[noreturn]] void run_forever(IdleFn&& on_idle) noexcept {
    while (true) {
      (void)poll_once();
      on_idle();
    }
  }

  [[nodiscard]] std::size_t active_tasks() const noexcept {
    std::size_t count = 0;
    for (const auto& slot : tasks_) {
      if (slot.valid()) {
        ++count;
      }
    }
    return count;
  }

 private:
  std::array<Task, MaxTasks> tasks_{};
};

}  // namespace consulate::async

#endif
