#ifndef CONSULATE_SHELL_ENV_HPP
#define CONSULATE_SHELL_ENV_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "consulate/shell/TextPool.hpp"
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
    // A view kept across `unset`/`clear` no longer refers to live text. Those calls invalidate the views returned by
    // `get`/`key_at`/`value_at`.
    if (pool_.is_stale_view(name) || pool_.is_stale_view(value)) {
      return EnvError::Aliased;
    }
    if (const auto index = find(name); index.has_value()) {
      return replace_value(*index, value);
    }
    if (count_ >= slots_.size()) {
      return EnvError::NoSlot;
    }
    if (name.size() + value.size() > pool_.available()) {
      return EnvError::NoSpace;
    }
    auto& slot = slots_[count_++];
    slot.offset = static_cast<std::uint16_t>(pool_.used());
    slot.key_len = static_cast<std::uint8_t>(name.size());
    slot.value_len = static_cast<std::uint16_t>(value.size());
    pool_.append(name);
    pool_.append(value);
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
    const auto length = std::size_t{slot.key_len} + slot.value_len;
    pool_.erase(slot.offset, length);
    shift_entries_after(*index, std::size_t{0u} - length);
    for (auto i = *index; i + 1u < count_; ++i) {
      slots_[i] = slots_[i + 1u];
    }
    --count_;
    return true;
  }

  void clear() noexcept {
    count_ = 0u;
    pool_.clear();
  }

  [[nodiscard]] std::size_t size() const noexcept { return count_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return slots_.size(); }
  [[nodiscard]] std::size_t bytes_used() const noexcept { return pool_.used(); }
  [[nodiscard]] std::size_t bytes_capacity() const noexcept { return pool_.capacity(); }

  [[nodiscard]] std::string_view key_at(std::size_t index) const noexcept {
    const auto& slot = slots_[index];
    return pool_.view(slot.offset, slot.key_len);
  }

  [[nodiscard]] std::string_view value_at(std::size_t index) const noexcept {
    const auto& slot = slots_[index];
    return pool_.view(std::size_t{slot.offset} + slot.key_len, slot.value_len);
  }

  // Lookup callback for `shell::tokenize` so `$name` expands from this environment. `*this` must outlive the use.
  [[nodiscard]] VarResolver resolver() const noexcept {
    return VarResolver{[](const void* ctx, std::string_view name) noexcept {
                         return static_cast<const EnvBase*>(ctx)->get(name);
                       },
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

  // Corrects the entries stored after entry `index` once its text has grown by `growth` (modulo 2^n if it shrank).
  void shift_entries_after(std::size_t index, std::size_t growth) noexcept {
    for (auto i = std::size_t{0u}; i < count_; ++i) {
      if (slots_[i].offset > slots_[index].offset) {
        slots_[i].offset = static_cast<std::uint16_t>(slots_[i].offset + growth);
      }
    }
  }

  // Replaces the value of entry `index`, shifting the entries stored after it. `value` may point into the pool (for
  // example `set("a", *get("b"))`) as long as it lies wholly before the value being replaced, inside it, or wholly
  // after it; a view that straddles those regions is refused with `Aliased` before anything changes.
  [[nodiscard]] EnvError replace_value(std::size_t index, std::string_view value) noexcept {
    const auto old_length = std::size_t{slots_[index].value_len};
    if (!pool_.can_resize(old_length, value.size())) {
      return EnvError::NoSpace;
    }
    const auto value_offset = std::size_t{slots_[index].offset} + slots_[index].key_len;
    if (pool_.crosses_edge(value, value_offset, old_length)) {
      return EnvError::Aliased;
    }
    pool_.replace(value_offset, old_length, value);
    shift_entries_after(index, value.size() - old_length);
    slots_[index].value_len = static_cast<std::uint16_t>(value.size());
    return EnvError::None;
  }

  detail::TextPool pool_;
  std::span<Slot> slots_;
  std::size_t count_ = 0u;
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
