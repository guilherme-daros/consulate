#pragma once

// The mailboxes between two cores, for tests on one thread (FakeFifo) and on two (ThreadFifo).

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>

namespace {

// Two cores' mailboxes: what core A pushes, core B pops, and vice versa.
struct Mailboxes {
  std::deque<std::uint32_t> to_core0;
  std::deque<std::uint32_t> to_core1;
  std::size_t depth = 8;
};

struct FakeFifo {
  Mailboxes* boxes;
  bool is_core0;
  int* cleared;

  [[nodiscard]] bool try_push(std::uint32_t word) const {
    auto& q = is_core0 ? boxes->to_core1 : boxes->to_core0;
    if (q.size() >= boxes->depth) {
      return false;
    }
    q.push_back(word);
    return true;
  }
  void push_blocking(std::uint32_t word) const { ASSERT_TRUE(try_push(word)); }
  [[nodiscard]] std::optional<std::uint32_t> try_pop() const {
    auto& q = is_core0 ? boxes->to_core0 : boxes->to_core1;
    if (q.empty()) {
      return std::nullopt;
    }
    const auto word = q.front();
    q.pop_front();
    return word;
  }
  void clear_status() const { ++*cleared; }
};

// A mailbox pair two host threads can really share.
struct SharedBoxes {
  std::mutex mutex;
  std::deque<std::uint32_t> to[2];
};

struct ThreadFifo {
  SharedBoxes* boxes;
  unsigned core;
  bool try_push(std::uint32_t word) const {
    const std::lock_guard lock{boxes->mutex};
    boxes->to[1u - core].push_back(word);
    return true;
  }
  void push_blocking(std::uint32_t word) const { (void)try_push(word); }
  std::optional<std::uint32_t> try_pop() const {
    const std::lock_guard lock{boxes->mutex};
    if (boxes->to[core].empty()) {
      return std::nullopt;
    }
    const auto word = boxes->to[core].front();
    boxes->to[core].pop_front();
    return word;
  }
};

}  // namespace
