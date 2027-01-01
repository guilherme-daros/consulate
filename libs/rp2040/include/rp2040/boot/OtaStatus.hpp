#ifndef CONSULATE_RP2040_BOOT_OTA_STATUS_HPP
#define CONSULATE_RP2040_BOOT_OTA_STATUS_HPP

#include <array>
#include <cstddef>
#include <cstdint>

// How an update from inside the running application went (see OtaUpdate.hpp).

namespace rp2040::boot {

enum class OtaStatus : std::uint8_t {
  Ok = 0u,
  NoTable,       // the device has no valid slot table (it was not installed by the bootloader)
  NoSlot,        // there is no slot other than the running one
  SlotBusy,      // that slot is protected: it is the only way back from a trial
  BadHeader,     // not a signed .rpimg header, or its counts do not match what was supplied
  WrongKey,      // signed by a key this device does not trust
  TooLarge,      // the image does not fit the slot
  BadRelocs,     // the relocation offsets are not strictly ascending words inside the image
  BadState,      // called out of order, or the table changed under the update
  TooMuchData,   // more bytes than the header announced
  Incomplete,    // finish() before all of the image arrived
  FlashFailed,   // an erase or program failed, or a page did not read back as written
  TableFailed,   // the slot table could not be written
  BadSignature,  // the signature does not match the data
  BadImage,      // the image has no sane vector table
  TooOld,        // a newer version has been confirmed on this device
};

namespace detail {

// In the order of OtaStatus. A test has the switch that a new status breaks.
inline constexpr auto kOtaStatusNames = std::array{
    "ok",
    "not started by the bootloader",
    "no other slot",
    "the other slot is the only way back",
    "not a signed image",
    "signed with another key",
    "too large for the slot",
    "damaged relocation offsets, or too many",
    "out of order",
    "more data than announced",
    "not all of it came",
    "the flash did not take it",
    "the slot table could not be written",
    "wrong signature",
    "not a program",
    "older than what has been confirmed here",
};
static_assert(kOtaStatusNames.size() == static_cast<std::size_t>(OtaStatus::TooOld) + 1u);

}  // namespace detail

[[nodiscard]] constexpr const char* name(OtaStatus status) noexcept {
  const auto index = static_cast<std::size_t>(status);
  return index < detail::kOtaStatusNames.size() ? detail::kOtaStatusNames[index] : "unknown";
}

}  // namespace rp2040::boot

#endif
