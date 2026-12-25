#ifndef CONSULATE_MMIO_REGISTER_HPP
#define CONSULATE_MMIO_REGISTER_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Trap.hpp"

namespace mmio {

template <typename RegT>
void simulate_hw_state(RegT& reg, typename RegT::StorageType raw_val) noexcept;

// Zero-overhead MMIO Register: standard-layout, volatile, access-checked.
template <typename DerivedT, typename AccessPolicy, typename AtomicOps = Rp2040AtomicOps,
          typename StorageT = std::uint32_t>
class Register {
  // The RP2040's bus is 32 bits wide: a wider register would take two accesses, which can see (or leave) half an
  // update.
  static_assert(sizeof(StorageT) <= sizeof(std::uint32_t), "A register is at most 32 bits: wider takes two accesses");

 public:
  using StorageType = StorageT;
  using AccessType = AccessPolicy;

  Register() = default;
  Register(const Register&) = delete;
  Register& operator=(const Register&) = delete;

  // Raw register read
  StorageType read() const noexcept
    requires access::Readable<AccessPolicy>
  {
    return AtomicOps::raw_read(&raw_);
  }

  // Unified typed field read (returns StorageType, EnumType, or bool)
  template <typename FieldT>
  typename FieldT::ValueType read() const noexcept
    requires access::Readable<AccessPolicy>
  {
    static_assert(std::is_same_v<typename FieldT::RegisterType, DerivedT>,
                  "Error: Attempted to read a field belonging to a different register!");
    return FieldT::extract(read());
  }

  // Raw full register overwrite (single store, no read)
  void write_raw(StorageType val) noexcept
    requires access::Writable<AccessPolicy>
  {
    AtomicOps::raw_write(&raw_, val);
  }

  // Full register overwrite from 0 (single store, no read; ideal for init/WO)
  template <typename... FieldValues>
  void write(FieldValues... fields) noexcept
    requires access::Writable<AccessPolicy>
  {
    static_assert(sizeof...(FieldValues) > 0, "Error: write() requires at least one field value!");
    static_assert((std::is_same_v<typename FieldValues::FieldType::RegisterType, DerivedT> && ...),
                  "Error: Attempted to write a field belonging to a different register!");
    static_assert(!detail::has_overlapping_masks<StorageType>(FieldValues::FieldType::shifted_mask...),
                  "Error: Duplicate or overlapping bitfields in write()!");

    (check_fits(fields, BadValueOp::Write), ...);
    StorageType value = 0;
    ((value |= static_cast<StorageType>((fields.raw_value << FieldValues::FieldType::offset) &
                                        FieldValues::FieldType::shifted_mask)),
     ...);
    AtomicOps::raw_write(&raw_, value);
  }

  // Atomic masked update via RP2040 XOR alias (hw_write_masked)
  template <typename... FieldValues>
  void modify(FieldValues... fields) noexcept
    requires access::Modifiable<AccessPolicy>
  {
    static_assert(sizeof...(FieldValues) > 0, "Error: modify() requires at least one field value!");
    static_assert((std::is_same_v<typename FieldValues::FieldType::RegisterType, DerivedT> && ...),
                  "Error: Attempted to modify a field belonging to a different register!");
    static_assert(!detail::has_overlapping_masks<StorageType>(FieldValues::FieldType::shifted_mask...),
                  "Error: Duplicate or overlapping bitfields in modify()!");

    constexpr StorageType mask = (FieldValues::FieldType::shifted_mask | ...);
    (check_fits(fields, BadValueOp::Modify), ...);
    StorageType values = 0;
    ((values |= static_cast<StorageType>((fields.raw_value << FieldValues::FieldType::offset) &
                                         FieldValues::FieldType::shifted_mask)),
     ...);
    AtomicOps::write_masked(&raw_, values, mask);
  }

  // Atomic single-store SET (+0x2000 alias) for 1-bit FlagFields
  template <typename... Fields>
  void set() noexcept
    requires access::Modifiable<AccessPolicy>
  {
    static_assert(sizeof...(Fields) > 0, "Error: set() requires at least one field!");
    static_assert((std::is_same_v<typename Fields::RegisterType, DerivedT> && ...),
                  "Error: Attempted to set a field belonging to a different register!");
    static_assert(((Fields::width == 1) && ...),
                  "Error: set() only accepts 1-bit FlagFields (use modify() for multi-bit fields)!");
    static_assert(!detail::has_overlapping_masks<StorageType>(Fields::shifted_mask...),
                  "Error: Duplicate or overlapping bitfields in set()!");

    constexpr StorageType mask = (Fields::shifted_mask | ...);
    AtomicOps::atomic_set(&raw_, mask);
  }

  // Atomic single-store CLEAR (+0x3000 alias) for any field(s)
  template <typename... Fields>
  void clear() noexcept
    requires access::Modifiable<AccessPolicy>
  {
    static_assert(sizeof...(Fields) > 0, "Error: clear() requires at least one field!");
    static_assert((std::is_same_v<typename Fields::RegisterType, DerivedT> && ...),
                  "Error: Attempted to clear a field belonging to a different register!");
    static_assert(!detail::has_overlapping_masks<StorageType>(Fields::shifted_mask...),
                  "Error: Duplicate or overlapping bitfields in clear()!");

    constexpr StorageType mask = (Fields::shifted_mask | ...);
    AtomicOps::atomic_clr(&raw_, mask);
  }

  // Atomic single-store XOR/TOGGLE (+0x1000 alias) for 1-bit FlagFields
  template <typename... Fields>
  void toggle() noexcept
    requires access::Modifiable<AccessPolicy>
  {
    static_assert(sizeof...(Fields) > 0, "Error: toggle() requires at least one field!");
    static_assert((std::is_same_v<typename Fields::RegisterType, DerivedT> && ...),
                  "Error: Attempted to toggle a field belonging to a different register!");
    static_assert(((Fields::width == 1) && ...), "Error: toggle() only accepts 1-bit FlagFields!");
    static_assert(!detail::has_overlapping_masks<StorageType>(Fields::shifted_mask...),
                  "Error: Duplicate or overlapping bitfields in toggle()!");

    constexpr StorageType mask = (Fields::shifted_mask | ...);
    AtomicOps::atomic_xor(&raw_, mask);
  }

  // Write-1-to-Clear (single store, no read; e.g. UARTICR)
  template <typename... Fields>
  void clear_flags() noexcept
    requires access::WriteOneToClear<AccessPolicy>
  {
    static_assert(sizeof...(Fields) > 0, "Error: clear_flags() requires at least one flag!");
    static_assert((std::is_same_v<typename Fields::RegisterType, DerivedT> && ...),
                  "Error: Attempted to clear a flag belonging to a different register!");
    static_assert(((Fields::width == 1) && ...), "Error: clear_flags() only accepts 1-bit FlagFields!");
    static_assert(!detail::has_overlapping_masks<StorageType>(Fields::shifted_mask...),
                  "Error: Duplicate or overlapping flags in clear_flags()!");

    constexpr StorageType mask = (Fields::shifted_mask | ...);
    AtomicOps::raw_write(&raw_, mask);
  }

  // Runtime-mask atomic alias ops (useful for packed registers like IO_BANK0 INTE/INTF/INTR)
  void set_mask(StorageType mask) noexcept
    requires access::Modifiable<AccessPolicy>
  {
    AtomicOps::atomic_set(&raw_, mask);
  }

  void clear_mask(StorageType mask) noexcept
    requires access::Modifiable<AccessPolicy>
  {
    AtomicOps::atomic_clr(&raw_, mask);
  }

  void toggle_mask(StorageType mask) noexcept
    requires access::Modifiable<AccessPolicy>
  {
    AtomicOps::atomic_xor(&raw_, mask);
  }

  void clear_flags_mask(StorageType mask) noexcept
    requires access::WriteOneToClear<AccessPolicy>
  {
    AtomicOps::raw_write(&raw_, mask);
  }

 private:
  template <typename FieldValue>
  void check_fits(const FieldValue& field, BadValueOp op) const noexcept {
    using FieldType = typename FieldValue::FieldType;
    if constexpr (!std::is_same_v<typename FieldType::ValueType, bool>) {  // a flag always fits
      if (field.raw_value > FieldType::raw_mask) {
        trap_bad_value(reinterpret_cast<std::uintptr_t>(&raw_), pack_bad_value(op, FieldType::offset, FieldType::width),
                       static_cast<std::uint32_t>(field.raw_value));
      }
    }
  }

  template <typename RegT>
  friend void simulate_hw_state(RegT& reg, typename RegT::StorageType raw_val) noexcept;

  volatile StorageType raw_;
};

// Host-only helper to emulate hardware updating RO/status registers in tests.
template <typename RegT>
void simulate_hw_state(RegT& reg, typename RegT::StorageType raw_val) noexcept {
  reg.raw_ = raw_val;
}

}  // namespace mmio

#endif
