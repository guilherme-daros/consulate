/* Standalone bare-metal RP2040 Application Linker Script (loaded by UART Bootloader at 0x10008000).
 *
 * Flash layout:
 *   0x10000000 .. 0x10007FFF  (32 KB)   : UART Bootloader (owns boot2_w25q080)
 *   0x10008000 .. 0x101FFFFF  (2016 KB) : Application Slot (starts directly at .vectors)
 */

MEMORY {
  FLASH (rx)  : ORIGIN = 0x10008000, LENGTH = 2016K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}

ENTRY(Reset_Handler)

SECTIONS {
  /* 1. Cortex-M0+ vector table directly at 0x10008000 (256-byte aligned for VTOR) */
  .vectors ORIGIN(FLASH) : ALIGN(256) {
    KEEP(*(.vectors))
  } > FLASH
  ASSERT(. >= ORIGIN(FLASH) + 0xC0, ".vectors must be present at 0x10008000!")

  /* 2. Code & read-only data in XIP Flash */
  .text : ALIGN(4) {
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
  } > FLASH

  /* Shell commands declared as `constexpr shell::Node` in this section (consulate/shell/Section.hpp): one node per command,
   * read in place from flash by shell::SectionRegistry. Empty if no command is declared. */
  consulate_cmds : ALIGN(4) {
    PROVIDE_HIDDEN(__start_consulate_cmds = .);
    KEEP(*(consulate_cmds))
    PROVIDE_HIDDEN(__stop_consulate_cmds = .);
  } > FLASH

  /* 3. Global C++ constructor table */
  .init_array : ALIGN(4) {
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
    KEEP(*(.init_array .ctors))
    __init_array_end = .;
  } > FLASH

  /* 4. Initialized read-write data + RAM-resident time-critical code (copied from Flash by Reset_Handler) */
  .data : ALIGN(4) {
    _sdata = .;
    *(.time_critical*)
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT > FLASH
  _sidata = LOADADDR(.data);

  /* 5. Zero-initialized data in SRAM */
  .bss (NOLOAD) : ALIGN(4) {
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  /* HardFault record (rp2040/boot/FaultReport.hpp): a fixed 64-byte block at the top of the RAM this script uses
   * (0x2003FE00), outside .data/.bss, so it survives the watchdog reset that follows a fault and every image (bootloader
   * and apps) finds it at the same address. The bootrom's boot2 area is higher up (0x20041F00). The stack grows down
   * from just below the record. */
  __fault_slot = ORIGIN(RAM) + LENGTH(RAM) - 0x200;  /* 0x2003FE00 */
  ASSERT(_ebss <= __fault_slot, "RAM is full: .data/.bss run into the fault record")

  /* Top of the stack (8-byte aligned per ARM AAPCS) */
  _estack = __fault_slot;

  /DISCARD/ : {
    *(.ARM.exidx*)
    *(.ARM.extab*)
    *(.eh_frame*)
    *(.comment)
  }
}
