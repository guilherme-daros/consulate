/* Standalone bare-metal RP2040 Application Linker Script (loaded by the UART Bootloader into an app slot).
 *
 * Flash layout:
 *   0x10000000 .. 0x1000BFFF  (48 KB)   : UART Bootloader (owns boot2_w25q080)
 *   0x1000C000 .. 0x1000FFFF  (16 KB)   : Slot table (2 sectors) + spare
 *   0x10010000 .. 0x10107FFF  (992 KB)  : Application slot A (starts directly at .vectors) <- default
 *   0x10108000 .. 0x101FFFFF  (992 KB)  : Application slot B
 *
 * Apps run in place from flash and are not position-independent, so an image is linked for one slot. The slot comes from
 * the linker symbols __slot_origin and __slot_length (CMake passes them with --defsym for slot B); without them the image
 * is built for slot A. The layout (rp2040/boot/Layout.hpp) must agree.
 */

MEMORY {
  FLASH (rx)  : ORIGIN = DEFINED(__slot_origin) ? __slot_origin : 0x10010000, LENGTH = DEFINED(__slot_length) ? __slot_length : 992K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}

ENTRY(Reset_Handler)

SECTIONS {
  __flash_image_start = ORIGIN(FLASH);  /* AppSlot.hpp */

  /* 1. Cortex-M0+ vector table directly at the start of the slot (256-byte aligned for VTOR) */
  .vectors ORIGIN(FLASH) : ALIGN(256) {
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
  ASSERT(. >= ORIGIN(FLASH) + 0xC0, ".vectors must be present at the start of the app slot!")

  /* 2. Code & read-only data in XIP Flash */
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

  /* End of what this image occupies in flash */
  __flash_image_end = _sidata + SIZEOF(.data);

  /* 5. Zero-initialized data in SRAM */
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
