#ifndef CONSULATE_TESTS_SUPPORT_PINBOARD_HPP
#define CONSULATE_TESTS_SUPPORT_PINBOARD_HPP

#include "mmio/Ops.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/IoBank0.hpp"
#include "rp2040/regs/svd/PadsBank0.hpp"
#include "rp2040/regs/svd/Sio.hpp"

namespace test_support {

// Simulated GPIO bank: hands out GpioPin<N> objects that act on simulated IO / pad / SIO registers, so a test can see
// which function and pull a HAL driver gave a pin.
template <typename Ops>
struct PinBoardOf {
  rp2040::regs::svd::IoBank0<Ops> io{};
  rp2040::regs::svd::PadsBank0<Ops> pads{};
  rp2040::regs::svd::Sio<Ops> sio{};

  template <unsigned N>
  auto pin() noexcept {
    return rp2040::hal::GpioPin<N, Ops>(io, pads, sio);
  }
};
using PinBoard = PinBoardOf<mmio::MemoryOps>;

}  // namespace test_support

#endif
