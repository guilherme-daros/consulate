#ifndef CONSULATE_BLE_STACK_HPP
#define CONSULATE_BLE_STACK_HPP

// What Peripheral and Central share: BTstack's port (the run loop, the transport, the clock) and its setting up.

#include <cstdint>
#include <span>
#include <string_view>

#include "rp2040/ble/Controller.hpp"
#include "rp2040/ble/Pairing.hpp"

namespace rp2040::ble::stack {

// Once in a program, whoever asks: false for the second, or if the controller takes only packets that are too short.
[[nodiscard]] bool init(const Controller& controller) noexcept;
// The next poll() powers the controller on.
void start() noexcept;
void poll(std::uint32_t now_ms) noexcept;

[[nodiscard]] bool initialised() noexcept;
[[nodiscard]] bool started() noexcept;
[[nodiscard]] bool working() noexcept;  // the controller has been set up
[[nodiscard]] bool failed() noexcept;   // it cannot be reached: nothing more is read from it or sent to it

// After a pairing on `connection`: at most one bond for an address, and a place free for the next.
void tidy_bonds(std::uint16_t connection) noexcept;

// Sets up how pairing goes, for a side that can show a passkey (`shows`) or type one in.
void set_pairing(Pairing pairing, bool shows) noexcept;

}  // namespace rp2040::ble::stack

#endif
