MEMORY {
  /* RP2040 bootrom copies the 256-byte boot2 to the top of SRAM5 (0x20041f00).
     The last 4 bytes hold the RP2040 CRC32 checksum, leaving 252 bytes for code. */
  SRAM (rx) : ORIGIN = 0x20041f00, LENGTH = 252
}

ENTRY(_stage2_boot)

SECTIONS {
  . = ORIGIN(SRAM);
  .text : {
    *(.text*)
    *(.rodata*)
  } > SRAM
}
