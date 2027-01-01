#ifndef CONSULATE_SHELL_ENV_HPP
#define CONSULATE_SHELL_ENV_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "consulate/shell/Tokenizer.hpp"

// Fixed-capacity environment variables for the consulate shell (U-Boot `setenv` / `printenv` style).
//
//   auto env = shell::Env<8, 256>{};     // at most 8 variables, 256 bytes of key+value text in total
//   env.set("baud", "115200");
//   env.get("baud");                      // std::optional<std::string_view>{"115200"}
//   env.unset("baud");
//
// Variables keep their insertion order. Nothing allocates. The non-template `EnvBase` holds all the logic, so every
// `Env<Slots, Bytes>` instantiation shares one copy of the code in flash.

namespace consulate::shell {

enum class EnvError {
  None,
  InvalidName,  // empty, longer than 255 bytes, or containing characters other than [A-Za-z0-9_]
  NoSlot,       // all variable slots are in use
  NoSpace,      // the text pool is full
  Aliased,      // `value` points into the environment's own storage in a way that cannot be copied safely
};

[[nodiscard]] constexpr std::string_view to_string(EnvError error) noexcept {
  switch (error) {
    case EnvError::None:
      return "ok";
    case EnvError::InvalidName:
      return "invalid variable name";
    case EnvError::NoSlot:
      return "environment is full (no free variable slot)";
    case EnvError::NoSpace:
      return "environment is full (out of text space)";
    case EnvError::Aliased:
      return "value overlaps the environment's own storage";
  }
  return "unknown error";
}

class EnvBase {
 public:
  struct Slot {
    std::uint16_t offset = 0u;  // start of the key in the pool; the value follows the key
    std::uint16_t value_len = 0u;
    std::uint8_t key_len = 0u;
  };

  EnvBase(const EnvBase&) = delete;
  EnvBase& operator=(const EnvBase&) = delete;

  [[nodiscard]] static constexpr bool is_valid_name(std::string_view name) noexcept {
    if (name.empty() || name.size() > 255u) {
      return false;
    }
    for (const char ch : name) {
      if (!detail::is_name_char(ch)) {
        return false;
      }
    }
    return true;
  }

  // Creates the variable or replaces its value (keeping its position).
  [[nodiscard]] EnvError set(std::string_view name, std::string_view value) noexcept {
    if (!is_valid_name(name)) {
      return EnvError::InvalidName;
    }
    if (is_stale_view(name) || is_stale_view(value)) {
      return EnvError::Aliased;
    }
    if (const auto index = find(name); index.has_value()) {
      return replace_value(*index, value);
    }
    if (count_ >= slots_.size()) {
      return EnvError::NoSlot;
    }
    if (name.size() + value.size() > pool_.size() - used_) {
      return EnvError::NoSpace;
    }
    auto& slot = slots_[count_++];
    slot.offset = static_cast<std::uint16_t>(used_);
    slot.key_len = static_cast<std::uint8_t>(name.size());
    slot.value_len = static_cast<std::uint16_t>(value.size());
    copy_into(used_, name);
    copy_into(used_ + name.size(), value);
    used_ += name.size() + value.size();
    return EnvError::None;
  }

  [[nodiscard]] std::optional<std::string_view> get(std::string_view name) const noexcept {
    if (const auto index = find(name); index.has_value()) {
      return value_at(*index);
    }
    return std::nullopt;
  }

  [[nodiscard]] bool contains(std::string_view name) const noexcept { return find(name).has_value(); }

  // Removes the variable; returns whether it existed.
  bool unset(std::string_view name) noexcept {
    const auto index = find(name);
    if (!index.has_value()) {
      return false;
    }
    const auto& slot = slots_[*index];
    erase_bytes(slot.offset + slot.key_len, slot.value_len);
    erase_bytes(slot.offset, slot.key_len);
    for (auto i = *index; i + 1u < count_; ++i) {
      slots_[i] = slots_[i + 1u];
    }
    --count_;
    return true;
  }

  void clear() noexcept {
    count_ = 0u;
    used_ = 0u;
  }

  [[nodiscard]] std::size_t size() const noexcept { return count_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return slots_.size(); }
  [[nodiscard]] std::size_t bytes_used() const noexcept { return used_; }
  [[nodiscard]] std::size_t bytes_capacity() const noexcept { return pool_.size(); }

  [[nodiscard]] std::string_view key_at(std::size_t index) const noexcept {
    const auto& slot = slots_[index];
    return std::string_view{pool_.data() + slot.offset, slot.key_len};
  }

  [[nodiscard]] std::string_view value_at(std::size_t index) const noexcept {
    const auto& slot = slots_[index];
    return std::string_view{pool_.data() + slot.offset + slot.key_len, slot.value_len};
  }

  // Lookup callback for `shell::tokenize` so `$name` expands from this environment. `*this` must outlive the use.
  [[nodiscard]] VarResolver resolver() const noexcept {
    return VarResolver{
        [](const void* ctx, std::string_view name) noexcept { return static_cast<const EnvBase*>(ctx)->get(name); },
        this};
  }

 protected:
  constexpr EnvBase(std::span<char> pool, std::span<Slot> slots) noexcept : pool_(pool), slots_(slots) {}
  ~EnvBase() = default;

 private:
  [[nodiscard]] std::optional<std::size_t> find(std::string_view name) const noexcept {
    for (auto i = std::size_t{0u}; i < count_; ++i) {
      if (key_at(i) == name) {
        return i;
      }
    }
    return std::nullopt;
  }

  void copy_into(std::size_t offset, std::string_view text) noexcept {
    for (auto i = std::size_t{0u}; i < text.size(); ++i) {
      pool_[offset + i] = text[i];
    }
  }

  // Removes `length` bytes at `offset` from the pool and fixes the offsets of every entry stored after them.
  void erase_bytes(std::size_t offset, std::size_t length) noexcept {
    if (length == 0u) {
      return;
    }
    for (auto i = offset; i + length < used_; ++i) {
      pool_[i] = pool_[i + length];
    }
    used_ -= length;
    for (auto i = std::size_t{0u}; i < count_; ++i) {
      if (slots_[i].offset > offset) {
        slots_[i].offset = static_cast<std::uint16_t>(slots_[i].offset - length);
      }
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

  // Corrects the entries stored after entry `index` once its value has grown by `growth` (modulo 2^n if it shrank).
  void shift_entries_after(std::size_t index, std::size_t growth) noexcept {
    for (auto i = std::size_t{0u}; i < count_; ++i) {
      if (slots_[i].offset > slots_[index].offset) {
        slots_[i].offset = static_cast<std::uint16_t>(slots_[i].offset + growth);
      }
    }
  }

  // True when `text` points into the pool at or past the used part, i.e. a view kept across `unset`/`clear` that no
  // longer refers to live text. Views returned by `get`/`key_at`/`value_at` are invalidated by `unset` and `clear`.
  [[nodiscard]] bool is_stale_view(std::string_view text) const noexcept {
    return in_pool(text) && pool_offset(text) + text.size() > used_;
  }

  [[nodiscard]] bool can_resize(std::size_t from, std::size_t to) const noexcept {
    return to <= from || to - from <= pool_.size() - used_;
  }

  // Replaces the value of entry `index`, shifting the entries stored after it. `value` may point into the pool (for
  // example `set("a", *get("b"))`) as long as it lies wholly before the value being replaced, inside it, or wholly
  // after it; a view that straddles those regions is refused with `Aliased` before anything changes.
  [[nodiscard]] EnvError replace_value(std::size_t index, std::string_view value) noexcept {
    const auto old_length = std::size_t{slots_[index].value_len};
    if (!can_resize(old_length, value.size())) {
      return EnvError::NoSpace;
    }
    const auto value_offset = std::size_t{slots_[index].offset} + slots_[index].key_len;
    const auto tail_start = value_offset + old_length;

    const auto inside = in_pool(value);
    auto source = inside ? pool_offset(value) : std::size_t{0u};
    if (inside && straddles(source, source + value.size(), value_offset, tail_start)) {
      return EnvError::Aliased;
    }

    if (value.size() > old_length) {
      // Open a gap first; text that was in the shifted tail moves with it.
      const auto growth = value.size() - old_length;
      move_bytes(tail_start + growth, tail_start, used_ - tail_start);
      used_ += growth;
      if (inside && source >= tail_start) {
        source += growth;
      }
    }
    if (inside) {
      move_bytes(value_offset, source, value.size());
    } else {
      copy_into(value_offset, value);
    }
    if (value.size() < old_length) {
      // Close the gap only after the new text has been copied, since it may have come from the tail.
      move_bytes(value_offset + value.size(), tail_start, used_ - tail_start);
      used_ -= old_length - value.size();
    }

    shift_entries_after(index, value.size() - old_length);
    slots_[index].value_len = static_cast<std::uint16_t>(value.size());
    return EnvError::None;
  }

  std::span<char> pool_;
  std::span<Slot> slots_;
  std::size_t count_ = 0u;
  std::size_t used_ = 0u;
};

// The arrays live in a base class listed before `EnvBase`, so they exist (and their lifetime has begun) by the time
// `EnvBase` takes spans of them.
template <std::size_t Slots, std::size_t Bytes>
struct EnvStorage {
  std::array<char, Bytes> text{};
  std::array<EnvBase::Slot, Slots> entries{};
};

template <std::size_t Slots, std::size_t Bytes>
class Env final : private EnvStorage<Slots, Bytes>, public EnvBase {
  static_assert(Slots > 0u, "Env needs at least one slot");
  static_assert(Bytes > 0u && Bytes <= 65535u, "Env text pool must be 1..65535 bytes");

 public:
  constexpr Env() noexcept : EnvBase(this->text, this->entries) {}
};

}  // namespace consulate::shell

#endif
