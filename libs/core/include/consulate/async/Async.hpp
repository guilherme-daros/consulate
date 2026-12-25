#ifndef CONSULATE_ASYNC_ASYNC_HPP
#define CONSULATE_ASYNC_ASYNC_HPP

#include <array>
#include <atomic>
#include <concepts>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "consulate/port/Cpu.hpp"

// Zero-heap-allocation C++23 coroutine runtime & waker-driven executor.
//
// Designed for bare metal (-nostdlib -fno-exceptions):
//   - Coroutine frames are allocated out of a fixed-size static slot pool
//     (StaticFramePool<SlotBytes, MaxSlots, PoolId>) - never calls malloc or global new.
//     `PoolId` (any structural NTTP, e.g. an enum) keeps pools of otherwise identical shape apart, so two executors
//     (e.g. one per core) never share allocation state. Use Runtime<...> to keep Task and Executor in sync.
//   - Event driven: every task owns a TaskHeader (embedded in its coroutine promise). A suspended task is only polled
//     after something *woke* it: Signal::notify() (callable from an ISR), a Waker, or yield(). Tasks nobody woke are
//     not touched, and when no task is ready the executor sleeps (your idle hook) instead of spinning.
//   - Small cores have no atomic read-modify-write instructions, so the run queue and waiter lists are guarded by
//     masking interrupts (IrqLock) rather than std::atomic RMW (which would need libatomic).
//   - One executor per core. Waking a task from another *core* is not supported here (route it through an interrupt
//     into a local Signal); waking from an ISR on the same core is.

namespace consulate::async {

// What the runtime needs from the CPU. The chip library provides `consulate::port::Cpu` in a header at
// `consulate/port/Cpu.hpp`, somewhere on the include path; without one this header does not compile, rather than run
// with no protection from interrupts.
template <typename T>
concept CpuPort = std::is_trivially_copyable_v<typename T::IrqState> && requires(typename T::IrqState state) {
  // Mask every interrupt that may wake a task, and return what restore_irqs() needs to undo it.
  { T::mask_irqs() } noexcept -> std::same_as<typename T::IrqState>;
  // Back to the state mask_irqs() found, which may be masked already.
  { T::restore_irqs(state) } noexcept;
  // Stop for good: an exception escaped a task. Must not return.
  { T::halt() } noexcept;
};

static_assert(CpuPort<port::Cpu>);

// RAII critical section against interrupts on this core; nests safely (restores the previous state, not "enabled").
class IrqLock {
 public:
  IrqLock() noexcept : saved_(port::Cpu::mask_irqs()) {}
  ~IrqLock() noexcept { port::Cpu::restore_irqs(saved_); }

  IrqLock(const IrqLock&) = delete;
  IrqLock& operator=(const IrqLock&) = delete;

 private:
  port::Cpu::IrqState saved_;
};

// Pool memory is touched from thread context only (coroutine creation/destruction), never from an ISR.
template <std::size_t SlotBytes, std::size_t MaxSlots, auto PoolId = 0>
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

class RunQueue;

// Per-task scheduling state, embedded in the coroutine promise (so it lives and dies with the coroutine frame).
class TaskHeader {
 public:
  TaskHeader() noexcept = default;
  inline ~TaskHeader() noexcept;  // Unlinks itself from the run queue if destroyed while still queued.

  TaskHeader(const TaskHeader&) = delete;
  TaskHeader& operator=(const TaskHeader&) = delete;

  // Marks the task ready to run. Idempotent while already queued; ignored before the task is spawned.
  // Safe from an ISR or another coroutine on the same core.
  inline void wake() noexcept;

  // Executor plumbing: binds the task to the run queue it is woken onto.
  void attach(RunQueue& queue) noexcept { queue_ = &queue; }

 private:
  friend class RunQueue;

  TaskHeader* next_ = nullptr;
  RunQueue* queue_ = nullptr;
  bool queued_ = false;
};

// Intrusive FIFO of ready tasks. All mutation happens inside an IrqLock, so push() is ISR-safe.
class RunQueue {
 public:
  void push(TaskHeader* task) noexcept {
    const IrqLock lock;
    if (task->queued_) {
      return;
    }
    task->queued_ = true;
    task->next_ = nullptr;
    if (tail_ != nullptr) {
      tail_->next_ = task;
    } else {
      head_ = task;
    }
    tail_ = task;
    ++size_;
  }

  [[nodiscard]] TaskHeader* pop() noexcept {
    const IrqLock lock;
    TaskHeader* task = head_;
    if (task == nullptr) {
      return nullptr;
    }
    head_ = task->next_;
    if (head_ == nullptr) {
      tail_ = nullptr;
    }
    task->next_ = nullptr;
    task->queued_ = false;
    --size_;
    return task;
  }

  void remove(TaskHeader* task) noexcept {
    const IrqLock lock;
    if (!task->queued_) {
      return;
    }
    TaskHeader* prev = nullptr;
    for (TaskHeader* cur = head_; cur != nullptr; prev = cur, cur = cur->next_) {
      if (cur != task) {
        continue;
      }
      if (prev != nullptr) {
        prev->next_ = cur->next_;
      } else {
        head_ = cur->next_;
      }
      if (tail_ == cur) {
        tail_ = prev;
      }
      cur->next_ = nullptr;
      cur->queued_ = false;
      --size_;
      return;
    }
  }

  [[nodiscard]] std::size_t size() const noexcept {
    const IrqLock lock;
    return size_;
  }

  // Caller must already hold an IrqLock (used for the "sleep only if nothing is ready" check).
  [[nodiscard]] bool empty_locked() const noexcept { return head_ == nullptr; }

 private:
  TaskHeader* head_ = nullptr;
  TaskHeader* tail_ = nullptr;
  std::size_t size_ = 0u;
};

inline TaskHeader::~TaskHeader() noexcept {
  if (queue_ != nullptr) {
    queue_->remove(this);
  }
}

inline void TaskHeader::wake() noexcept {
  if (queue_ != nullptr) {
    queue_->push(this);
  }
}

// Handle that wakes one task. Valid only while that task's coroutine is alive.
class Waker {
 public:
  constexpr Waker() noexcept = default;
  explicit constexpr Waker(TaskHeader* task) noexcept : task_(task) {}

  void wake() const noexcept {
    if (task_ != nullptr) {
      task_->wake();
    }
  }

  [[nodiscard]] explicit constexpr operator bool() const noexcept { return task_ != nullptr; }

 private:
  TaskHeader* task_ = nullptr;
};

namespace detail {

// Awaiters get the *typed* coroutine handle so they can reach the task's header.
template <typename Promise>
[[nodiscard]] TaskHeader* header_of(std::coroutine_handle<Promise> handle) noexcept {
  static_assert(std::is_base_of_v<TaskHeader, Promise>, "co_await on an async awaitable needs an async::StaticTask");
  return &handle.promise();
}

}  // namespace detail

// Cooperative yield: re-queues the task behind everything already ready, so it runs again on the next executor pass.
// A task that loops on yield() never lets the executor sleep; prefer awaiting a Signal.
struct YieldAwaiter {
  [[nodiscard]] constexpr bool await_ready() const noexcept { return false; }

  template <typename Promise>
  void await_suspend(std::coroutine_handle<Promise> handle) const noexcept {
    detail::header_of(handle)->wake();
  }

  constexpr void await_resume() const noexcept {}
};

[[nodiscard]] constexpr YieldAwaiter yield() noexcept { return {}; }

// `Waker w = co_await async::current_waker();` - the calling task's waker, e.g. to hand to an ISR.
struct CurrentWakerAwaiter {
  Waker waker{};

  [[nodiscard]] constexpr bool await_ready() const noexcept { return false; }

  template <typename Promise>
  bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
    waker = Waker{detail::header_of(handle)};
    return false;  // Do not actually suspend.
  }

  [[nodiscard]] Waker await_resume() const noexcept { return waker; }
};

[[nodiscard]] constexpr CurrentWakerAwaiter current_waker() noexcept { return {}; }

namespace detail {

// A task suspended on some awaitable. The node lives inside the awaiter, i.e. in the suspended coroutine's frame.
struct WaitNode {
  WaitNode* next = nullptr;
  TaskHeader* task = nullptr;
  bool linked = false;
};

// FIFO of suspended tasks, shared by every awaitable (Signal, ValueSignal, EventFlags, Channel). Unless noted, callers
// hold an IrqLock: the lists are touched from ISRs.
class WaitList {
 public:
  void push_back(WaitNode& node, TaskHeader* task) noexcept {
    node.task = task;
    node.next = nullptr;
    node.linked = true;
    WaitNode** link = &head_;
    while (*link != nullptr) {
      link = &(*link)->next;
    }
    *link = &node;
  }

  // Unlinks and returns the longest-waiting node (nullptr if none). The caller wakes `node->task`.
  [[nodiscard]] WaitNode* pop_front() noexcept {
    WaitNode* node = head_;
    if (node == nullptr) {
      return nullptr;
    }
    head_ = node->next;
    node->next = nullptr;
    node->linked = false;
    return node;
  }

  // Walks the list in arrival order; every node for which `deliver(node)` returns true is unlinked and its task woken.
  template <typename Deliver>
  void release_if(Deliver&& deliver) noexcept {
    WaitNode** link = &head_;
    while (*link != nullptr) {
      WaitNode* node = *link;
      if (deliver(*node)) {
        *link = node->next;
        node->next = nullptr;
        node->linked = false;
        node->task->wake();
      } else {
        link = &node->next;
      }
    }
  }

  // Takes the lock itself; for awaiter destructors. A task destroyed while waiting must not stay in the list.
  void cancel(WaitNode& node) noexcept {
    if (!node.linked) {
      return;
    }
    const IrqLock lock;
    if (!node.linked) {
      return;
    }
    WaitNode** link = &head_;
    while (*link != nullptr && *link != &node) {
      link = &(*link)->next;
    }
    if (*link == &node) {
      *link = node.next;
    }
    node.next = nullptr;
    node.linked = false;
  }

  [[nodiscard]] bool empty() const noexcept { return head_ == nullptr; }

  // Longest-waiting node without unlinking it (nullptr if none).
  [[nodiscard]] WaitNode* front() const noexcept { return head_; }

 private:
  WaitNode* head_ = nullptr;
};

}  // namespace detail

class SignalAwaiter;

// ISR-safe notification. Two ways to consume it:
//   co_await signal;                 // suspends until notify(); the task is woken, not polled
//   while (!signal.consume()) {...}  // legacy polling
// notify() with no waiter latches a single pending event (it does not count). With waiters, each notify() wakes
// exactly one, in the order they started waiting, and leaves nothing latched.
class Signal {
 public:
  constexpr Signal() noexcept = default;

  Signal(const Signal&) = delete;
  Signal& operator=(const Signal&) = delete;

  // Callable from an ISR or another coroutine.
  void notify() noexcept {
    const IrqLock lock;
    if (detail::WaitNode* waiter = waiters_.pop_front()) {
      waiter->task->wake();
      return;
    }
    signaled_.store(true, std::memory_order_relaxed);
  }

  void reset() noexcept { signaled_.store(false, std::memory_order_release); }

  [[nodiscard]] bool is_signaled() const noexcept { return signaled_.load(std::memory_order_acquire); }

  [[nodiscard]] bool consume() noexcept {
    const IrqLock lock;
    if (!signaled_.load(std::memory_order_relaxed)) {
      return false;
    }
    signaled_.store(false, std::memory_order_relaxed);
    return true;
  }

  [[nodiscard]] inline SignalAwaiter operator co_await() noexcept;

 private:
  friend class SignalAwaiter;

  std::atomic<bool> signaled_{false};
  detail::WaitList waiters_{};
};

// Lives in the awaiting coroutine's frame. If that coroutine is destroyed while waiting, the destructor unlinks it so
// a later notify() can never touch a dead task.
class SignalAwaiter : detail::WaitNode {
 public:
  explicit SignalAwaiter(Signal& signal) noexcept : signal_(signal) {}

  SignalAwaiter(const SignalAwaiter&) = delete;
  SignalAwaiter& operator=(const SignalAwaiter&) = delete;

  ~SignalAwaiter() noexcept { signal_.waiters_.cancel(*this); }

  [[nodiscard]] bool await_ready() noexcept { return signal_.consume(); }

  template <typename Promise>
  bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
    TaskHeader* task = detail::header_of(handle);
    const IrqLock lock;
    // An ISR may have notified between await_ready() and now: take that event instead of suspending.
    if (signal_.signaled_.load(std::memory_order_relaxed)) {
      signal_.signaled_.store(false, std::memory_order_relaxed);
      return false;
    }
    signal_.waiters_.push_back(*this, task);
    return true;
  }

  constexpr void await_resume() const noexcept {}

 private:
  Signal& signal_;
};

inline SignalAwaiter Signal::operator co_await() noexcept { return SignalAwaiter{*this}; }

// Move-only zero-heap coroutine task backed by StaticFramePool<FrameBytes, MaxSlots, PoolId>.
template <std::size_t FrameBytes = 128u, std::size_t MaxSlots = 8u, auto PoolId = 0>
class StaticTask {
 public:
  using Pool = StaticFramePool<FrameBytes, MaxSlots, PoolId>;

  struct promise_type : TaskHeader {
    StaticTask get_return_object() noexcept {
      return StaticTask{std::coroutine_handle<promise_type>::from_promise(*this)};
    }

    static StaticTask get_return_object_on_allocation_failure() noexcept { return StaticTask{}; }

    std::suspend_always initial_suspend() const noexcept { return {}; }
    std::suspend_always final_suspend() const noexcept { return {}; }
    void return_void() const noexcept {}

    void unhandled_exception() const noexcept {
      port::Cpu::halt();
      __builtin_trap();  // in case halt() returns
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

  [[nodiscard]] TaskHeader* header() const noexcept { return handle_ ? &handle_.promise() : nullptr; }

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

// Fixed-capacity, event-driven executor for zero-allocation StaticTasks. One executor per core.
template <std::size_t MaxTasks = 8u, std::size_t FrameBytes = 128u, auto PoolId = 0>
class Executor {
 public:
  using Task = StaticTask<FrameBytes, MaxTasks, PoolId>;

  constexpr Executor() noexcept = default;

  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  // Outcome of spawn(), and the handle that lets spawns chain:
  //
  //   const auto spawned = executor.spawn(a()).spawn(b()).spawn(c());
  //   if (!spawned) { ... }                  // some task was invalid or there was no free slot
  //
  // Once one spawn fails, the rest of the chain is skipped: their tasks are destroyed unstarted, so the result is
  // all-or-"stopped at the first failure". Tasks spawned before the failure keep running. Converts to bool explicitly,
  // so `if (!executor.spawn(t))`, `ASSERT_TRUE(executor.spawn(t))` and `a.spawn(x) && b.spawn(y)` all still work.
  class [[nodiscard]] Spawned {
   public:
    // Spawns `task` unless an earlier spawn in this chain already failed.
    Spawned spawn(Task task) noexcept { return ok_ ? executor_->spawn(std::move(task)) : *this; }

    [[nodiscard]] explicit operator bool() const noexcept { return ok_; }

   private:
    friend class Executor;
    constexpr Spawned(Executor& executor, bool ok) noexcept : executor_(&executor), ok_(ok) {}

    Executor* executor_;
    bool ok_;
  };

  // Takes ownership of `task` and marks it ready; it first runs on the next poll_once().
  Spawned spawn(Task task) noexcept { return Spawned{*this, try_spawn(std::move(task))}; }

  // Polls the tasks that are ready *now* (each at most once; tasks woken meanwhile wait for the next pass) and
  // reclaims finished task frames. Returns how many tasks were polled.
  std::size_t poll_once() noexcept {
    const std::size_t ready = queue_.size();
    std::size_t polled = 0;
    while (polled < ready) {
      TaskHeader* header = queue_.pop();
      if (header == nullptr) {
        break;
      }
      ++polled;
      if (auto* slot = find_slot(header)) {
        if (slot->poll()) {
          slot->destroy();
        }
      }
    }
    return polled;
  }

  // Runs until every task has finished. `on_idle` runs (with interrupts masked) whenever nothing is ready.
  template <typename IdleFn>
  void run_until_complete(IdleFn&& on_idle) noexcept {
    while (true) {
      (void)poll_once();
      if (active_tasks() == 0u) {
        return;
      }
      idle_if_nothing_ready(on_idle);
    }
  }

  void run_until_complete() noexcept {
    run_until_complete([] {});
  }

  // `on_idle` runs only when no task is ready, with interrupts masked, so a wake can never slip between
  // the check and the sleep. It should sleep until an interrupt is pending, and must wake for one even though they are
  // masked; the interrupt is then taken right after the lock is released.
  template <typename IdleFn>
  [[noreturn]] void run_forever(IdleFn&& on_idle) noexcept {
    while (true) {
      (void)poll_once();
      idle_if_nothing_ready(on_idle);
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

  // Tasks currently queued to run.
  [[nodiscard]] std::size_t ready_tasks() const noexcept { return queue_.size(); }

 private:
  bool try_spawn(Task task) noexcept {
    if (!task.valid()) {
      return false;
    }
    for (auto& slot : tasks_) {
      if (!slot.valid()) {
        slot = std::move(task);
        TaskHeader* header = slot.header();
        header->attach(queue_);
        queue_.push(header);
        return true;
      }
    }
    return false;
  }
  template <typename IdleFn>
  void idle_if_nothing_ready(IdleFn& on_idle) noexcept {
    const IrqLock lock;
    if (queue_.empty_locked()) {
      on_idle();
    }
  }

  Task* find_slot(const TaskHeader* header) noexcept {
    for (auto& slot : tasks_) {
      if (slot.header() == header) {
        return &slot;
      }
    }
    return nullptr;
  }

  // Declared before tasks_: members are destroyed in reverse order, and a task's destructor unlinks itself here.
  RunQueue queue_{};
  std::array<Task, MaxTasks> tasks_{};
};

// Keeps Task, Pool and Executor on the same (size, count, id) triple:
//   using Core1 = async::Runtime<4, 256, Pools::Core1>;
//   Core1::Task blink() { ... }      Core1::Executor exec;
template <std::size_t MaxTasks = 8u, std::size_t FrameBytes = 128u, auto PoolId = 0>
struct Runtime {
  using Task = StaticTask<FrameBytes, MaxTasks, PoolId>;
  using Pool = typename Task::Pool;
  using Executor = async::Executor<MaxTasks, FrameBytes, PoolId>;
};

}  // namespace consulate::async

#endif
