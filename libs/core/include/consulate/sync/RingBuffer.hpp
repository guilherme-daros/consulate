#ifndef CONSULATE_SYNC_RINGBUFFER_HPP
#define CONSULATE_SYNC_RINGBUFFER_HPP

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <optional>
#include <type_traits>

// Lock-free Single-Producer / Single-Consumer (SPSC) fixed-capacity ring buffer.
//
// Designed for bare-metal ISR <-> main-loop communication (e.g. ARM Cortex-M0+):
//   - Zero heap allocation; storage is inline in a std::array<T, Capacity>.
//   - Uses only atomic loads and stores (never fetch_add / CAS / LDREX), so it
//     is natively lock-free on ARMv6-M (Cortex-M0+) without libatomic.
//   - Power-of-two capacity with free-running monotonic indices allows all
//     Capacity slots to be used (no wasted sentinel slot).

namespace consulate::sync {

template <typename T, std::size_t Capacity>
  requires(Capacity >= 2u && std::has_single_bit(Capacity) && std::is_trivially_copyable_v<T> &&
           std::is_default_constructible_v<T>)
class RingBuffer {
 public:
  using value_type = T;
  static constexpr std::size_t kCapacity = Capacity;

  constexpr RingBuffer() noexcept = default;

  RingBuffer(const RingBuffer&) = delete;
  RingBuffer& operator=(const RingBuffer&) = delete;

  // Producer side (e.g. ISR): returns false without overwriting if full.
  [[nodiscard]] bool try_push(const T& item) noexcept {
    const std::size_t head = head_.load(std::memory_order_relaxed);
    const std::size_t tail = tail_.load(std::memory_order_acquire);
    if (head - tail >= Capacity) {
      return false;
    }
    storage_[head & kMask] = item;
    head_.store(head + 1u, std::memory_order_release);
    return true;
  }

  // Consumer side (e.g. main loop): returns std::nullopt if empty.
  [[nodiscard]] std::optional<T> try_pop() noexcept {
    T item{};
    if (!try_pop(item)) {
      return std::nullopt;
    }
    return item;
  }

  [[nodiscard]] bool try_pop(T& out) noexcept {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t head = head_.load(std::memory_order_acquire);
    if (head == tail) {
      return false;
    }
    out = storage_[tail & kMask];
    tail_.store(tail + 1u, std::memory_order_release);
    return true;
  }

  // Consumer side: inspect the oldest item without removing it.
  [[nodiscard]] std::optional<T> peek() const noexcept {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t head = head_.load(std::memory_order_acquire);
    if (head == tail) {
      return std::nullopt;
    }
    return storage_[tail & kMask];
  }

  // Consumer side: discard all currently queued items.
  void clear() noexcept {
    const std::size_t head = head_.load(std::memory_order_acquire);
    tail_.store(head, std::memory_order_release);
  }

  [[nodiscard]] std::size_t size() const noexcept {
    const std::size_t head = head_.load(std::memory_order_acquire);
    const std::size_t tail = tail_.load(std::memory_order_acquire);
    return head - tail;
  }

  [[nodiscard]] bool empty() const noexcept { return size() == 0u; }
  [[nodiscard]] bool full() const noexcept { return size() >= Capacity; }
  [[nodiscard]] static constexpr std::size_t capacity() noexcept { return Capacity; }

 private:
  static constexpr std::size_t kMask = Capacity - 1u;

  std::array<T, Capacity> storage_{};
  std::atomic<std::size_t> head_{0u};
  std::atomic<std::size_t> tail_{0u};
};

}  // namespace consulate::sync

#endif
