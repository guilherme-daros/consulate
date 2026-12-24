#ifndef CONSULATE_RP2040_REGS_TYPES_IOBANK0_HPP
#define CONSULATE_RP2040_REGS_TYPES_IOBANK0_HPP

#include <cstddef>
#include <cstdint>

// What the IO_BANK0 register values mean, and access to a core's interrupt registers.

namespace rp2040::regs {

inline constexpr unsigned kNumBank0Gpios = 30u;

enum class GpioFunction : std::uint32_t {
  Xip = 0,
  Spi = 1,
  Uart = 2,
  I2c = 3,
  Pwm = 4,
  Sio = 5,
  Pio0 = 6,
  Pio1 = 7,
  Gpck = 8,
  Usb = 9,
  Null = 0x1f,
};

enum class SignalOverride : std::uint32_t {
  Normal = 0,
  Invert = 1,
  Low = 2,
  High = 3,
};

// Mixed into svd::IoBank0.
template <typename Derived, typename AtomicOps>
struct IoIrqCtrlAccess {
  [[nodiscard]] auto& irq_ctrl_for_core(std::uint32_t core) noexcept {
    auto& self = static_cast<Derived&>(*this);
    return (core == 0u) ? self.proc0_irq_ctrl : self.proc1_irq_ctrl;
  }
  [[nodiscard]] const auto& irq_ctrl_for_core(std::uint32_t core) const noexcept {
    const auto& self = static_cast<const Derived&>(*this);
    return (core == 0u) ? self.proc0_irq_ctrl : self.proc1_irq_ctrl;
  }
};

}  // namespace rp2040::regs

#endif
