#include <cstdint>

#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/hal/Watchdog.hpp"

// Opt-in HardFault handler for RP2040 images (zero pico-sdk). Add `FAULT_REPORT` to `add_rp2040_demo` /
// `add_rp2040_bootloaded_app` to link it; without it a fault spins in the startup code's Default_Handler.
//
// On a HardFault it records the stacked registers in the SRAM fault slot (see FaultReport.hpp) and reboots through the
// watchdog. It does not touch USB or UART, which may be what faulted. The next image to run reads the slot.

namespace {

// `frame` is the exception frame the core pushed: r0, r1, r2, r3, r12, lr, pc, xPSR.
[[noreturn]] void report_fault_and_reboot(const std::uint32_t* frame) {
  // The core pads the frame to 8 bytes when needed and says so in xPSR bit 9.
  const auto padding = (frame[7] >> 9u) & 1u ? 4u : 0u;
  const auto sp = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(frame) + 32u + padding);
  rp2040::boot::record_fault(rp2040::boot::__fault_slot, {.r0 = frame[0],
                                                          .r1 = frame[1],
                                                          .r2 = frame[2],
                                                          .r3 = frame[3],
                                                          .r12 = frame[4],
                                                          .lr = frame[5],
                                                          .pc = frame[6],
                                                          .xpsr = frame[7],
                                                          .sp = sp});
  auto watchdog = rp2040::hal::Watchdog{};
  watchdog.reboot(0u);
  while (true) {
    asm volatile("wfi");
  }
}

}  // namespace

// Overrides the weak HardFault_Handler of Startup.cpp. Bit 2 of EXC_RETURN (in lr) says whether the frame is on the
// main or the process stack; the trampoline finds it and passes it to the function above.
extern "C" [[gnu::naked, gnu::used]] void HardFault_Handler() {
  asm volatile(
      "movs r0, #4\n"
      "mov r1, lr\n"
      "tst r0, r1\n"
      "bne 1f\n"
      "mrs r0, msp\n"
      "b 2f\n"
      "1:\n"
      "mrs r0, psp\n"
      "2:\n"
      "bl %c0\n"
      :
      : "i"(&report_fault_and_reboot));
}
