#ifndef CONSULATE_MMIO_FIELD_HPP
#define CONSULATE_MMIO_FIELD_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/Ops.hpp"

namespace mmio {

// Multi-bit raw integer field
template <typename RegT, unsigned BitOffset, unsigned BitWidth>
struct Field {
  using RegisterType = RegT;
  using StorageType = typename RegT::StorageType;
  using ValueType = StorageType;

  static_assert(BitWidth > 0 && BitOffset + BitWidth <= sizeof(StorageType) * 8,
                "Bitfield exceeds register storage width!");

  static constexpr unsigned offset = BitOffset;
  static constexpr unsigned width = BitWidth;
  static constexpr StorageType raw_mask = detail::make_mask<StorageType, BitWidth>();
  static constexpr StorageType shifted_mask = static_cast<StorageType>(raw_mask << BitOffset);

  struct Value {
    using FieldType = Field;
    StorageType raw_value;

    // Kept whole: a value wider than the field traps where it is used.
    constexpr explicit Value(StorageType val) noexcept : raw_value(val) {}
    [[nodiscard]] constexpr StorageType shifted() const noexcept {
      if (raw_value > raw_mask) {
        RegT::OpsType::bad_value(0u, BadValueOp::Shifted, BitOffset, BitWidth, static_cast<std::uint32_t>(raw_value));
        __builtin_trap();  // in case bad_value() returns
      }
      return static_cast<StorageType>(raw_value << BitOffset);
    }
  };

  static constexpr Value value(StorageType val) noexcept { return Value{val}; }

  static constexpr ValueType extract(StorageType reg_val) noexcept {
    return static_cast<StorageType>((reg_val >> BitOffset) & raw_mask);
  }
};

// Strongly-typed enum bitfield
template <typename RegT, unsigned BitOffset, unsigned BitWidth, typename EnumT>
struct EnumField {
  using RegisterType = RegT;
  using StorageType = typename RegT::StorageType;
  using ValueType = EnumT;
  using EnumType = EnumT;

  static_assert(std::is_enum_v<EnumType>, "EnumT must be an enum or enum class");
  static_assert(sizeof(EnumType) <= sizeof(StorageType), "EnumT is wider than the register: its value would be cut");
  static_assert(BitWidth > 0 && BitOffset + BitWidth <= sizeof(StorageType) * 8,
                "EnumField exceeds register storage width!");

  static constexpr unsigned offset = BitOffset;
  static constexpr unsigned width = BitWidth;
  static constexpr StorageType raw_mask = detail::make_mask<StorageType, BitWidth>();
  static constexpr StorageType shifted_mask = static_cast<StorageType>(raw_mask << BitOffset);

  struct Value {
    using FieldType = EnumField;
    StorageType raw_value;

    constexpr explicit Value(EnumType e) noexcept
        : raw_value(static_cast<StorageType>(static_cast<std::underlying_type_t<EnumType>>(e))) {}
    [[nodiscard]] constexpr StorageType shifted() const noexcept {
      if (raw_value > raw_mask) {
        RegT::OpsType::bad_value(0u, BadValueOp::Shifted, BitOffset, BitWidth, static_cast<std::uint32_t>(raw_value));
        __builtin_trap();  // in case bad_value() returns
      }
      return static_cast<StorageType>(raw_value << BitOffset);
    }
  };

  static constexpr Value value(EnumType e) noexcept { return Value{e}; }

  static constexpr ValueType extract(StorageType reg_val) noexcept {
    return static_cast<EnumType>((reg_val >> BitOffset) & raw_mask);
  }
};

// 1-bit boolean flag field
template <typename RegT, unsigned BitOffset>
struct FlagField {
  using RegisterType = RegT;
  using StorageType = typename RegT::StorageType;
  using ValueType = bool;

  static_assert(BitOffset < sizeof(StorageType) * 8, "FlagField bit offset exceeds register storage width!");

  static constexpr unsigned offset = BitOffset;
  static constexpr unsigned width = 1;
  static constexpr StorageType raw_mask = StorageType{1};
  static constexpr StorageType shifted_mask = static_cast<StorageType>(StorageType{1} << BitOffset);

  struct Value {
    using FieldType = FlagField;
    StorageType raw_value;

    constexpr explicit Value(bool flag) noexcept : raw_value(flag ? StorageType{1} : StorageType{0}) {}
    [[nodiscard]] constexpr StorageType shifted() const noexcept {
      return static_cast<StorageType>(raw_value << BitOffset);
    }
  };

  static constexpr Value value(bool flag) noexcept { return Value{flag}; }
  static constexpr Value enable() noexcept { return Value{true}; }
  static constexpr Value disable() noexcept { return Value{false}; }

  static constexpr ValueType extract(StorageType reg_val) noexcept {
    return ((reg_val >> BitOffset) & StorageType{1}) != 0;
  }
};

}  // namespace mmio

#endif
