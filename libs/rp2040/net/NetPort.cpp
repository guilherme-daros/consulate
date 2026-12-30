// The clock and the random numbers of lwIP, from the RP2040.

#include <cstdint>

#include "rp2040/hal/System.hpp"
#include "rp2040/hal/Timer.hpp"

extern "C" {

std::uint32_t sys_now(void) { return static_cast<std::uint32_t>(rp2040::hal::Timer{}.now_us() / 1000u); }

// For port numbers and DHCP transactions. Not for anything secret.
unsigned int consulate_lwip_rand(void) { return rp2040::hal::System{}.random_u32(); }

}  // extern "C"
