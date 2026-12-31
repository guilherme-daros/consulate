/* Standalone bare-metal RP2040 linker script (Raspberry Pi Pico, 2 MB Flash / 256 KB SRAM). */

MEMORY {
  FLASH (rx)  : ORIGIN = 0x10000000, LENGTH = 2048K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}

ENTRY(Reset_Handler)

SECTIONS {
  __flash_image_start = ORIGIN(FLASH);  /* AppSlot.hpp */

  /* 1. Stage-2 bootloader at 0x10000000 (exact 256 bytes including RP2040 CRC32) */
  .boot2 ORIGIN(FLASH) : {
    KEEP(*(.boot2))
  } > FLASH
  ASSERT(SIZEOF(.boot2) == 256, ".boot2 must be exactly 256 bytes!")
  ASSERT(. == ORIGIN(FLASH) + 0x100, ".vectors must begin at 0x10000100!")

  /* 2. Cortex-M0+ vector table at 0x10000100 (256-byte aligned for VTOR) */
  .vectors ORIGIN(FLASH) + 0x100 : ALIGN(256) {
    KEEP(*(.vectors))
    /* Binary info header (rp2040/BinaryInfo.hpp): picotool looks for it in the first 256 bytes from here. Then a list
     * of what is copied to RAM at start-up, which picotool would need to follow addresses there. It is empty: all the
     * binary info stays in flash. */
    LONG(0x7188ebf2)
    LONG(__binary_info_start)
    LONG(__binary_info_end)
    LONG(ABSOLUTE(.) + 8)
    LONG(0xe71aa390)
    LONG(0) LONG(0) LONG(0)
  } > FLASH

  /* 3. Code & read-only data in XIP Flash */
  .text : ALIGN(4) {
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
  } > FLASH

  /* Addresses of the binary info entries */
  .binary_info : ALIGN(4) {
    __binary_info_start = .;
    KEEP(*(.binary_info.keep.*))
    __binary_info_end = .;
  } > FLASH

  /* Shell commands declared as `constexpr shell::Node` in this section (consulate/shell/Section.hpp): one node per
   * command, read in place from flash by shell::SectionRegistry. Empty if no command is declared. */
  consulate_cmds : ALIGN(4) {
    PROVIDE_HIDDEN(__start_consulate_cmds = .);
    KEEP(*(consulate_cmds))
    PROVIDE_HIDDEN(__stop_consulate_cmds = .);
  } > FLASH

  /* 4. Global C++ constructor table */
  .init_array : ALIGN(4) {
    __init_array_start = .;
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
    KEEP(*(.init_array .ctors))
    __init_array_end = .;
  } > FLASH

  /* 5. Initialized read-write data + RAM-resident time-critical code (copied from Flash by Reset_Handler) */
  .data : ALIGN(4) {
    _sdata = .;
    *(.time_critical*)
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT > FLASH
  _sidata = LOADADDR(.data);

  /* End of what this image occupies in flash. A build can cap it with --defsym=__image_limit=<bytes from the start of
   * flash> (the bootloader does: it must not grow into the slot table at 0xC000). */
  __flash_image_end = _sidata + SIZEOF(.data);
  ASSERT(DEFINED(__image_limit) ? (__flash_image_end <= ORIGIN(FLASH) + __image_limit) : 1,
         "image does not fit below __image_limit")

  /* 6. Zero-initialized data in SRAM */
  .bss (NOLOAD) : ALIGN(4) {
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  /* HardFault record (rp2040/boot/FaultReport.hpp): a fixed 64-byte block at the top of the RAM this script uses
   * (0x2003FFC0), outside .data/.bss, so it survives the watchdog reset that follows a fault and every image
   * (bootloader and apps) finds it at the same address. The bootrom's boot2 area is higher up (0x20041F00). The stack
   * grows down from below the double-tap slot. */
  __fault_slot = ORIGIN(RAM) + LENGTH(RAM) - 0x40;  /* 0x2003FFC0 */
  /* Double-tap marker (rp2040/hal/System.hpp): 8 bytes under the fault record that no startup code touches, so they
   * survive a RUN-pin reset. */
  __double_tap_slot = __fault_slot - 0x8;  /* 0x2003FFB8 */
  ASSERT(_ebss <= __double_tap_slot, "RAM is full: .data/.bss run into the double-tap slot")

  /* Top of the stack (8-byte aligned per ARM AAPCS) */
  _estack = __double_tap_slot;

  /DISCARD/ : {
    *(.ARM.exidx*)
    *(.ARM.extab*)
    *(.eh_frame*)
    *(.comment)
  }
}
