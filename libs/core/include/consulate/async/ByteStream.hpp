#ifndef CONSULATE_ASYNC_BYTESTREAM_HPP
#define CONSULATE_ASYNC_BYTESTREAM_HPP

#include <concepts>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "consulate/async/Async.hpp"

// Awaitable byte stream (USB CDC, UART, ...) on top of a polled, FIFO-backed driver.
//
//   Runtime::Task console(auto& stream) {
//     while (true) {
//       const std::uint8_t byte = co_await stream.read_byte();        // suspends only while nothing is buffered
//       co_await stream.write("echo\r\n");                            // suspends only while the TX FIFO is full
//     }
//   }
//
// The driver (Backend) keeps owning the FIFOs; this class only decides *who is woken when*. The driver glue forwards
// its completion callbacks:
//   on_readable()            new RX data arrived        -> hands bytes to waiting readers
//   on_writable()            TX FIFO drained / has room -> refills it for waiting writers
//   on_connection_changed()  host attached or detached  -> wakes connection_changed() waiters, releases writers
//   on_event()               anything happened          -> signals events(), the service loop's wakeup
// on_readable/on_writable/on_connection_changed run in thread context (e.g. from inside the driver's own service
// routine); only on_event() may be called from an ISR. The hand-off is exact: bytes go straight into the waiting
// reader, and a waiting writer is refilled in arrival order, so tasks never lose data to each other. Readers are
// served in arrival order, and so are writers, whole buffers at a time.
//
// Single core only. A task destroyed while waiting unlinks itself; bytes already handed to it are dropped.

namespace consulate::async {

template <typename B>
concept ByteStreamBackend = requires(B& backend, std::span<const std::byte> data) {
  // Next received byte, or nullopt if none is buffered.
  { backend.read_byte() } noexcept -> std::convertible_to<std::optional<std::uint8_t>>;
  // Queues as many bytes as fit and returns how many were taken. Must not block.
  { backend.write(data) } noexcept -> std::convertible_to<std::size_t>;
  // Starts transmitting what has been queued.
  { backend.flush() } noexcept;
  // False when nobody is listening: writes are then dropped instead of waiting forever.
  { backend.connected() } noexcept -> std::convertible_to<bool>;
};

template <ByteStreamBackend Backend>
class ByteStream {
 public:
  class ReadAwaiter;
  class WriteAwaiter;
  class ConnectionAwaiter;

  explicit ByteStream(Backend& backend) noexcept : backend_(backend) {}

  ByteStream(const ByteStream&) = delete;
  ByteStream& operator=(const ByteStream&) = delete;

  [[nodiscard]] Backend& backend() noexcept { return backend_; }

  // Notified by on_event(); a service loop awaits it and then runs the driver's service routine.
  [[nodiscard]] Signal& events() noexcept { return events_; }

  // `std::uint8_t b = co_await stream.read_byte();`
  [[nodiscard]] ReadAwaiter read_byte() noexcept { return ReadAwaiter{*this}; }

  // `co_await stream.write(bytes);` resumes once every byte has been queued in the driver (and flushed), or at once
  // if the host is not connected. The buffer must stay valid until then.
  [[nodiscard]] WriteAwaiter write(std::span<const std::byte> bytes) noexcept { return WriteAwaiter{*this, bytes}; }
  [[nodiscard]] WriteAwaiter write(std::string_view text) noexcept {
    return WriteAwaiter{*this, std::as_bytes(std::span{text.data(), text.size()})};
  }

  // `bool connected = co_await stream.connection_changed();` resumes after the next attach/detach notification with
  // the connection state at that moment. Notifications that happen while nobody waits are latched as one.
  [[nodiscard]] ConnectionAwaiter connection_changed() noexcept { return ConnectionAwaiter{*this}; }

  // ----- driver glue -----

  void on_event() noexcept { events_.notify(); }

  void on_readable() noexcept {
    while (detail::WaitNode* node = front(readers_)) {
      const std::optional<std::uint8_t> byte = backend_.read_byte();
      if (!byte.has_value()) {
        return;
      }
      static_cast<ReadAwaiter*>(node)->result_ = *byte;
      pop_and_wake(readers_);
    }
  }

  void on_writable() noexcept {
    while (detail::WaitNode* node = front(writers_)) {
      if (!static_cast<WriteAwaiter*>(node)->advance()) {
        return;  // Still no room: the next drain event continues from here.
      }
      pop_and_wake(writers_);
    }
  }

  void on_connection_changed() noexcept {
    connection_.notify();
    if (!backend_.connected()) {
      // Nobody is listening any more: release writers instead of leaving them blocked on a dead link.
      const IrqLock lock;
      writers_.release_if([](detail::WaitNode&) {
        return true;
      });
    }
  }

  class ReadAwaiter : detail::WaitNode {
   public:
    explicit ReadAwaiter(ByteStream& stream) noexcept : stream_(stream) {}

    ReadAwaiter(const ReadAwaiter&) = delete;
    ReadAwaiter& operator=(const ReadAwaiter&) = delete;

    ~ReadAwaiter() noexcept { stream_.readers_.cancel(*this); }

    [[nodiscard]] bool await_ready() noexcept {
      if (!stream_.readers_.empty()) {
        return false;  // Earlier readers go first.
      }
      result_ = stream_.backend_.read_byte();
      return result_.has_value();
    }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      stream_.readers_.push_back(*this, task);
      return true;
    }

    [[nodiscard]] std::uint8_t await_resume() const noexcept { return *result_; }

   private:
    friend class ByteStream;

    ByteStream& stream_;
    std::optional<std::uint8_t> result_{};
  };

  class WriteAwaiter : detail::WaitNode {
   public:
    WriteAwaiter(ByteStream& stream, std::span<const std::byte> bytes) noexcept : stream_(stream), remaining_(bytes) {}

    WriteAwaiter(const WriteAwaiter&) = delete;
    WriteAwaiter& operator=(const WriteAwaiter&) = delete;

    ~WriteAwaiter() noexcept { stream_.writers_.cancel(*this); }

    [[nodiscard]] bool await_ready() noexcept { return stream_.writers_.empty() && advance(); }

    template <typename Promise>
    bool await_suspend(std::coroutine_handle<Promise> handle) noexcept {
      TaskHeader* task = detail::header_of(handle);
      const IrqLock lock;
      stream_.writers_.push_back(*this, task);
      return true;
    }

    constexpr void await_resume() const noexcept {}

   private:
    friend class ByteStream;

    // Queues what fits and starts transmission. True once nothing is left (or nobody is listening).
    bool advance() noexcept {
      if (!stream_.backend_.connected()) {
        remaining_ = {};
        return true;
      }
      const std::size_t taken = stream_.backend_.write(remaining_);
      remaining_ = remaining_.subspan(taken);
      stream_.backend_.flush();
      return remaining_.empty();
    }

    ByteStream& stream_;
    std::span<const std::byte> remaining_;
  };

  class ConnectionAwaiter : SignalAwaiter {
   public:
    explicit ConnectionAwaiter(ByteStream& stream) noexcept : SignalAwaiter(stream.connection_), stream_(stream) {}

    using SignalAwaiter::await_ready;
    using SignalAwaiter::await_suspend;

    [[nodiscard]] bool await_resume() const noexcept { return stream_.backend_.connected(); }

   private:
    ByteStream& stream_;
  };

 private:
  static detail::WaitNode* front(detail::WaitList& list) noexcept {
    const IrqLock lock;
    return list.front();
  }

  static void pop_and_wake(detail::WaitList& list) noexcept {
    detail::WaitNode* node = nullptr;
    {
      const IrqLock lock;
      node = list.pop_front();
    }
    node->task->wake();
  }

  Backend& backend_;
  Signal events_{};
  Signal connection_{};
  detail::WaitList readers_{};
  detail::WaitList writers_{};
};

}  // namespace consulate::async

#endif
