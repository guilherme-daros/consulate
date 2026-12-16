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

  [[nodiscard]] EnvError replace_value(std::size_t index, std::string_view value) noexcept {
    const auto old_len = std::size_t{slots_[index].value_len};
    if (value.size() > old_len && value.size() - old_len > pool_.size() - used_) {
      return EnvError::NoSpace;
    }
    const auto value_offset = std::size_t{slots_[index].offset} + slots_[index].key_len;
    const auto tail_start = value_offset + old_len;
    if (value.size() > old_len) {
      const auto grow = value.size() - old_len;
      for (auto i = used_; i > tail_start; --i) {
        pool_[i - 1u + grow] = pool_[i - 1u];
      }
      used_ += grow;
    } else if (value.size() < old_len) {
      const auto shrink = old_len - value.size();
      for (auto i = tail_start; i < used_; ++i) {
        pool_[i - shrink] = pool_[i];
      }
      used_ -= shrink;
    }
    copy_into(value_offset, value);
    for (auto i = std::size_t{0u}; i < count_; ++i) {
      if (slots_[i].offset > slots_[index].offset) {
        slots_[i].offset = static_cast<std::uint16_t>(slots_[i].offset + value.size() - old_len);
      }
    }
    slots_[index].value_len = static_cast<std::uint16_t>(value.size());
    return EnvError::None;
  }

  std::span<char> pool_;
  std::span<Slot> slots_;
  std::size_t count_ = 0u;
  std::size_t used_ = 0u;
};

template <std::size_t Slots, std::size_t Bytes>
class Env final : public EnvBase {
  static_assert(Slots > 0u, "Env needs at least one slot");
  static_assert(Bytes > 0u && Bytes <= 65535u, "Env text pool must be 1..65535 bytes");

 public:
  constexpr Env() noexcept : EnvBase(pool_, slots_) {}

 private:
  std::array<char, Bytes> pool_{};
  std::array<Slot, Slots> slots_{};
};

}  // namespace consulate::shell

#endif
