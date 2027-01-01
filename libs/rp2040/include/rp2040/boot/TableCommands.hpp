#ifndef CONSULATE_RP2040_BOOT_TABLE_COMMANDS_HPP
#define CONSULATE_RP2040_BOOT_TABLE_COMMANDS_HPP

#include <array>
#include <cstdint>
#include <span>

#include "rp2040/boot/BootSlots.hpp"
#include "rp2040/boot/FrameLink.hpp"
#include "rp2040/boot/SlotRecords.hpp"
#include "rp2040/boot/UartBootFrame.hpp"

// The host commands that read and change the slot table.

namespace rp2040::boot::detail {

template <typename Transport, typename FlashBackend>
void handle_table(FrameLink<Transport>& link, const SlotRecords<FlashBackend>& records) noexcept {
  const auto payload = link.payload();
  auto bytes = std::array<std::uint8_t, kTableReplyBytes>{};
  const auto size = records.write_reply(bytes, payload.size() == 1u && payload[0] == 1u);
  link.reply(Status::Ok, std::span{bytes}.first(size));
}

template <typename FlashBackend>
[[nodiscard]] Status activate_slot(const BootSlots<FlashBackend>& slots, SlotRecords<FlashBackend>& records,
                                   std::span<const std::uint8_t> payload) noexcept {
  if (payload.size() != 2u) {
    return Status::InvalidLength;
  }
  if (payload[1] > 1u) {
    return Status::BadState;
  }
  if (!slots.has_image(payload[0])) {
    return payload[0] >= slots.count() ? Status::OutOfBounds : Status::InvalidApp;
  }
  return records.activate_slot(payload[0], payload[1] == 1u);
}

// Answers the command that was read last if it is about the slot table. False, and no answer, if it is not or if there
// is no table.
template <typename Transport, typename FlashBackend>
[[nodiscard]] bool handle_table_command(FrameLink<Transport>& link, const BootSlots<FlashBackend>& slots,
                                        SlotRecords<FlashBackend>& records) noexcept {
  if (!records.has_table()) {
    return false;
  }
  switch (link.command()) {
    case Command::Table:
      handle_table(link, records);
      return true;
    case Command::Activate:
      link.reply(activate_slot(slots, records, link.payload()));
      return true;
    case Command::Confirm:
      link.reply(records.confirm_active());
      return true;
    case Command::Rollback:
      link.reply(records.roll_back());
      return true;
    default:
      return false;
  }
}

}  // namespace rp2040::boot::detail

#endif
