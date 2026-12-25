#include <cstddef>
#include <cstdint>

#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/SpinLock.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Scb.hpp"
#include "rp2040/regs/svd/Sio.hpp"
#include "rp2040/regs/types/Nvic.hpp"
#include "rp2040/regs/types/Resets.hpp"

// Standalone C++23 RP2040 vector table & cold-boot startup (zero pico-sdk).

extern "C" {

extern std::uint32_t _estack;
extern std::uint32_t _sidata;
extern std::uint32_t _sdata;
extern std::uint32_t _edata;
extern std::uint32_t _sbss;
extern std::uint32_t _ebss;

using InitFn = void (*)();
extern InitFn __init_array_start[];
extern InitFn __init_array_end[];

int rp2040_app_main() asm("main");

void Default_Handler() noexcept {
  while (true) {
    asm volatile("wfi");
  }
}

[[noreturn]] void Reset_Handler() noexcept;

#define WEAK_HANDLER(name) void name() noexcept __attribute__((weak, alias("Default_Handler")));

WEAK_HANDLER(NMI_Handler)
WEAK_HANDLER(HardFault_Handler)
WEAK_HANDLER(SVCall_Handler)
WEAK_HANDLER(PendSV_Handler)
WEAK_HANDLER(SysTick_Handler)

WEAK_HANDLER(TIMER_IRQ_0_Handler)
WEAK_HANDLER(TIMER_IRQ_1_Handler)
WEAK_HANDLER(TIMER_IRQ_2_Handler)
WEAK_HANDLER(TIMER_IRQ_3_Handler)
WEAK_HANDLER(PWM_IRQ_WRAP_Handler)
WEAK_HANDLER(USBCTRL_IRQ_Handler)
WEAK_HANDLER(XIP_IRQ_Handler)
WEAK_HANDLER(PIO0_IRQ_0_Handler)
WEAK_HANDLER(PIO0_IRQ_1_Handler)
WEAK_HANDLER(PIO1_IRQ_0_Handler)
WEAK_HANDLER(PIO1_IRQ_1_Handler)
WEAK_HANDLER(DMA_IRQ_0_Handler)
WEAK_HANDLER(DMA_IRQ_1_Handler)
WEAK_HANDLER(IO_IRQ_BANK0_Handler)
WEAK_HANDLER(IO_IRQ_QSPI_Handler)
WEAK_HANDLER(SIO_IRQ_PROC0_Handler)
WEAK_HANDLER(SIO_IRQ_PROC1_Handler)
WEAK_HANDLER(CLOCKS_IRQ_Handler)
WEAK_HANDLER(SPI0_IRQ_Handler)
WEAK_HANDLER(SPI1_IRQ_Handler)
WEAK_HANDLER(UART0_IRQ_Handler)
WEAK_HANDLER(UART1_IRQ_Handler)
WEAK_HANDLER(ADC_IRQ_FIFO_Handler)
WEAK_HANDLER(I2C0_IRQ_Handler)
WEAK_HANDLER(I2C1_IRQ_Handler)
WEAK_HANDLER(RTC_IRQ_Handler)
WEAK_HANDLER(SPARE_IRQ_0_Handler)
WEAK_HANDLER(SPARE_IRQ_1_Handler)
WEAK_HANDLER(SPARE_IRQ_2_Handler)
WEAK_HANDLER(SPARE_IRQ_3_Handler)
WEAK_HANDLER(SPARE_IRQ_4_Handler)
WEAK_HANDLER(SPARE_IRQ_5_Handler)

#undef WEAK_HANDLER

}  // extern "C"

namespace {

union VectorEntry {
  const void* stack_top;
  void (*handler)();
};

static_assert(sizeof(VectorEntry) == sizeof(std::uint32_t));

alignas(256) VectorEntry g_ram_vectors[rp2040::regs::kVtableEntryCount];

}  // namespace

__attribute__((section(".vectors"), used)) const VectorEntry g_flash_vectors[rp2040::regs::kVtableEntryCount] = {
    {.stack_top = &_estack},
    {.handler = Reset_Handler},
    {.handler = NMI_Handler},
    {.handler = HardFault_Handler},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = SVCall_Handler},
    {.handler = nullptr},
    {.handler = nullptr},
    {.handler = PendSV_Handler},
    {.handler = SysTick_Handler},
    // External RP2040 IRQs 0..31
    {.handler = TIMER_IRQ_0_Handler},
    {.handler = TIMER_IRQ_1_Handler},
    {.handler = TIMER_IRQ_2_Handler},
    {.handler = TIMER_IRQ_3_Handler},
    {.handler = PWM_IRQ_WRAP_Handler},
    {.handler = USBCTRL_IRQ_Handler},
    {.handler = XIP_IRQ_Handler},
    {.handler = PIO0_IRQ_0_Handler},
    {.handler = PIO0_IRQ_1_Handler},
    {.handler = PIO1_IRQ_0_Handler},
    {.handler = PIO1_IRQ_1_Handler},
    {.handler = DMA_IRQ_0_Handler},
    {.handler = DMA_IRQ_1_Handler},
    {.handler = IO_IRQ_BANK0_Handler},
    {.handler = IO_IRQ_QSPI_Handler},
    {.handler = SIO_IRQ_PROC0_Handler},
    {.handler = SIO_IRQ_PROC1_Handler},
    {.handler = CLOCKS_IRQ_Handler},
    {.handler = SPI0_IRQ_Handler},
    {.handler = SPI1_IRQ_Handler},
    {.handler = UART0_IRQ_Handler},
    {.handler = UART1_IRQ_Handler},
    {.handler = ADC_IRQ_FIFO_Handler},
    {.handler = I2C0_IRQ_Handler},
    {.handler = I2C1_IRQ_Handler},
    {.handler = RTC_IRQ_Handler},
    {.handler = SPARE_IRQ_0_Handler},
    {.handler = SPARE_IRQ_1_Handler},
    {.handler = SPARE_IRQ_2_Handler},
    {.handler = SPARE_IRQ_3_Handler},
    {.handler = SPARE_IRQ_4_Handler},
    {.handler = SPARE_IRQ_5_Handler},
};

extern "C" [[noreturn]] void Reset_Handler() noexcept {
  // 1. Copy .data from Flash (LMA) to SRAM (VMA)
  const std::uint32_t* src = &_sidata;
  for (std::uint32_t* dst = &_sdata; dst < &_edata; ++dst, ++src) {
    *dst = *src;
  }

  // 2. Zero .bss in SRAM
  for (std::uint32_t* dst = &_sbss; dst < &_ebss; ++dst) {
    *dst = 0u;
  }

  // 3. Relocate vector table to SRAM so rp2040::hal::Nvic::set_handler() works dynamically
  for (std::size_t i = 0; i < rp2040::regs::kVtableEntryCount; ++i) {
    g_ram_vectors[i] = g_flash_vectors[i];
  }
  rp2040::regs::svd::scb().vtor.write_raw(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(g_ram_vectors)));
  asm volatile("dsb\n\tisb" ::: "memory");

  // 4. Bring up XOSC (12 MHz), PLL_SYS (125 MHz), PLL_USB (48 MHz), clocks, and 1 MHz TIMER tick
  rp2040::hal::Clocks{}.init_default_125mhz();

  // 5. Release core peripherals from reset before entering application code
  rp2040::hal::Resets{}
      .unreset_block_blocking<rp2040::hal::ResetBlock::IoBank0, rp2040::hal::ResetBlock::PadsBank0,
                              rp2040::hal::ResetBlock::Timer, rp2040::hal::ResetBlock::Pwm>();

  // 6. Free the spinlocks: a reset of the core alone, as a debugger may do, leaves them as they were
  for (auto lock = 0u; lock < rp2040::hal::kSpinLockCount; ++lock) {
    (&rp2040::regs::svd::sio().spinlock0 + lock)->write_raw(1u);
  }

  // 7. Run global C++ constructors
  for (InitFn* ctor = __init_array_start; ctor < __init_array_end; ++ctor) {
    (*ctor)();
  }

  // 8. Enter application main()
  (void)rp2040_app_main();

  while (true) {
    asm volatile("wfi");
  }
}
