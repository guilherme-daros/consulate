#ifndef CONSULATE_RP2040_BOOT_INSTALL_COMMANDS_HPP
#define CONSULATE_RP2040_BOOT_INSTALL_COMMANDS_HPP

#include <array>
#include <cstdint>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/FrameLink.hpp"
#include "rp2040/boot/SlotInstaller.hpp"
#include "rp2040/boot/UartBootFrame.hpp"

// The host commands that put an image into the target slot.

namespace rp2040::boot::detail {

template <typename Transport, typename FlashBackend>
void handle_verify(FrameLink<Transport>& link, SlotInstaller<FlashBackend>& installer) noexcept {
  const auto result = installer.verify(link.payload());
  if (!result.crc.has_value()) {
    link.reply(result.status);
    return;
  }
  auto crc = std::array<std::uint8_t, 4>{};
  write_u32_le(crc.data(), *result.crc);
  link.reply(result.status, crc);
}

// Answers SignedBegin and Signature. False, and no answer, for any other command or without a signing key.
template <typename Transport, typename FlashBackend>
[[nodiscard]] bool handle_signed_command(FrameLink<Transport>& link, SlotInstaller<FlashBackend>& installer) noexcept {
  if (!installer.signature().has_key()) {
    return false;
  }
  switch (link.command()) {
    case Command::SignedBegin:
      link.reply(installer.begin_signed(link.payload()));
      return true;
    case Command::Signature:
      link.reply(installer.signature().check(link.payload()));
      return true;
    default:
      return false;
  }
}

// Answers the command that was read last if it is about installing an image. False, and no answer, if it is not.
// `before_erase`: see SlotInstaller::erase().
template <typename Transport, typename FlashBackend, typename Fn>
[[nodiscard]] bool handle_install_command(FrameLink<Transport>& link, SlotInstaller<FlashBackend>& installer,
                                          const Fn& before_erase) noexcept {
  switch (link.command()) {
    case Command::Erase:
      link.reply(installer.erase(link.payload(), before_erase));
      return true;
    case Command::Write:
      link.reply(installer.write(link.payload()));
      return true;
    case Command::Verify:
      handle_verify(link, installer);
      return true;
    case Command::Relocs:
      link.reply(installer.take_relocs(link.payload()));
      return true;
    default:
      return handle_signed_command(link, installer);
  }
}

}  // namespace rp2040::boot::detail

#endif
