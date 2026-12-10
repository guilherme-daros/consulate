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

  /* Top of striped 256 KB SRAM (8-byte aligned per ARM AAPCS) */
  _estack = ORIGIN(RAM) + LENGTH(RAM);

  /DISCARD/ : {
    *(.ARM.exidx*)
    *(.ARM.extab*)
    *(.eh_frame*)
    *(.comment)
  }
}
