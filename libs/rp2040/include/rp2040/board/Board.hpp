#ifndef CONSULATE_RP2040_BOARD_BOARD_HPP
#define CONSULATE_RP2040_BOARD_BOARD_HPP

// The board the build is for (-DCONSULATE_BOARD=pico|pico_w), as rp2040::board::current. For programs that run on
// either; one that needs a particular board includes that board's header.

#include "rp2040/BinaryInfo.hpp"

#if defined(CONSULATE_BOARD_PICO_W) && CONSULATE_BOARD_PICO_W
#include "rp2040/board/PicoW.hpp"

namespace rp2040::board {
namespace current = pico_w;

// The LED's pins for picotool (BinaryInfo.hpp).
using LedInfo = binary_info::Pins<"CYW43 power|CYW43 data|CYW43 CS|CYW43 clock", current::LedPin>;
}  // namespace rp2040::board
#else
#include "rp2040/board/Pico.hpp"

namespace rp2040::board {
namespace current = pico;

using LedInfo = binary_info::Pins<"LED", current::LedPin>;
}  // namespace rp2040::board
#endif

#endif
