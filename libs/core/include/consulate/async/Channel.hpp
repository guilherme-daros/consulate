#ifndef CONSULATE_ASYNC_CHANNEL_HPP
#define CONSULATE_ASYNC_CHANNEL_HPP

#include <array>
#include <concepts>
#include <coroutine>
#include <cstddef>
#include <optional>
#include <type_traits>

#include "consulate/async/Async.hpp"

// Bounded FIFO between tasks and ISRs on the same core, on the waker-driven executor.
//
//   Channel<Event, 8> events;
//   void on_irq() { (void)events.try_send(Event{...}); }      // ISR: never blocks
//   Task consumer() { while (true) { const Event e = co_await events.receive(); handle(e); } }
//   Task producer() { co_await events.send(Event{...}); }     // suspends while the channel is full
//
// Every operation runs under an IrqLock (PRIMASK), so any number of tasks and ISRs may send and receive concurrently
// on one core; it is not safe across cores. Delivery is exact hand-off, so a woken task never loses its item to a
// third party:
//   - send() into a channel with a waiting receiver gives the value straight to that receiver (the buffer stays empty);
//   - receive() from a full channel with waiting senders moves the longest-waiting sender's value into the buffer.
// Waiters on each side are served in arrival order. T is copied inside the critical section: keep it small and
// trivially copyable. An item handed to a task that is destroyed before it resumes is dropped.

namespace consulate::async {

template <typename T, std::size_t Capacity>
  requires(Capacity > 0u && std::is_trivially_copyable_v<T> && std::default_initializable<T>)
class Channel {
 public:
  class ReceiveAwaiter;
  class SendAwaiter;

  constexpr Channel() noexcept = default;

  Channel(const Channel&) = delete;
  Channel& operator=(const Channel&) = delete;

  // Never blocks; usable from an ISR. False if the buffer is full (and nobody is waiting to receive).
  [[nodiscard]] bool try_send(const T& value) noexcept {
    const IrqLock lock;
    return try_send_locked(value);
  }

  // Never blocks; usable from an ISR. Empty optional if nothing is buffered.
  [[nodiscard]] std::optional<T> try_receive() noexcept {
    const IrqLock lock;
    return try_receive_locked();
  }

  // `co_await channel.send(v);` suspends only while the channel is full.
  [[nodiscard]] SendAwaiter send(const T& value) noexcept { return SendAwaiter{*this, value}; }

  // `T v = co_await channel.receive();` suspends only while the channel is empty.
  [[nodiscard]] ReceiveAwaiter receive() noexcept { return ReceiveAwaiter{*this}; }

  [[nodiscard]] std::size_t size() const noexcept {
    const IrqLock lock;
    return count_;
  }
  [[nodiscard]] static constexpr std::size_t capacity() noexcept { return Capacity; }
  [[nodiscard]] bool empty() const noexcept { return size() == 0u; }
  [[nodiscard]] bool full() const noexcept { return size() == Capacity; }

  class ReceiveAwaiter : detail::WaitNode {
   public:
    explicit ReceiveAwaiter(Channel& channel) noexcept : channel_(channel) {}

    ReceiveAwaiter(const ReceiveAwaiter&) = delete;
    ReceiveAwaiter& operator=(const ReceiveAwaiter&) = delete;

    ~ReceiveAwaiter() noexcept { channel_.receivers_.cancel(*this); }

    [[nodiscard]] bool await_ready() noexcept {
      result_ = channel_.try_receive();
      return result_.has_value();
    }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      result_ = channel_.try_receive_locked();  // Sent between await_ready() and now?
      if (result_.has_value()) {
        return false;
      }
      channel_.receivers_.push_back(*this, task);
      return true;
    }

    [[nodiscard]] T await_resume() const noexcept { return *result_; }

   private:
    friend class Channel;

    Channel& channel_;
    std::optional<T> result_{};
  };

  class SendAwaiter : detail::WaitNode {
   public:
    SendAwaiter(Channel& channel, const T& value) noexcept : channel_(channel), value_(value) {}

    SendAwaiter(const SendAwaiter&) = delete;
    SendAwaiter& operator=(const SendAwaiter&) = delete;

    ~SendAwaiter() noexcept { channel_.senders_.cancel(*this); }

    [[nodiscard]] bool await_ready() noexcept { return channel_.try_send(value_); }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      if (channel_.try_send_locked(value_)) {  // Room appeared between await_ready() and now?
        return false;
      }
      channel_.senders_.push_back(*this, task);
      return true;
    }

    constexpr void await_resume() const noexcept {}

   private:
    friend class Channel;

    Channel& channel_;
    T value_;
  };

 private:
  bool try_send_locked(const T& value) noexcept {
    if (detail::WaitNode* receiver = receivers_.pop_front()) {  // Waiting receiver implies an empty buffer.
      static_cast<ReceiveAwaiter*>(receiver)->result_ = value;
      receiver->task->wake();
      return true;
    }
    if (count_ == Capacity) {
      return false;
    }
    push_locked(value);
    return true;
  }

  std::optional<T> try_receive_locked() noexcept {
    if (count_ == 0u) {
      return std::nullopt;
    }
    const T value = buffer_[head_];
    head_ = (head_ + 1u) % Capacity;
    --count_;
    if (detail::WaitNode* sender = senders_.pop_front()) {  // Waiting sender implies the buffer was full: refill it.
      push_locked(static_cast<SendAwaiter*>(sender)->value_);
      sender->task->wake();
    }
    return value;
  }

  void push_locked(const T& value) noexcept {
    buffer_[(head_ + count_) % Capacity] = value;
    ++count_;
  }

  std::array<T, Capacity> buffer_{};
  std::size_t head_ = 0u;
  std::size_t count_ = 0u;
  detail::WaitList receivers_{};
  detail::WaitList senders_{};
};

}  // namespace consulate::async

#endif
