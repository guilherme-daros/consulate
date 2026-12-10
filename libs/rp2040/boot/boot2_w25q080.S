// Standalone RP2040 Stage-2 Bootloader for Winbond W25Q080 / W25Q16JV (Raspberry Pi Pico).
// Based on Raspberry Pi's BSD-3-Clause boot2_w25q080.S, self-contained with zero pico-sdk includes.
//
// Configures QSPI pads and SSI for Quad I/O continuous read XIP mode (0xEB, 4 wait cycles,
// clk_sys / 2 = 62.5 MHz at 125 MHz clk_sys), then sets VTOR = 0x10000100, loads MSP,
// and jumps to Reset_Handler.
//
// Must remain <= 252 bytes so pad_boot2.py can pad to 256 bytes with the RP2040 CRC32.

.syntax unified
.cpu cortex-m0plus
.thumb

// --- Hardware Addresses & Offsets ---
.equ XIP_BASE,                      0x10000000
.equ XIP_SSI_BASE,                  0x18000000
.equ PADS_QSPI_BASE,                0x40020000
.equ PPB_VTOR_ADDR,                 0xe000ed08

.equ PADS_QSPI_SCLK_OFFSET,         0x04
.equ PADS_QSPI_SD0_OFFSET,          0x08
.equ PADS_QSPI_SD1_OFFSET,          0x0c
.equ PADS_QSPI_SD2_OFFSET,          0x10
.equ PADS_QSPI_SD3_OFFSET,          0x14
.equ PADS_QSPI_SCLK_8MA_FAST,       ((2 << 4) | 1)
.equ PADS_QSPI_SD_SCHMITT_BIT,      0x02

.equ SSI_CTRLR0_OFFSET,             0x00
.equ SSI_CTRLR1_OFFSET,             0x04
.equ SSI_SSIENR_OFFSET,             0x08
.equ SSI_BAUDR_OFFSET,              0x14
.equ SSI_SR_OFFSET,                 0x28
.equ SSI_DR0_OFFSET,                0x60
.equ SSI_RX_SAMPLE_DLY_OFFSET,      0xf0
.equ SSI_SPI_CTRLR0_OFFSET,         0xf4

.equ SSI_SR_BUSY_BIT,               0x01
.equ SSI_SR_TFE_BIT,                0x04

// --- Flash Parameters (W25Q16JV / W25Q080) ---
.equ FLASH_SPI_CLKDIV,              2      // clk_sys / 2 (62.5 MHz @ 125 MHz)
.equ CMD_WRITE_ENABLE,              0x06
.equ CMD_READ_STATUS,               0x05
.equ CMD_READ_STATUS2,              0x35
.equ CMD_WRITE_STATUS,              0x01
.equ CMD_READ_QUAD_IO,              0xeb
.equ SREG2_QE_BIT,                  0x02   // Quad Enable bit in SR2
.equ MODE_CONTINUOUS_READ,          0xa0

// CTRLR0 for 8-bit TX+RX status register access: DFS_32=7, TMOD=0 (TX_AND_RX)
.equ CTRLR0_SPI_TXRX,               (7 << 16)

// CTRLR0 for Quad XIP: SPI_FRF=2 (QUAD), DFS_32=31 (32-bit), TMOD=3 (EEPROM_READ)
.equ CTRLR0_ENTER_XIP,              ((2 << 21) | (31 << 16) | (3 << 8))

// SPI_CTRLR0 for initial 0xEB dummy read: ADDR_L=8 (32b addr+mode), WAIT_CYCLES=4, INST_L=2 (8b), TRANS_TYPE=1 (1C2A)
.equ SPI_CTRLR0_ENTER_XIP,          ((8 << 2) | (4 << 11) | (2 << 8) | 1)

// SPI_CTRLR0 for continuous XIP: XIP_CMD=0xa0, ADDR_L=8, WAIT_CYCLES=4, INST_L=0 (NONE), TRANS_TYPE=2 (2C2A)
.equ SPI_CTRLR0_XIP,                ((MODE_CONTINUOUS_READ << 24) | (8 << 2) | (4 << 11) | (0 << 8) | 2)

.section .text
.global _stage2_boot
.type _stage2_boot, %function
.thumb_func
_stage2_boot:
    push {lr}

    // Configure QSPI pads: SCLK 8 mA fast slew; disable Schmitt on SD0..SD3
    ldr r3, =PADS_QSPI_BASE
    movs r0, #PADS_QSPI_SCLK_8MA_FAST
    str r0, [r3, #PADS_QSPI_SCLK_OFFSET]
    ldr r0, [r3, #PADS_QSPI_SD0_OFFSET]
    movs r1, #PADS_QSPI_SD_SCHMITT_BIT
    bics r0, r1
    str r0, [r3, #PADS_QSPI_SD0_OFFSET]
    str r0, [r3, #PADS_QSPI_SD1_OFFSET]
    str r0, [r3, #PADS_QSPI_SD2_OFFSET]
    str r0, [r3, #PADS_QSPI_SD3_OFFSET]

    ldr r3, =XIP_SSI_BASE

    // Disable SSI to configure baud rate and sample delay
    movs r1, #0
    str r1, [r3, #SSI_SSIENR_OFFSET]

    movs r1, #FLASH_SPI_CLKDIV
    str r1, [r3, #SSI_BAUDR_OFFSET]

    movs r1, #1
    movs r2, #SSI_RX_SAMPLE_DLY_OFFSET
    str r1, [r3, r2]

    // Configure 8-bit TX/RX SPI to check/set flash Quad Enable (SR2 bit 1)
    ldr r1, =CTRLR0_SPI_TXRX
    str r1, [r3, #SSI_CTRLR0_OFFSET]

    movs r1, #1
    str r1, [r3, #SSI_SSIENR_OFFSET]

    movs r0, #CMD_READ_STATUS2
    bl read_flash_sreg
    movs r2, #SREG2_QE_BIT
    cmp r0, r2
    beq skip_sreg_programming

    // Write Enable
    movs r1, #CMD_WRITE_ENABLE
    str r1, [r3, #SSI_DR0_OFFSET]
    bl wait_ssi_ready
    ldr r1, [r3, #SSI_DR0_OFFSET]

    // Write SR1=0x00, SR2=0x02 (QE=1)
    movs r1, #CMD_WRITE_STATUS
    str r1, [r3, #SSI_DR0_OFFSET]
    movs r0, #0
    str r0, [r3, #SSI_DR0_OFFSET]
    str r2, [r3, #SSI_DR0_OFFSET]
    bl wait_ssi_ready
    ldr r1, [r3, #SSI_DR0_OFFSET]
    ldr r1, [r3, #SSI_DR0_OFFSET]
    ldr r1, [r3, #SSI_DR0_OFFSET]

    // Wait for flash write busy bit (SR1 bit 0) to clear
1:
    movs r0, #CMD_READ_STATUS
    bl read_flash_sreg
    movs r1, #1
    tst r0, r1
    bne 1b

skip_sreg_programming:
    movs r1, #0
    str r1, [r3, #SSI_SSIENR_OFFSET]

    // Perform dummy 0xEB Quad I/O read with mode=0xA0 to enter continuous read mode
    ldr r1, =CTRLR0_ENTER_XIP
    str r1, [r3, #SSI_CTRLR0_OFFSET]

    movs r1, #0
    str r1, [r3, #SSI_CTRLR1_OFFSET]

    ldr r1, =SPI_CTRLR0_ENTER_XIP
    ldr r0, =(XIP_SSI_BASE + SSI_SPI_CTRLR0_OFFSET)
    str r1, [r0]

    movs r1, #1
    str r1, [r3, #SSI_SSIENR_OFFSET]

    movs r1, #CMD_READ_QUAD_IO
    str r1, [r3, #SSI_DR0_OFFSET]
    movs r1, #MODE_CONTINUOUS_READ
    str r1, [r3, #SSI_DR0_OFFSET]
    bl wait_ssi_ready

    // Switch SSI into continuous read XIP mode (no instruction prefix)
    movs r1, #0
    str r1, [r3, #SSI_SSIENR_OFFSET]

    ldr r1, =SPI_CTRLR0_XIP
    ldr r0, =(XIP_SSI_BASE + SSI_SPI_CTRLR0_OFFSET)
    str r1, [r0]

    movs r1, #1
    str r1, [r3, #SSI_SSIENR_OFFSET]

    // Exit boot2: if called from bootrom (lr == 0), jump through flash vector table at 0x10000100
    pop {r0}
    cmp r0, #0
    beq vector_into_flash
    bx r0

vector_into_flash:
    ldr r0, =(XIP_BASE + 0x100)
    ldr r1, =PPB_VTOR_ADDR
    str r0, [r1]
    ldmia r0, {r0, r1}
    msr msp, r0
    bx r1

.type wait_ssi_ready, %function
.thumb_func
wait_ssi_ready:
    push {r0, r1, lr}
1:
    ldr r1, [r3, #SSI_SR_OFFSET]
    movs r0, #SSI_SR_TFE_BIT
    tst r1, r0
    beq 1b
    movs r0, #SSI_SR_BUSY_BIT
    tst r1, r0
    bne 1b
    pop {r0, r1, pc}

.type read_flash_sreg, %function
.thumb_func
read_flash_sreg:
    push {r1, lr}
    str r0, [r3, #SSI_DR0_OFFSET]
    str r0, [r3, #SSI_DR0_OFFSET]
    bl wait_ssi_ready
    ldr r0, [r3, #SSI_DR0_OFFSET]
    ldr r0, [r3, #SSI_DR0_OFFSET]
    pop {r1, pc}

.ltorg
.end
