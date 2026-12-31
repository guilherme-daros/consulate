#ifndef CONSULATE_BLE_STACK_HPP
#define CONSULATE_BLE_STACK_HPP

// What Peripheral and Central share: BTstack's port (the run loop, the transport, the clock) and its setting up.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "ble/BondStorage.hpp"
#include "ble/Controller.hpp"
#include "ble/Pairing.hpp"

namespace ble::stack {

// Once in a program, whoever asks: false for the second, or if the controller takes only packets that are too short.
[[nodiscard]] bool init(const Controller& controller) noexcept;
// Takes the bonds out of their storage. The next poll() powers the controller on.
void start() noexcept;
void poll(std::uint32_t now_ms) noexcept;

[[nodiscard]] bool initialised() noexcept;
[[nodiscard]] bool started() noexcept;
[[nodiscard]] bool working() noexcept;  // the controller has been set up
[[nodiscard]] bool failed() noexcept;   // it cannot be reached: nothing more is read from it or sent to it

// After a pairing on `connection`: at most one bond for an address, and a place free for the next.
void tidy_bonds(std::uint16_t connection) noexcept;

// Between init() and start(); `storage` must outlive the program.
void keep_bonds(const BondStorage& storage) noexcept;
[[nodiscard]] bool forget_bonds() noexcept;
[[nodiscard]] bool bonds_kept() noexcept;
[[nodiscard]] std::size_t bond_count() noexcept;

// Sets up how pairing goes, for a side that can show a passkey (`shows`) or type one in.
void set_pairing(Pairing pairing, bool shows) noexcept;

}  // namespace ble::stack

#endif
