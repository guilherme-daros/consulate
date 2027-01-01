#ifndef CONSULATE_SHELL_HISTORY_HPP
#define CONSULATE_SHELL_HISTORY_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// Fixed-capacity command history for the consulate shell.
//
//   auto history = shell::History<256, 8>{};   // up to 8 lines, 256 bytes of text in total
//   history.add("led on");
//   history.prev();                             // "led on"  (Up arrow)
//   history.next();                             // ""        (Down arrow: back to the fresh line)
//
// Lines are stored back to back in a byte pool, oldest first. Adding a line evicts the oldest lines until it fits.
// Blank lines and a line equal to the newest entry are not stored. Nothing allocates. The non-template `HistoryBase`
// holds all the logic, so every `History<Bytes, Entries>` instantiation shares one copy of the code in flash.

namespace consulate::shell {

class HistoryBase {
 public:
  struct Entry {
    std::uint16_t offset = 0u;
    std::uint16_t length = 0u;
  };

  HistoryBase(const HistoryBase&) = delete;
  HistoryBase& operator=(const HistoryBase&) = delete;

  // Stores `line` as the newest entry and resets navigation. Returns false if the line was not stored (blank, a
  // repeat of the newest entry, or longer than the whole pool).
  bool add(std::string_view line) noexcept {
    reset_navigation();
    line = trimmed(line);
    if (line.empty() || line.size() > pool_.size()) {
      return false;
    }
    if (count_ > 0u && at(count_ - 1u) == line) {
      return false;
    }
    while (count_ == entries_.size() || line.size() > pool_.size() - used_) {
      evict_oldest();
    }
    entries_[count_] = Entry{static_cast<std::uint16_t>(used_), static_cast<std::uint16_t>(line.size())};
    for (auto i = std::size_t{0u}; i < line.size(); ++i) {
      pool_[used_ + i] = line[i];
    }
    used_ += line.size();
    ++count_;
    reset_navigation();
    return true;
  }

  // Entry `index`, counted from the oldest (0) to the newest (size() - 1).
  [[nodiscard]] std::string_view at(std::size_t index) const noexcept {
    const auto& entry = entries_[index];
    return std::string_view{pool_.data() + entry.offset, entry.length};
  }

  // Steps to the previous (older) entry, as the Up arrow does. Returns nullopt when already at the oldest entry or
  // when the history is empty.
  [[nodiscard]] std::optional<std::string_view> prev() noexcept {
    if (cursor_ == 0u) {
      return std::nullopt;
    }
    return at(--cursor_);
  }

  // Steps to the next (newer) entry, as the Down arrow does. Returns an empty view when stepping past the newest
  // entry (the caller restores the line the user was typing) and nullopt when not browsing history at all.
  [[nodiscard]] std::optional<std::string_view> next() noexcept {
    if (cursor_ >= count_) {
      return std::nullopt;
    }
    ++cursor_;
    return cursor_ == count_ ? std::string_view{} : at(cursor_);
  }

  [[nodiscard]] bool browsing() const noexcept { return cursor_ < count_; }
  void reset_navigation() noexcept { cursor_ = count_; }

  void clear() noexcept {
    count_ = 0u;
    used_ = 0u;
    cursor_ = 0u;
  }

  [[nodiscard]] std::size_t size() const noexcept { return count_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return entries_.size(); }
  [[nodiscard]] std::size_t bytes_used() const noexcept { return used_; }
  [[nodiscard]] std::size_t bytes_capacity() const noexcept { return pool_.size(); }

 protected:
  constexpr HistoryBase(std::span<char> pool, std::span<Entry> entries) noexcept : pool_(pool), entries_(entries) {}
  ~HistoryBase() = default;

 private:
  [[nodiscard]] static std::string_view trimmed(std::string_view line) noexcept {
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
      line.remove_prefix(1u);
    }
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) {
      line.remove_suffix(1u);
    }
    return line;
  }

  void evict_oldest() noexcept {
    if (count_ == 0u) {
      return;
    }
    const auto length = std::size_t{entries_[0].length};
    for (auto i = length; i < used_; ++i) {
      pool_[i - length] = pool_[i];
    }
    used_ -= length;
    for (auto i = std::size_t{1u}; i < count_; ++i) {
      entries_[i - 1u] = Entry{static_cast<std::uint16_t>(entries_[i].offset - length), entries_[i].length};
    }
    --count_;
  }

  std::span<char> pool_;
  std::span<Entry> entries_;
  std::size_t count_ = 0u;
  std::size_t used_ = 0u;
  std::size_t cursor_ = 0u;
};

// The arrays live in a base class listed before `HistoryBase`, so they exist (and their lifetime has begun) by the time
// `HistoryBase` takes spans of them.
template <std::size_t Bytes, std::size_t Entries>
struct HistoryStorage {
  std::array<char, Bytes> text{};
  std::array<HistoryBase::Entry, Entries> index{};
};

template <std::size_t Bytes, std::size_t Entries>
class History final : private HistoryStorage<Bytes, Entries>, public HistoryBase {
  static_assert(Entries > 0u, "History needs at least one entry");
  static_assert(Bytes > 0u && Bytes <= 65535u, "History text pool must be 1..65535 bytes");

 public:
  constexpr History() noexcept : HistoryBase(this->text, this->index) {}
};

}  // namespace consulate::shell

#endif
