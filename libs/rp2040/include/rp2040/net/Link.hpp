#ifndef CONSULATE_RP2040_NET_LINK_HPP
#define CONSULATE_RP2040_NET_LINK_HPP

#include <array>
#include <cstdint>
#include <span>

// A network interface, as net::Net uses it: Ethernet frames, without their checksum. The driver of the radio (or of
// whatever else carries them) fills one in, and it must outlive the program.

namespace rp2040::net {

struct Link {
  // Gets a frame, which is only there during the call, and calls nothing of the driver.
  using Receiver = void (*)(std::span<const std::uint8_t> frame) noexcept;

  std::array<std::uint8_t, 6> (*address)() noexcept;  // all zeros while the interface does not run
  bool (*up)() noexcept;                              // joined, or plugged in
  bool (*send)(std::span<const std::uint8_t> frame) noexcept;
  // The receiver runs in the main loop, inside poll() or another call to the driver, and never in an interrupt handler
  // or another task: a driver that gets its frames there keeps them until poll().
  void (*set_receiver)(Receiver receiver) noexcept;
  void (*poll)() noexcept;
};

}  // namespace rp2040::net

#endif
