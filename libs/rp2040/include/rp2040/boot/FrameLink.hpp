#ifndef CONSULATE_RP2040_BOOT_FRAME_LINK_HPP
#define CONSULATE_RP2040_BOOT_FRAME_LINK_HPP

#include <cstdint>
#include <span>

#include "rp2040/boot/UartBootFrame.hpp"

// The bootloader's end of the line to the host.

namespace rp2040::boot {

// Reads the host's frames and answers each of them over the transport.
template <typename Transport>
class FrameLink {
 public:
  explicit FrameLink(Transport& transport) noexcept : transport_{transport} {}

  FrameResult feed(std::uint8_t byte) noexcept { return reader_.feed(byte); }

  // The frame that was read last.
  [[nodiscard]] bool is_intact() const noexcept { return reader_.is_intact(); }
  [[nodiscard]] Command command() const noexcept { return reader_.command(); }
  [[nodiscard]] std::span<const std::uint8_t> payload() const noexcept { return reader_.payload(); }

  // Answers the frame that was read last.
  void reply(Status status, std::span<const std::uint8_t> payload = {}) noexcept {
    send_frame(transport_, status, reader_.seq(), payload);
  }

  void flush() noexcept { transport_.flush(); }

 private:
  Transport& transport_;
  FrameReader reader_{};
};

}  // namespace rp2040::boot

#endif
