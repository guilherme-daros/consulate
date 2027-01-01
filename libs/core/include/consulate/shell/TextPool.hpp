#ifndef CONSULATE_SHELL_TEXT_POOL_HPP
#define CONSULATE_SHELL_TEXT_POOL_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace consulate::shell::detail {

// Packed text storage with no gaps: `used()` bytes from the start are live. It knows nothing about the entries stored
// in it, so the owner corrects their offsets after `erase` and `replace`.
class TextPool {
 public:
  explicit constexpr TextPool(std::span<char> pool) noexcept : pool_(pool) {}

  [[nodiscard]] std::size_t capacity() const noexcept { return pool_.size(); }
  [[nodiscard]] std::size_t used() const noexcept { return used_; }
  [[nodiscard]] std::size_t available() const noexcept { return pool_.size() - used_; }

  [[nodiscard]] std::string_view view(std::size_t offset, std::size_t length) const noexcept {
    return std::string_view{pool_.data() + offset, length};
  }

  void clear() noexcept { used_ = 0u; }

  // Adds `text` after the live text; it must fit in `available()`.
  void append(std::string_view text) noexcept {
    copy_into(used_, text);
    used_ += text.size();
  }

  // Removes `length` bytes at `offset` and closes the gap.
  void erase(std::size_t offset, std::size_t length) noexcept {
    move_bytes(offset, offset + length, used_ - offset - length);
    used_ -= length;
  }

  // True when `text` points into the pool at or past the used part, i.e. a view of text that has been removed.
  [[nodiscard]] bool is_stale_view(std::string_view text) const noexcept {
    return in_pool(text) && pool_offset(text) + text.size() > used_;
  }

  [[nodiscard]] bool can_resize(std::size_t from, std::size_t to) const noexcept {
    return to <= from || to - from <= available();
  }

  // True if `text` lies in the pool and crosses an edge of the `length` bytes at `offset`, so `replace` cannot copy it.
  [[nodiscard]] bool crosses_edge(std::string_view text, std::size_t offset, std::size_t length) const noexcept {
    if (!in_pool(text)) {
      return false;
    }
    const auto source = pool_offset(text);
    return straddles(source, source + text.size(), offset, offset + length);
  }

  // Replaces the `old_length` bytes at `offset` with `text`, shifting what is stored after them. Needs `can_resize`
  // to be true and `crosses_edge` to be false.
  void replace(std::size_t offset, std::size_t old_length, std::string_view text) noexcept {
    const auto tail_start = offset + old_length;
    const auto inside = in_pool(text);
    auto source = inside ? pool_offset(text) : std::size_t{0u};

    if (text.size() > old_length) {
      // Open a gap first; text that was in the shifted tail moves with it.
      const auto growth = text.size() - old_length;
      move_bytes(tail_start + growth, tail_start, used_ - tail_start);
      used_ += growth;
      if (inside && source >= tail_start) {
        source += growth;
      }
    }
    if (inside) {
      move_bytes(offset, source, text.size());
    } else {
      copy_into(offset, text);
    }
    if (text.size() < old_length) {
      // Close the gap only after the new text has been copied, since it may have come from the tail.
      erase(offset + text.size(), old_length - text.size());
    }
  }

 private:
  void copy_into(std::size_t offset, std::string_view text) noexcept {
    for (auto i = std::size_t{0u}; i < text.size(); ++i) {
      pool_[offset + i] = text[i];
    }
  }

  // Moves `length` bytes inside the pool from `source` to `destination`; the ranges may overlap.
  void move_bytes(std::size_t destination, std::size_t source, std::size_t length) noexcept {
    if (destination < source) {
      for (auto i = std::size_t{0u}; i < length; ++i) {
        pool_[destination + i] = pool_[source + i];
      }
    } else if (destination > source) {
      for (auto i = length; i > 0u; --i) {
        pool_[destination + i - 1u] = pool_[source + i - 1u];
      }
    }
  }

  // True if `text` starts inside the pool.
  [[nodiscard]] bool in_pool(std::string_view text) const noexcept {
    const auto pool_begin = reinterpret_cast<std::uintptr_t>(pool_.data());
    const auto begin = reinterpret_cast<std::uintptr_t>(text.data());
    return !text.empty() && begin >= pool_begin && begin < pool_begin + pool_.size();
  }

  // Where in the pool `text` starts, which must be inside it.
  [[nodiscard]] std::size_t pool_offset(std::string_view text) const noexcept {
    return static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(text.data()) -
                                    reinterpret_cast<std::uintptr_t>(pool_.data()));
  }

  // True unless [begin, end) lies wholly before, inside or after the value at [value_begin, value_end).
  [[nodiscard]] static constexpr bool straddles(std::size_t begin, std::size_t end, std::size_t value_begin,
                                                std::size_t value_end) noexcept {
    const auto before = end <= value_begin;
    const auto within = begin >= value_begin && end <= value_end;
    const auto after = begin >= value_end;
    return !before && !within && !after;
  }

  std::span<char> pool_;
  std::size_t used_ = 0u;
};

}  // namespace consulate::shell::detail

#endif
