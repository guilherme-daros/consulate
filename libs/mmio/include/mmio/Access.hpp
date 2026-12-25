#ifndef CONSULATE_MMIO_ACCESS_HPP
#define CONSULATE_MMIO_ACCESS_HPP

#include <cstdint>
#include <initializer_list>

namespace mmio {

namespace detail {

template <typename StorageT, unsigned BitWidth>
constexpr StorageT make_mask() noexcept {
  if constexpr (BitWidth == sizeof(StorageT) * 8) {
    return ~StorageT{0};
  } else {
    return static_cast<StorageT>((StorageT{1} << BitWidth) - 1u);
  }
}

template <typename StorageT, typename... Masks>
constexpr bool has_overlapping_masks(Masks... masks) noexcept {
  if constexpr (sizeof...(Masks) < 2) {
    return false;
  } else {
    StorageT seen = 0;
    for (StorageT m : {static_cast<StorageT>(masks)...}) {
      if ((seen & m) != 0) {
        return true;
      }
      seen |= m;
    }
    return false;
  }
}

}  // namespace detail

namespace access {

// Read-only status/flag register (e.g. FIFO flags)
struct RO {
  static constexpr bool can_read = true;
  static constexpr bool can_write = false;
  static constexpr bool can_modify = false;
  static constexpr bool can_w1c = false;
};

// Write-only register
struct WO {
  static constexpr bool can_read = false;
  static constexpr bool can_write = true;
  static constexpr bool can_modify = false;
  static constexpr bool can_w1c = false;
};

// Read-write register supporting full writes & atomic bit updates (e.g. a control register)
struct RW {
  static constexpr bool can_read = true;
  static constexpr bool can_write = true;
  static constexpr bool can_modify = true;
  static constexpr bool can_w1c = false;
};

// Read/write register with hardware side effects on read/write (e.g. a data
// register that pushes/pops a FIFO): read() and write() are valid, but
// read-modify-write / atomic bit updates are forbidden.
struct Fifo {
  static constexpr bool can_read = true;
  static constexpr bool can_write = true;
  static constexpr bool can_modify = false;
  static constexpr bool can_w1c = false;
};

// Write-1-to-Clear register (e.g. interrupt clear): writing 1 clears the flag, writing
// 0 has no effect. Read and RMW are disallowed so unrelated flags are never
// accidentally cleared.
struct W1C {
  static constexpr bool can_read = false;
  static constexpr bool can_write = false;
  static constexpr bool can_modify = false;
  static constexpr bool can_w1c = true;
};

// Readable Write-1-to-Clear register (e.g. interrupt status): reading inspects raw
// interrupt flags, writing 1 clears them; RMW is disallowed so unrelated flags
// are never accidentally cleared.
struct RW1C {
  static constexpr bool can_read = true;
  static constexpr bool can_write = false;
  static constexpr bool can_modify = false;
  static constexpr bool can_w1c = true;
};

template <typename Policy>
concept Readable = Policy::can_read;

template <typename Policy>
concept Writable = Policy::can_write;

template <typename Policy>
concept Modifiable = Policy::can_modify;

template <typename Policy>
concept WriteOneToClear = Policy::can_w1c;

}  // namespace access

}  // namespace mmio

#endif
