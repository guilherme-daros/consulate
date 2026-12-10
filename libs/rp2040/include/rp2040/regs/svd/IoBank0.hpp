#ifndef CONSULATE_RP2040_REGS_SVD_IOBANK0_HPP
#define CONSULATE_RP2040_REGS_SVD_IOBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: IO_BANK0

namespace rp2040::regs::svd {

enum class IoBank0Gpio0CtrlFuncsel : std::uint32_t {
  JtagTck = 0x0u,
  Spi0Rx = 0x1u,
  Uart0Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA0 = 0x4u,
  Sio0 = 0x5u,
  Pio00 = 0x6u,
  Pio10 = 0x7u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio0CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio0CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio0CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio0CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio1CtrlFuncsel : std::uint32_t {
  JtagTms = 0x0u,
  Spi0SsN = 0x1u,
  Uart0Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB0 = 0x4u,
  Sio1 = 0x5u,
  Pio01 = 0x6u,
  Pio11 = 0x7u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio1CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio1CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio1CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio1CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio2CtrlFuncsel : std::uint32_t {
  JtagTdi = 0x0u,
  Spi0Sclk = 0x1u,
  Uart0Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA1 = 0x4u,
  Sio2 = 0x5u,
  Pio02 = 0x6u,
  Pio12 = 0x7u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio2CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio2CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio2CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio2CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio3CtrlFuncsel : std::uint32_t {
  JtagTdo = 0x0u,
  Spi0Tx = 0x1u,
  Uart0Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB1 = 0x4u,
  Sio3 = 0x5u,
  Pio03 = 0x6u,
  Pio13 = 0x7u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio3CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio3CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio3CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio3CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio4CtrlFuncsel : std::uint32_t {
  Spi0Rx = 0x1u,
  Uart1Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA2 = 0x4u,
  Sio4 = 0x5u,
  Pio04 = 0x6u,
  Pio14 = 0x7u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio4CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio4CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio4CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio4CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio5CtrlFuncsel : std::uint32_t {
  Spi0SsN = 0x1u,
  Uart1Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB2 = 0x4u,
  Sio5 = 0x5u,
  Pio05 = 0x6u,
  Pio15 = 0x7u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio5CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio5CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio5CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio5CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio6CtrlFuncsel : std::uint32_t {
  Spi0Sclk = 0x1u,
  Uart1Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA3 = 0x4u,
  Sio6 = 0x5u,
  Pio06 = 0x6u,
  Pio16 = 0x7u,
  UsbMuxingExtphySoftcon = 0x8u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio6CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio6CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio6CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio6CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio7CtrlFuncsel : std::uint32_t {
  Spi0Tx = 0x1u,
  Uart1Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB3 = 0x4u,
  Sio7 = 0x5u,
  Pio07 = 0x6u,
  Pio17 = 0x7u,
  UsbMuxingExtphyOeN = 0x8u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio7CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio7CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio7CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio7CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio8CtrlFuncsel : std::uint32_t {
  Spi1Rx = 0x1u,
  Uart1Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA4 = 0x4u,
  Sio8 = 0x5u,
  Pio08 = 0x6u,
  Pio18 = 0x7u,
  UsbMuxingExtphyRcv = 0x8u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio8CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio8CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio8CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio8CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio9CtrlFuncsel : std::uint32_t {
  Spi1SsN = 0x1u,
  Uart1Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB4 = 0x4u,
  Sio9 = 0x5u,
  Pio09 = 0x6u,
  Pio19 = 0x7u,
  UsbMuxingExtphyVp = 0x8u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio9CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio9CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio9CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio9CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio10CtrlFuncsel : std::uint32_t {
  Spi1Sclk = 0x1u,
  Uart1Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA5 = 0x4u,
  Sio10 = 0x5u,
  Pio010 = 0x6u,
  Pio110 = 0x7u,
  UsbMuxingExtphyVm = 0x8u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio10CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio10CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio10CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio10CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio11CtrlFuncsel : std::uint32_t {
  Spi1Tx = 0x1u,
  Uart1Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB5 = 0x4u,
  Sio11 = 0x5u,
  Pio011 = 0x6u,
  Pio111 = 0x7u,
  UsbMuxingExtphySuspnd = 0x8u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio11CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio11CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio11CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio11CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio12CtrlFuncsel : std::uint32_t {
  Spi1Rx = 0x1u,
  Uart0Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA6 = 0x4u,
  Sio12 = 0x5u,
  Pio012 = 0x6u,
  Pio112 = 0x7u,
  UsbMuxingExtphySpeed = 0x8u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio12CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio12CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio12CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio12CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio13CtrlFuncsel : std::uint32_t {
  Spi1SsN = 0x1u,
  Uart0Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB6 = 0x4u,
  Sio13 = 0x5u,
  Pio013 = 0x6u,
  Pio113 = 0x7u,
  UsbMuxingExtphyVpo = 0x8u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio13CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio13CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio13CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio13CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio14CtrlFuncsel : std::uint32_t {
  Spi1Sclk = 0x1u,
  Uart0Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA7 = 0x4u,
  Sio14 = 0x5u,
  Pio014 = 0x6u,
  Pio114 = 0x7u,
  UsbMuxingExtphyVmo = 0x8u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio14CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio14CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio14CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio14CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio15CtrlFuncsel : std::uint32_t {
  Spi1Tx = 0x1u,
  Uart0Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB7 = 0x4u,
  Sio15 = 0x5u,
  Pio015 = 0x6u,
  Pio115 = 0x7u,
  UsbMuxingDigitalDp = 0x8u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio15CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio15CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio15CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio15CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio16CtrlFuncsel : std::uint32_t {
  Spi0Rx = 0x1u,
  Uart0Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA0 = 0x4u,
  Sio16 = 0x5u,
  Pio016 = 0x6u,
  Pio116 = 0x7u,
  UsbMuxingDigitalDm = 0x8u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio16CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio16CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio16CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio16CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio17CtrlFuncsel : std::uint32_t {
  Spi0SsN = 0x1u,
  Uart0Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB0 = 0x4u,
  Sio17 = 0x5u,
  Pio017 = 0x6u,
  Pio117 = 0x7u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio17CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio17CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio17CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio17CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio18CtrlFuncsel : std::uint32_t {
  Spi0Sclk = 0x1u,
  Uart0Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA1 = 0x4u,
  Sio18 = 0x5u,
  Pio018 = 0x6u,
  Pio118 = 0x7u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio18CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio18CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio18CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio18CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio19CtrlFuncsel : std::uint32_t {
  Spi0Tx = 0x1u,
  Uart0Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB1 = 0x4u,
  Sio19 = 0x5u,
  Pio019 = 0x6u,
  Pio119 = 0x7u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio19CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio19CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio19CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio19CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio20CtrlFuncsel : std::uint32_t {
  Spi0Rx = 0x1u,
  Uart1Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA2 = 0x4u,
  Sio20 = 0x5u,
  Pio020 = 0x6u,
  Pio120 = 0x7u,
  ClocksGpin0 = 0x8u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio20CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio20CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio20CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio20CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio21CtrlFuncsel : std::uint32_t {
  Spi0SsN = 0x1u,
  Uart1Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB2 = 0x4u,
  Sio21 = 0x5u,
  Pio021 = 0x6u,
  Pio121 = 0x7u,
  ClocksGpout0 = 0x8u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio21CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio21CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio21CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio21CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio22CtrlFuncsel : std::uint32_t {
  Spi0Sclk = 0x1u,
  Uart1Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA3 = 0x4u,
  Sio22 = 0x5u,
  Pio022 = 0x6u,
  Pio122 = 0x7u,
  ClocksGpin1 = 0x8u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio22CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio22CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio22CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio22CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio23CtrlFuncsel : std::uint32_t {
  Spi0Tx = 0x1u,
  Uart1Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB3 = 0x4u,
  Sio23 = 0x5u,
  Pio023 = 0x6u,
  Pio123 = 0x7u,
  ClocksGpout1 = 0x8u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio23CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio23CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio23CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio23CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio24CtrlFuncsel : std::uint32_t {
  Spi1Rx = 0x1u,
  Uart1Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA4 = 0x4u,
  Sio24 = 0x5u,
  Pio024 = 0x6u,
  Pio124 = 0x7u,
  ClocksGpout2 = 0x8u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio24CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio24CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio24CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio24CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio25CtrlFuncsel : std::uint32_t {
  Spi1SsN = 0x1u,
  Uart1Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB4 = 0x4u,
  Sio25 = 0x5u,
  Pio025 = 0x6u,
  Pio125 = 0x7u,
  ClocksGpout3 = 0x8u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio25CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio25CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio25CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio25CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio26CtrlFuncsel : std::uint32_t {
  Spi1Sclk = 0x1u,
  Uart1Cts = 0x2u,
  I2c1Sda = 0x3u,
  PwmA5 = 0x4u,
  Sio26 = 0x5u,
  Pio026 = 0x6u,
  Pio126 = 0x7u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio26CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio26CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio26CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio26CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio27CtrlFuncsel : std::uint32_t {
  Spi1Tx = 0x1u,
  Uart1Rts = 0x2u,
  I2c1Scl = 0x3u,
  PwmB5 = 0x4u,
  Sio27 = 0x5u,
  Pio027 = 0x6u,
  Pio127 = 0x7u,
  UsbMuxingOvercurrDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio27CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio27CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio27CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio27CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio28CtrlFuncsel : std::uint32_t {
  Spi1Rx = 0x1u,
  Uart0Tx = 0x2u,
  I2c0Sda = 0x3u,
  PwmA6 = 0x4u,
  Sio28 = 0x5u,
  Pio028 = 0x6u,
  Pio128 = 0x7u,
  UsbMuxingVbusDetect = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio28CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio28CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio28CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio28CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio29CtrlFuncsel : std::uint32_t {
  Spi1SsN = 0x1u,
  Uart0Rx = 0x2u,
  I2c0Scl = 0x3u,
  PwmB6 = 0x4u,
  Sio29 = 0x5u,
  Pio029 = 0x6u,
  Pio129 = 0x7u,
  UsbMuxingVbusEn = 0x9u,
  Null = 0x1fu,
};

enum class IoBank0Gpio29CtrlOutover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio29CtrlOeover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Disable = 0x2u,
  Enable = 0x3u,
};

enum class IoBank0Gpio29CtrlInover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

enum class IoBank0Gpio29CtrlIrqover : std::uint32_t {
  Normal = 0x0u,
  Invert = 0x1u,
  Low = 0x2u,
  High = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct IoBank0 {
  struct Gpio0Status : mmio::Register<Gpio0Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio0Status, 8>;
    using Outtopad = mmio::FlagField<Gpio0Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio0Status, 12>;
    using Oetopad = mmio::FlagField<Gpio0Status, 13>;
    using Infrompad = mmio::FlagField<Gpio0Status, 17>;
    using Intoperi = mmio::FlagField<Gpio0Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio0Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio0Status, 26>;
  };
  struct Gpio0Ctrl : mmio::Register<Gpio0Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio0Ctrl, 0, 5, IoBank0Gpio0CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio0Ctrl, 8, 2, IoBank0Gpio0CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio0Ctrl, 12, 2, IoBank0Gpio0CtrlOeover>;
    using Inover = mmio::EnumField<Gpio0Ctrl, 16, 2, IoBank0Gpio0CtrlInover>;
    using Irqover = mmio::EnumField<Gpio0Ctrl, 28, 2, IoBank0Gpio0CtrlIrqover>;
  };
  struct Gpio1Status : mmio::Register<Gpio1Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio1Status, 8>;
    using Outtopad = mmio::FlagField<Gpio1Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio1Status, 12>;
    using Oetopad = mmio::FlagField<Gpio1Status, 13>;
    using Infrompad = mmio::FlagField<Gpio1Status, 17>;
    using Intoperi = mmio::FlagField<Gpio1Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio1Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio1Status, 26>;
  };
  struct Gpio1Ctrl : mmio::Register<Gpio1Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio1Ctrl, 0, 5, IoBank0Gpio1CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio1Ctrl, 8, 2, IoBank0Gpio1CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio1Ctrl, 12, 2, IoBank0Gpio1CtrlOeover>;
    using Inover = mmio::EnumField<Gpio1Ctrl, 16, 2, IoBank0Gpio1CtrlInover>;
    using Irqover = mmio::EnumField<Gpio1Ctrl, 28, 2, IoBank0Gpio1CtrlIrqover>;
  };
  struct Gpio2Status : mmio::Register<Gpio2Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio2Status, 8>;
    using Outtopad = mmio::FlagField<Gpio2Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio2Status, 12>;
    using Oetopad = mmio::FlagField<Gpio2Status, 13>;
    using Infrompad = mmio::FlagField<Gpio2Status, 17>;
    using Intoperi = mmio::FlagField<Gpio2Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio2Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio2Status, 26>;
  };
  struct Gpio2Ctrl : mmio::Register<Gpio2Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio2Ctrl, 0, 5, IoBank0Gpio2CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio2Ctrl, 8, 2, IoBank0Gpio2CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio2Ctrl, 12, 2, IoBank0Gpio2CtrlOeover>;
    using Inover = mmio::EnumField<Gpio2Ctrl, 16, 2, IoBank0Gpio2CtrlInover>;
    using Irqover = mmio::EnumField<Gpio2Ctrl, 28, 2, IoBank0Gpio2CtrlIrqover>;
  };
  struct Gpio3Status : mmio::Register<Gpio3Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio3Status, 8>;
    using Outtopad = mmio::FlagField<Gpio3Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio3Status, 12>;
    using Oetopad = mmio::FlagField<Gpio3Status, 13>;
    using Infrompad = mmio::FlagField<Gpio3Status, 17>;
    using Intoperi = mmio::FlagField<Gpio3Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio3Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio3Status, 26>;
  };
  struct Gpio3Ctrl : mmio::Register<Gpio3Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio3Ctrl, 0, 5, IoBank0Gpio3CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio3Ctrl, 8, 2, IoBank0Gpio3CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio3Ctrl, 12, 2, IoBank0Gpio3CtrlOeover>;
    using Inover = mmio::EnumField<Gpio3Ctrl, 16, 2, IoBank0Gpio3CtrlInover>;
    using Irqover = mmio::EnumField<Gpio3Ctrl, 28, 2, IoBank0Gpio3CtrlIrqover>;
  };
  struct Gpio4Status : mmio::Register<Gpio4Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio4Status, 8>;
    using Outtopad = mmio::FlagField<Gpio4Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio4Status, 12>;
    using Oetopad = mmio::FlagField<Gpio4Status, 13>;
    using Infrompad = mmio::FlagField<Gpio4Status, 17>;
    using Intoperi = mmio::FlagField<Gpio4Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio4Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio4Status, 26>;
  };
  struct Gpio4Ctrl : mmio::Register<Gpio4Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio4Ctrl, 0, 5, IoBank0Gpio4CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio4Ctrl, 8, 2, IoBank0Gpio4CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio4Ctrl, 12, 2, IoBank0Gpio4CtrlOeover>;
    using Inover = mmio::EnumField<Gpio4Ctrl, 16, 2, IoBank0Gpio4CtrlInover>;
    using Irqover = mmio::EnumField<Gpio4Ctrl, 28, 2, IoBank0Gpio4CtrlIrqover>;
  };
  struct Gpio5Status : mmio::Register<Gpio5Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio5Status, 8>;
    using Outtopad = mmio::FlagField<Gpio5Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio5Status, 12>;
    using Oetopad = mmio::FlagField<Gpio5Status, 13>;
    using Infrompad = mmio::FlagField<Gpio5Status, 17>;
    using Intoperi = mmio::FlagField<Gpio5Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio5Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio5Status, 26>;
  };
  struct Gpio5Ctrl : mmio::Register<Gpio5Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio5Ctrl, 0, 5, IoBank0Gpio5CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio5Ctrl, 8, 2, IoBank0Gpio5CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio5Ctrl, 12, 2, IoBank0Gpio5CtrlOeover>;
    using Inover = mmio::EnumField<Gpio5Ctrl, 16, 2, IoBank0Gpio5CtrlInover>;
    using Irqover = mmio::EnumField<Gpio5Ctrl, 28, 2, IoBank0Gpio5CtrlIrqover>;
  };
  struct Gpio6Status : mmio::Register<Gpio6Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio6Status, 8>;
    using Outtopad = mmio::FlagField<Gpio6Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio6Status, 12>;
    using Oetopad = mmio::FlagField<Gpio6Status, 13>;
    using Infrompad = mmio::FlagField<Gpio6Status, 17>;
    using Intoperi = mmio::FlagField<Gpio6Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio6Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio6Status, 26>;
  };
  struct Gpio6Ctrl : mmio::Register<Gpio6Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio6Ctrl, 0, 5, IoBank0Gpio6CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio6Ctrl, 8, 2, IoBank0Gpio6CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio6Ctrl, 12, 2, IoBank0Gpio6CtrlOeover>;
    using Inover = mmio::EnumField<Gpio6Ctrl, 16, 2, IoBank0Gpio6CtrlInover>;
    using Irqover = mmio::EnumField<Gpio6Ctrl, 28, 2, IoBank0Gpio6CtrlIrqover>;
  };
  struct Gpio7Status : mmio::Register<Gpio7Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio7Status, 8>;
    using Outtopad = mmio::FlagField<Gpio7Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio7Status, 12>;
    using Oetopad = mmio::FlagField<Gpio7Status, 13>;
    using Infrompad = mmio::FlagField<Gpio7Status, 17>;
    using Intoperi = mmio::FlagField<Gpio7Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio7Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio7Status, 26>;
  };
  struct Gpio7Ctrl : mmio::Register<Gpio7Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio7Ctrl, 0, 5, IoBank0Gpio7CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio7Ctrl, 8, 2, IoBank0Gpio7CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio7Ctrl, 12, 2, IoBank0Gpio7CtrlOeover>;
    using Inover = mmio::EnumField<Gpio7Ctrl, 16, 2, IoBank0Gpio7CtrlInover>;
    using Irqover = mmio::EnumField<Gpio7Ctrl, 28, 2, IoBank0Gpio7CtrlIrqover>;
  };
  struct Gpio8Status : mmio::Register<Gpio8Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio8Status, 8>;
    using Outtopad = mmio::FlagField<Gpio8Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio8Status, 12>;
    using Oetopad = mmio::FlagField<Gpio8Status, 13>;
    using Infrompad = mmio::FlagField<Gpio8Status, 17>;
    using Intoperi = mmio::FlagField<Gpio8Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio8Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio8Status, 26>;
  };
  struct Gpio8Ctrl : mmio::Register<Gpio8Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio8Ctrl, 0, 5, IoBank0Gpio8CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio8Ctrl, 8, 2, IoBank0Gpio8CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio8Ctrl, 12, 2, IoBank0Gpio8CtrlOeover>;
    using Inover = mmio::EnumField<Gpio8Ctrl, 16, 2, IoBank0Gpio8CtrlInover>;
    using Irqover = mmio::EnumField<Gpio8Ctrl, 28, 2, IoBank0Gpio8CtrlIrqover>;
  };
  struct Gpio9Status : mmio::Register<Gpio9Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio9Status, 8>;
    using Outtopad = mmio::FlagField<Gpio9Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio9Status, 12>;
    using Oetopad = mmio::FlagField<Gpio9Status, 13>;
    using Infrompad = mmio::FlagField<Gpio9Status, 17>;
    using Intoperi = mmio::FlagField<Gpio9Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio9Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio9Status, 26>;
  };
  struct Gpio9Ctrl : mmio::Register<Gpio9Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio9Ctrl, 0, 5, IoBank0Gpio9CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio9Ctrl, 8, 2, IoBank0Gpio9CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio9Ctrl, 12, 2, IoBank0Gpio9CtrlOeover>;
    using Inover = mmio::EnumField<Gpio9Ctrl, 16, 2, IoBank0Gpio9CtrlInover>;
    using Irqover = mmio::EnumField<Gpio9Ctrl, 28, 2, IoBank0Gpio9CtrlIrqover>;
  };
  struct Gpio10Status : mmio::Register<Gpio10Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio10Status, 8>;
    using Outtopad = mmio::FlagField<Gpio10Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio10Status, 12>;
    using Oetopad = mmio::FlagField<Gpio10Status, 13>;
    using Infrompad = mmio::FlagField<Gpio10Status, 17>;
    using Intoperi = mmio::FlagField<Gpio10Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio10Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio10Status, 26>;
  };
  struct Gpio10Ctrl : mmio::Register<Gpio10Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio10Ctrl, 0, 5, IoBank0Gpio10CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio10Ctrl, 8, 2, IoBank0Gpio10CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio10Ctrl, 12, 2, IoBank0Gpio10CtrlOeover>;
    using Inover = mmio::EnumField<Gpio10Ctrl, 16, 2, IoBank0Gpio10CtrlInover>;
    using Irqover = mmio::EnumField<Gpio10Ctrl, 28, 2, IoBank0Gpio10CtrlIrqover>;
  };
  struct Gpio11Status : mmio::Register<Gpio11Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio11Status, 8>;
    using Outtopad = mmio::FlagField<Gpio11Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio11Status, 12>;
    using Oetopad = mmio::FlagField<Gpio11Status, 13>;
    using Infrompad = mmio::FlagField<Gpio11Status, 17>;
    using Intoperi = mmio::FlagField<Gpio11Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio11Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio11Status, 26>;
  };
  struct Gpio11Ctrl : mmio::Register<Gpio11Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio11Ctrl, 0, 5, IoBank0Gpio11CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio11Ctrl, 8, 2, IoBank0Gpio11CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio11Ctrl, 12, 2, IoBank0Gpio11CtrlOeover>;
    using Inover = mmio::EnumField<Gpio11Ctrl, 16, 2, IoBank0Gpio11CtrlInover>;
    using Irqover = mmio::EnumField<Gpio11Ctrl, 28, 2, IoBank0Gpio11CtrlIrqover>;
  };
  struct Gpio12Status : mmio::Register<Gpio12Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio12Status, 8>;
    using Outtopad = mmio::FlagField<Gpio12Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio12Status, 12>;
    using Oetopad = mmio::FlagField<Gpio12Status, 13>;
    using Infrompad = mmio::FlagField<Gpio12Status, 17>;
    using Intoperi = mmio::FlagField<Gpio12Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio12Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio12Status, 26>;
  };
  struct Gpio12Ctrl : mmio::Register<Gpio12Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio12Ctrl, 0, 5, IoBank0Gpio12CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio12Ctrl, 8, 2, IoBank0Gpio12CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio12Ctrl, 12, 2, IoBank0Gpio12CtrlOeover>;
    using Inover = mmio::EnumField<Gpio12Ctrl, 16, 2, IoBank0Gpio12CtrlInover>;
    using Irqover = mmio::EnumField<Gpio12Ctrl, 28, 2, IoBank0Gpio12CtrlIrqover>;
  };
  struct Gpio13Status : mmio::Register<Gpio13Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio13Status, 8>;
    using Outtopad = mmio::FlagField<Gpio13Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio13Status, 12>;
    using Oetopad = mmio::FlagField<Gpio13Status, 13>;
    using Infrompad = mmio::FlagField<Gpio13Status, 17>;
    using Intoperi = mmio::FlagField<Gpio13Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio13Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio13Status, 26>;
  };
  struct Gpio13Ctrl : mmio::Register<Gpio13Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio13Ctrl, 0, 5, IoBank0Gpio13CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio13Ctrl, 8, 2, IoBank0Gpio13CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio13Ctrl, 12, 2, IoBank0Gpio13CtrlOeover>;
    using Inover = mmio::EnumField<Gpio13Ctrl, 16, 2, IoBank0Gpio13CtrlInover>;
    using Irqover = mmio::EnumField<Gpio13Ctrl, 28, 2, IoBank0Gpio13CtrlIrqover>;
  };
  struct Gpio14Status : mmio::Register<Gpio14Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio14Status, 8>;
    using Outtopad = mmio::FlagField<Gpio14Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio14Status, 12>;
    using Oetopad = mmio::FlagField<Gpio14Status, 13>;
    using Infrompad = mmio::FlagField<Gpio14Status, 17>;
    using Intoperi = mmio::FlagField<Gpio14Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio14Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio14Status, 26>;
  };
  struct Gpio14Ctrl : mmio::Register<Gpio14Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio14Ctrl, 0, 5, IoBank0Gpio14CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio14Ctrl, 8, 2, IoBank0Gpio14CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio14Ctrl, 12, 2, IoBank0Gpio14CtrlOeover>;
    using Inover = mmio::EnumField<Gpio14Ctrl, 16, 2, IoBank0Gpio14CtrlInover>;
    using Irqover = mmio::EnumField<Gpio14Ctrl, 28, 2, IoBank0Gpio14CtrlIrqover>;
  };
  struct Gpio15Status : mmio::Register<Gpio15Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio15Status, 8>;
    using Outtopad = mmio::FlagField<Gpio15Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio15Status, 12>;
    using Oetopad = mmio::FlagField<Gpio15Status, 13>;
    using Infrompad = mmio::FlagField<Gpio15Status, 17>;
    using Intoperi = mmio::FlagField<Gpio15Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio15Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio15Status, 26>;
  };
  struct Gpio15Ctrl : mmio::Register<Gpio15Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio15Ctrl, 0, 5, IoBank0Gpio15CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio15Ctrl, 8, 2, IoBank0Gpio15CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio15Ctrl, 12, 2, IoBank0Gpio15CtrlOeover>;
    using Inover = mmio::EnumField<Gpio15Ctrl, 16, 2, IoBank0Gpio15CtrlInover>;
    using Irqover = mmio::EnumField<Gpio15Ctrl, 28, 2, IoBank0Gpio15CtrlIrqover>;
  };
  struct Gpio16Status : mmio::Register<Gpio16Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio16Status, 8>;
    using Outtopad = mmio::FlagField<Gpio16Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio16Status, 12>;
    using Oetopad = mmio::FlagField<Gpio16Status, 13>;
    using Infrompad = mmio::FlagField<Gpio16Status, 17>;
    using Intoperi = mmio::FlagField<Gpio16Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio16Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio16Status, 26>;
  };
  struct Gpio16Ctrl : mmio::Register<Gpio16Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio16Ctrl, 0, 5, IoBank0Gpio16CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio16Ctrl, 8, 2, IoBank0Gpio16CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio16Ctrl, 12, 2, IoBank0Gpio16CtrlOeover>;
    using Inover = mmio::EnumField<Gpio16Ctrl, 16, 2, IoBank0Gpio16CtrlInover>;
    using Irqover = mmio::EnumField<Gpio16Ctrl, 28, 2, IoBank0Gpio16CtrlIrqover>;
  };
  struct Gpio17Status : mmio::Register<Gpio17Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio17Status, 8>;
    using Outtopad = mmio::FlagField<Gpio17Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio17Status, 12>;
    using Oetopad = mmio::FlagField<Gpio17Status, 13>;
    using Infrompad = mmio::FlagField<Gpio17Status, 17>;
    using Intoperi = mmio::FlagField<Gpio17Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio17Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio17Status, 26>;
  };
  struct Gpio17Ctrl : mmio::Register<Gpio17Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio17Ctrl, 0, 5, IoBank0Gpio17CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio17Ctrl, 8, 2, IoBank0Gpio17CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio17Ctrl, 12, 2, IoBank0Gpio17CtrlOeover>;
    using Inover = mmio::EnumField<Gpio17Ctrl, 16, 2, IoBank0Gpio17CtrlInover>;
    using Irqover = mmio::EnumField<Gpio17Ctrl, 28, 2, IoBank0Gpio17CtrlIrqover>;
  };
  struct Gpio18Status : mmio::Register<Gpio18Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio18Status, 8>;
    using Outtopad = mmio::FlagField<Gpio18Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio18Status, 12>;
    using Oetopad = mmio::FlagField<Gpio18Status, 13>;
    using Infrompad = mmio::FlagField<Gpio18Status, 17>;
    using Intoperi = mmio::FlagField<Gpio18Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio18Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio18Status, 26>;
  };
  struct Gpio18Ctrl : mmio::Register<Gpio18Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio18Ctrl, 0, 5, IoBank0Gpio18CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio18Ctrl, 8, 2, IoBank0Gpio18CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio18Ctrl, 12, 2, IoBank0Gpio18CtrlOeover>;
    using Inover = mmio::EnumField<Gpio18Ctrl, 16, 2, IoBank0Gpio18CtrlInover>;
    using Irqover = mmio::EnumField<Gpio18Ctrl, 28, 2, IoBank0Gpio18CtrlIrqover>;
  };
  struct Gpio19Status : mmio::Register<Gpio19Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio19Status, 8>;
    using Outtopad = mmio::FlagField<Gpio19Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio19Status, 12>;
    using Oetopad = mmio::FlagField<Gpio19Status, 13>;
    using Infrompad = mmio::FlagField<Gpio19Status, 17>;
    using Intoperi = mmio::FlagField<Gpio19Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio19Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio19Status, 26>;
  };
  struct Gpio19Ctrl : mmio::Register<Gpio19Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio19Ctrl, 0, 5, IoBank0Gpio19CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio19Ctrl, 8, 2, IoBank0Gpio19CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio19Ctrl, 12, 2, IoBank0Gpio19CtrlOeover>;
    using Inover = mmio::EnumField<Gpio19Ctrl, 16, 2, IoBank0Gpio19CtrlInover>;
    using Irqover = mmio::EnumField<Gpio19Ctrl, 28, 2, IoBank0Gpio19CtrlIrqover>;
  };
  struct Gpio20Status : mmio::Register<Gpio20Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio20Status, 8>;
    using Outtopad = mmio::FlagField<Gpio20Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio20Status, 12>;
    using Oetopad = mmio::FlagField<Gpio20Status, 13>;
    using Infrompad = mmio::FlagField<Gpio20Status, 17>;
    using Intoperi = mmio::FlagField<Gpio20Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio20Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio20Status, 26>;
  };
  struct Gpio20Ctrl : mmio::Register<Gpio20Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio20Ctrl, 0, 5, IoBank0Gpio20CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio20Ctrl, 8, 2, IoBank0Gpio20CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio20Ctrl, 12, 2, IoBank0Gpio20CtrlOeover>;
    using Inover = mmio::EnumField<Gpio20Ctrl, 16, 2, IoBank0Gpio20CtrlInover>;
    using Irqover = mmio::EnumField<Gpio20Ctrl, 28, 2, IoBank0Gpio20CtrlIrqover>;
  };
  struct Gpio21Status : mmio::Register<Gpio21Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio21Status, 8>;
    using Outtopad = mmio::FlagField<Gpio21Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio21Status, 12>;
    using Oetopad = mmio::FlagField<Gpio21Status, 13>;
    using Infrompad = mmio::FlagField<Gpio21Status, 17>;
    using Intoperi = mmio::FlagField<Gpio21Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio21Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio21Status, 26>;
  };
  struct Gpio21Ctrl : mmio::Register<Gpio21Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio21Ctrl, 0, 5, IoBank0Gpio21CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio21Ctrl, 8, 2, IoBank0Gpio21CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio21Ctrl, 12, 2, IoBank0Gpio21CtrlOeover>;
    using Inover = mmio::EnumField<Gpio21Ctrl, 16, 2, IoBank0Gpio21CtrlInover>;
    using Irqover = mmio::EnumField<Gpio21Ctrl, 28, 2, IoBank0Gpio21CtrlIrqover>;
  };
  struct Gpio22Status : mmio::Register<Gpio22Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio22Status, 8>;
    using Outtopad = mmio::FlagField<Gpio22Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio22Status, 12>;
    using Oetopad = mmio::FlagField<Gpio22Status, 13>;
    using Infrompad = mmio::FlagField<Gpio22Status, 17>;
    using Intoperi = mmio::FlagField<Gpio22Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio22Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio22Status, 26>;
  };
  struct Gpio22Ctrl : mmio::Register<Gpio22Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio22Ctrl, 0, 5, IoBank0Gpio22CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio22Ctrl, 8, 2, IoBank0Gpio22CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio22Ctrl, 12, 2, IoBank0Gpio22CtrlOeover>;
    using Inover = mmio::EnumField<Gpio22Ctrl, 16, 2, IoBank0Gpio22CtrlInover>;
    using Irqover = mmio::EnumField<Gpio22Ctrl, 28, 2, IoBank0Gpio22CtrlIrqover>;
  };
  struct Gpio23Status : mmio::Register<Gpio23Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio23Status, 8>;
    using Outtopad = mmio::FlagField<Gpio23Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio23Status, 12>;
    using Oetopad = mmio::FlagField<Gpio23Status, 13>;
    using Infrompad = mmio::FlagField<Gpio23Status, 17>;
    using Intoperi = mmio::FlagField<Gpio23Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio23Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio23Status, 26>;
  };
  struct Gpio23Ctrl : mmio::Register<Gpio23Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio23Ctrl, 0, 5, IoBank0Gpio23CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio23Ctrl, 8, 2, IoBank0Gpio23CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio23Ctrl, 12, 2, IoBank0Gpio23CtrlOeover>;
    using Inover = mmio::EnumField<Gpio23Ctrl, 16, 2, IoBank0Gpio23CtrlInover>;
    using Irqover = mmio::EnumField<Gpio23Ctrl, 28, 2, IoBank0Gpio23CtrlIrqover>;
  };
  struct Gpio24Status : mmio::Register<Gpio24Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio24Status, 8>;
    using Outtopad = mmio::FlagField<Gpio24Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio24Status, 12>;
    using Oetopad = mmio::FlagField<Gpio24Status, 13>;
    using Infrompad = mmio::FlagField<Gpio24Status, 17>;
    using Intoperi = mmio::FlagField<Gpio24Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio24Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio24Status, 26>;
  };
  struct Gpio24Ctrl : mmio::Register<Gpio24Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio24Ctrl, 0, 5, IoBank0Gpio24CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio24Ctrl, 8, 2, IoBank0Gpio24CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio24Ctrl, 12, 2, IoBank0Gpio24CtrlOeover>;
    using Inover = mmio::EnumField<Gpio24Ctrl, 16, 2, IoBank0Gpio24CtrlInover>;
    using Irqover = mmio::EnumField<Gpio24Ctrl, 28, 2, IoBank0Gpio24CtrlIrqover>;
  };
  struct Gpio25Status : mmio::Register<Gpio25Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio25Status, 8>;
    using Outtopad = mmio::FlagField<Gpio25Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio25Status, 12>;
    using Oetopad = mmio::FlagField<Gpio25Status, 13>;
    using Infrompad = mmio::FlagField<Gpio25Status, 17>;
    using Intoperi = mmio::FlagField<Gpio25Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio25Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio25Status, 26>;
  };
  struct Gpio25Ctrl : mmio::Register<Gpio25Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio25Ctrl, 0, 5, IoBank0Gpio25CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio25Ctrl, 8, 2, IoBank0Gpio25CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio25Ctrl, 12, 2, IoBank0Gpio25CtrlOeover>;
    using Inover = mmio::EnumField<Gpio25Ctrl, 16, 2, IoBank0Gpio25CtrlInover>;
    using Irqover = mmio::EnumField<Gpio25Ctrl, 28, 2, IoBank0Gpio25CtrlIrqover>;
  };
  struct Gpio26Status : mmio::Register<Gpio26Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio26Status, 8>;
    using Outtopad = mmio::FlagField<Gpio26Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio26Status, 12>;
    using Oetopad = mmio::FlagField<Gpio26Status, 13>;
    using Infrompad = mmio::FlagField<Gpio26Status, 17>;
    using Intoperi = mmio::FlagField<Gpio26Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio26Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio26Status, 26>;
  };
  struct Gpio26Ctrl : mmio::Register<Gpio26Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio26Ctrl, 0, 5, IoBank0Gpio26CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio26Ctrl, 8, 2, IoBank0Gpio26CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio26Ctrl, 12, 2, IoBank0Gpio26CtrlOeover>;
    using Inover = mmio::EnumField<Gpio26Ctrl, 16, 2, IoBank0Gpio26CtrlInover>;
    using Irqover = mmio::EnumField<Gpio26Ctrl, 28, 2, IoBank0Gpio26CtrlIrqover>;
  };
  struct Gpio27Status : mmio::Register<Gpio27Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio27Status, 8>;
    using Outtopad = mmio::FlagField<Gpio27Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio27Status, 12>;
    using Oetopad = mmio::FlagField<Gpio27Status, 13>;
    using Infrompad = mmio::FlagField<Gpio27Status, 17>;
    using Intoperi = mmio::FlagField<Gpio27Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio27Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio27Status, 26>;
  };
  struct Gpio27Ctrl : mmio::Register<Gpio27Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio27Ctrl, 0, 5, IoBank0Gpio27CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio27Ctrl, 8, 2, IoBank0Gpio27CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio27Ctrl, 12, 2, IoBank0Gpio27CtrlOeover>;
    using Inover = mmio::EnumField<Gpio27Ctrl, 16, 2, IoBank0Gpio27CtrlInover>;
    using Irqover = mmio::EnumField<Gpio27Ctrl, 28, 2, IoBank0Gpio27CtrlIrqover>;
  };
  struct Gpio28Status : mmio::Register<Gpio28Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio28Status, 8>;
    using Outtopad = mmio::FlagField<Gpio28Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio28Status, 12>;
    using Oetopad = mmio::FlagField<Gpio28Status, 13>;
    using Infrompad = mmio::FlagField<Gpio28Status, 17>;
    using Intoperi = mmio::FlagField<Gpio28Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio28Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio28Status, 26>;
  };
  struct Gpio28Ctrl : mmio::Register<Gpio28Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio28Ctrl, 0, 5, IoBank0Gpio28CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio28Ctrl, 8, 2, IoBank0Gpio28CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio28Ctrl, 12, 2, IoBank0Gpio28CtrlOeover>;
    using Inover = mmio::EnumField<Gpio28Ctrl, 16, 2, IoBank0Gpio28CtrlInover>;
    using Irqover = mmio::EnumField<Gpio28Ctrl, 28, 2, IoBank0Gpio28CtrlIrqover>;
  };
  struct Gpio29Status : mmio::Register<Gpio29Status, mmio::access::RO, AtomicOps> {
    using Outfromperi = mmio::FlagField<Gpio29Status, 8>;
    using Outtopad = mmio::FlagField<Gpio29Status, 9>;
    using Oefromperi = mmio::FlagField<Gpio29Status, 12>;
    using Oetopad = mmio::FlagField<Gpio29Status, 13>;
    using Infrompad = mmio::FlagField<Gpio29Status, 17>;
    using Intoperi = mmio::FlagField<Gpio29Status, 19>;
    using Irqfrompad = mmio::FlagField<Gpio29Status, 24>;
    using Irqtoproc = mmio::FlagField<Gpio29Status, 26>;
  };
  struct Gpio29Ctrl : mmio::Register<Gpio29Ctrl, mmio::access::RW, AtomicOps> {
    using Funcsel = mmio::EnumField<Gpio29Ctrl, 0, 5, IoBank0Gpio29CtrlFuncsel>;
    using Outover = mmio::EnumField<Gpio29Ctrl, 8, 2, IoBank0Gpio29CtrlOutover>;
    using Oeover = mmio::EnumField<Gpio29Ctrl, 12, 2, IoBank0Gpio29CtrlOeover>;
    using Inover = mmio::EnumField<Gpio29Ctrl, 16, 2, IoBank0Gpio29CtrlInover>;
    using Irqover = mmio::EnumField<Gpio29Ctrl, 28, 2, IoBank0Gpio29CtrlIrqover>;
  };
  struct Intr0 : mmio::Register<Intr0, mmio::access::RW1C, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Intr0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Intr0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Intr0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Intr0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Intr0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Intr0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Intr0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Intr0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Intr0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Intr0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Intr0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Intr0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Intr0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Intr0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Intr0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Intr0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Intr0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Intr0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Intr0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Intr0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Intr0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Intr0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Intr0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Intr0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Intr0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Intr0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Intr0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Intr0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Intr0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Intr0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Intr0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Intr0, 31>;
  };
  struct Intr1 : mmio::Register<Intr1, mmio::access::RW1C, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Intr1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Intr1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Intr1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Intr1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Intr1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Intr1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Intr1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Intr1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Intr1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Intr1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Intr1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Intr1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Intr1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Intr1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Intr1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Intr1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Intr1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Intr1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Intr1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Intr1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Intr1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Intr1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Intr1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Intr1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Intr1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Intr1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Intr1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Intr1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Intr1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Intr1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Intr1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Intr1, 31>;
  };
  struct Intr2 : mmio::Register<Intr2, mmio::access::RW1C, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Intr2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Intr2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Intr2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Intr2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Intr2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Intr2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Intr2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Intr2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Intr2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Intr2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Intr2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Intr2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Intr2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Intr2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Intr2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Intr2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Intr2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Intr2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Intr2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Intr2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Intr2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Intr2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Intr2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Intr2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Intr2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Intr2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Intr2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Intr2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Intr2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Intr2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Intr2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Intr2, 31>;
  };
  struct Intr3 : mmio::Register<Intr3, mmio::access::RW1C, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Intr3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Intr3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Intr3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Intr3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Intr3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Intr3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Intr3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Intr3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Intr3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Intr3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Intr3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Intr3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Intr3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Intr3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Intr3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Intr3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Intr3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Intr3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Intr3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Intr3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Intr3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Intr3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Intr3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Intr3, 23>;
  };
  struct Proc0Inte0 : mmio::Register<Proc0Inte0, mmio::access::RW, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Proc0Inte0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Proc0Inte0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Proc0Inte0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Proc0Inte0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Proc0Inte0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Proc0Inte0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Proc0Inte0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Proc0Inte0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Proc0Inte0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Proc0Inte0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Proc0Inte0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Proc0Inte0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Proc0Inte0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Proc0Inte0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Proc0Inte0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Proc0Inte0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Proc0Inte0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Proc0Inte0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Proc0Inte0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Proc0Inte0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Proc0Inte0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Proc0Inte0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Proc0Inte0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Proc0Inte0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Proc0Inte0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Proc0Inte0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Proc0Inte0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Proc0Inte0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Proc0Inte0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Proc0Inte0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Proc0Inte0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Proc0Inte0, 31>;
  };
  struct Proc0Inte1 : mmio::Register<Proc0Inte1, mmio::access::RW, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Proc0Inte1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Proc0Inte1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Proc0Inte1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Proc0Inte1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Proc0Inte1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Proc0Inte1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Proc0Inte1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Proc0Inte1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Proc0Inte1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Proc0Inte1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Proc0Inte1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Proc0Inte1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Proc0Inte1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Proc0Inte1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Proc0Inte1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Proc0Inte1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Proc0Inte1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Proc0Inte1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Proc0Inte1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Proc0Inte1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Proc0Inte1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Proc0Inte1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Proc0Inte1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Proc0Inte1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Proc0Inte1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Proc0Inte1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Proc0Inte1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Proc0Inte1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Proc0Inte1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Proc0Inte1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Proc0Inte1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Proc0Inte1, 31>;
  };
  struct Proc0Inte2 : mmio::Register<Proc0Inte2, mmio::access::RW, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Proc0Inte2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Proc0Inte2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Proc0Inte2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Proc0Inte2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Proc0Inte2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Proc0Inte2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Proc0Inte2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Proc0Inte2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Proc0Inte2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Proc0Inte2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Proc0Inte2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Proc0Inte2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Proc0Inte2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Proc0Inte2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Proc0Inte2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Proc0Inte2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Proc0Inte2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Proc0Inte2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Proc0Inte2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Proc0Inte2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Proc0Inte2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Proc0Inte2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Proc0Inte2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Proc0Inte2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Proc0Inte2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Proc0Inte2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Proc0Inte2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Proc0Inte2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Proc0Inte2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Proc0Inte2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Proc0Inte2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Proc0Inte2, 31>;
  };
  struct Proc0Inte3 : mmio::Register<Proc0Inte3, mmio::access::RW, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Proc0Inte3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Proc0Inte3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Proc0Inte3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Proc0Inte3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Proc0Inte3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Proc0Inte3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Proc0Inte3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Proc0Inte3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Proc0Inte3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Proc0Inte3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Proc0Inte3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Proc0Inte3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Proc0Inte3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Proc0Inte3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Proc0Inte3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Proc0Inte3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Proc0Inte3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Proc0Inte3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Proc0Inte3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Proc0Inte3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Proc0Inte3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Proc0Inte3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Proc0Inte3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Proc0Inte3, 23>;
  };
  struct Proc0Intf0 : mmio::Register<Proc0Intf0, mmio::access::RW, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Proc0Intf0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Proc0Intf0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Proc0Intf0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Proc0Intf0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Proc0Intf0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Proc0Intf0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Proc0Intf0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Proc0Intf0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Proc0Intf0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Proc0Intf0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Proc0Intf0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Proc0Intf0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Proc0Intf0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Proc0Intf0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Proc0Intf0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Proc0Intf0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Proc0Intf0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Proc0Intf0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Proc0Intf0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Proc0Intf0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Proc0Intf0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Proc0Intf0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Proc0Intf0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Proc0Intf0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Proc0Intf0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Proc0Intf0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Proc0Intf0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Proc0Intf0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Proc0Intf0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Proc0Intf0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Proc0Intf0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Proc0Intf0, 31>;
  };
  struct Proc0Intf1 : mmio::Register<Proc0Intf1, mmio::access::RW, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Proc0Intf1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Proc0Intf1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Proc0Intf1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Proc0Intf1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Proc0Intf1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Proc0Intf1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Proc0Intf1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Proc0Intf1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Proc0Intf1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Proc0Intf1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Proc0Intf1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Proc0Intf1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Proc0Intf1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Proc0Intf1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Proc0Intf1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Proc0Intf1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Proc0Intf1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Proc0Intf1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Proc0Intf1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Proc0Intf1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Proc0Intf1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Proc0Intf1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Proc0Intf1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Proc0Intf1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Proc0Intf1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Proc0Intf1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Proc0Intf1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Proc0Intf1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Proc0Intf1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Proc0Intf1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Proc0Intf1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Proc0Intf1, 31>;
  };
  struct Proc0Intf2 : mmio::Register<Proc0Intf2, mmio::access::RW, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Proc0Intf2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Proc0Intf2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Proc0Intf2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Proc0Intf2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Proc0Intf2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Proc0Intf2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Proc0Intf2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Proc0Intf2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Proc0Intf2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Proc0Intf2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Proc0Intf2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Proc0Intf2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Proc0Intf2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Proc0Intf2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Proc0Intf2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Proc0Intf2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Proc0Intf2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Proc0Intf2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Proc0Intf2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Proc0Intf2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Proc0Intf2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Proc0Intf2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Proc0Intf2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Proc0Intf2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Proc0Intf2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Proc0Intf2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Proc0Intf2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Proc0Intf2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Proc0Intf2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Proc0Intf2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Proc0Intf2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Proc0Intf2, 31>;
  };
  struct Proc0Intf3 : mmio::Register<Proc0Intf3, mmio::access::RW, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Proc0Intf3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Proc0Intf3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Proc0Intf3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Proc0Intf3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Proc0Intf3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Proc0Intf3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Proc0Intf3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Proc0Intf3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Proc0Intf3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Proc0Intf3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Proc0Intf3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Proc0Intf3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Proc0Intf3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Proc0Intf3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Proc0Intf3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Proc0Intf3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Proc0Intf3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Proc0Intf3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Proc0Intf3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Proc0Intf3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Proc0Intf3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Proc0Intf3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Proc0Intf3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Proc0Intf3, 23>;
  };
  struct Proc0Ints0 : mmio::Register<Proc0Ints0, mmio::access::RO, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Proc0Ints0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Proc0Ints0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Proc0Ints0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Proc0Ints0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Proc0Ints0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Proc0Ints0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Proc0Ints0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Proc0Ints0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Proc0Ints0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Proc0Ints0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Proc0Ints0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Proc0Ints0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Proc0Ints0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Proc0Ints0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Proc0Ints0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Proc0Ints0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Proc0Ints0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Proc0Ints0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Proc0Ints0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Proc0Ints0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Proc0Ints0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Proc0Ints0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Proc0Ints0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Proc0Ints0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Proc0Ints0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Proc0Ints0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Proc0Ints0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Proc0Ints0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Proc0Ints0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Proc0Ints0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Proc0Ints0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Proc0Ints0, 31>;
  };
  struct Proc0Ints1 : mmio::Register<Proc0Ints1, mmio::access::RO, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Proc0Ints1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Proc0Ints1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Proc0Ints1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Proc0Ints1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Proc0Ints1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Proc0Ints1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Proc0Ints1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Proc0Ints1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Proc0Ints1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Proc0Ints1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Proc0Ints1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Proc0Ints1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Proc0Ints1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Proc0Ints1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Proc0Ints1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Proc0Ints1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Proc0Ints1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Proc0Ints1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Proc0Ints1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Proc0Ints1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Proc0Ints1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Proc0Ints1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Proc0Ints1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Proc0Ints1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Proc0Ints1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Proc0Ints1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Proc0Ints1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Proc0Ints1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Proc0Ints1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Proc0Ints1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Proc0Ints1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Proc0Ints1, 31>;
  };
  struct Proc0Ints2 : mmio::Register<Proc0Ints2, mmio::access::RO, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Proc0Ints2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Proc0Ints2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Proc0Ints2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Proc0Ints2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Proc0Ints2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Proc0Ints2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Proc0Ints2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Proc0Ints2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Proc0Ints2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Proc0Ints2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Proc0Ints2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Proc0Ints2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Proc0Ints2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Proc0Ints2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Proc0Ints2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Proc0Ints2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Proc0Ints2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Proc0Ints2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Proc0Ints2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Proc0Ints2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Proc0Ints2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Proc0Ints2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Proc0Ints2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Proc0Ints2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Proc0Ints2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Proc0Ints2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Proc0Ints2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Proc0Ints2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Proc0Ints2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Proc0Ints2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Proc0Ints2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Proc0Ints2, 31>;
  };
  struct Proc0Ints3 : mmio::Register<Proc0Ints3, mmio::access::RO, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Proc0Ints3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Proc0Ints3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Proc0Ints3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Proc0Ints3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Proc0Ints3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Proc0Ints3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Proc0Ints3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Proc0Ints3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Proc0Ints3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Proc0Ints3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Proc0Ints3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Proc0Ints3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Proc0Ints3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Proc0Ints3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Proc0Ints3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Proc0Ints3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Proc0Ints3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Proc0Ints3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Proc0Ints3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Proc0Ints3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Proc0Ints3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Proc0Ints3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Proc0Ints3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Proc0Ints3, 23>;
  };
  struct Proc1Inte0 : mmio::Register<Proc1Inte0, mmio::access::RW, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Proc1Inte0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Proc1Inte0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Proc1Inte0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Proc1Inte0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Proc1Inte0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Proc1Inte0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Proc1Inte0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Proc1Inte0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Proc1Inte0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Proc1Inte0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Proc1Inte0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Proc1Inte0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Proc1Inte0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Proc1Inte0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Proc1Inte0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Proc1Inte0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Proc1Inte0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Proc1Inte0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Proc1Inte0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Proc1Inte0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Proc1Inte0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Proc1Inte0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Proc1Inte0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Proc1Inte0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Proc1Inte0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Proc1Inte0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Proc1Inte0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Proc1Inte0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Proc1Inte0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Proc1Inte0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Proc1Inte0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Proc1Inte0, 31>;
  };
  struct Proc1Inte1 : mmio::Register<Proc1Inte1, mmio::access::RW, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Proc1Inte1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Proc1Inte1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Proc1Inte1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Proc1Inte1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Proc1Inte1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Proc1Inte1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Proc1Inte1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Proc1Inte1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Proc1Inte1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Proc1Inte1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Proc1Inte1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Proc1Inte1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Proc1Inte1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Proc1Inte1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Proc1Inte1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Proc1Inte1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Proc1Inte1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Proc1Inte1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Proc1Inte1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Proc1Inte1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Proc1Inte1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Proc1Inte1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Proc1Inte1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Proc1Inte1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Proc1Inte1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Proc1Inte1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Proc1Inte1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Proc1Inte1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Proc1Inte1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Proc1Inte1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Proc1Inte1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Proc1Inte1, 31>;
  };
  struct Proc1Inte2 : mmio::Register<Proc1Inte2, mmio::access::RW, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Proc1Inte2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Proc1Inte2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Proc1Inte2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Proc1Inte2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Proc1Inte2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Proc1Inte2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Proc1Inte2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Proc1Inte2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Proc1Inte2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Proc1Inte2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Proc1Inte2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Proc1Inte2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Proc1Inte2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Proc1Inte2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Proc1Inte2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Proc1Inte2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Proc1Inte2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Proc1Inte2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Proc1Inte2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Proc1Inte2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Proc1Inte2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Proc1Inte2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Proc1Inte2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Proc1Inte2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Proc1Inte2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Proc1Inte2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Proc1Inte2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Proc1Inte2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Proc1Inte2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Proc1Inte2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Proc1Inte2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Proc1Inte2, 31>;
  };
  struct Proc1Inte3 : mmio::Register<Proc1Inte3, mmio::access::RW, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Proc1Inte3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Proc1Inte3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Proc1Inte3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Proc1Inte3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Proc1Inte3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Proc1Inte3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Proc1Inte3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Proc1Inte3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Proc1Inte3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Proc1Inte3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Proc1Inte3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Proc1Inte3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Proc1Inte3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Proc1Inte3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Proc1Inte3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Proc1Inte3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Proc1Inte3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Proc1Inte3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Proc1Inte3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Proc1Inte3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Proc1Inte3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Proc1Inte3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Proc1Inte3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Proc1Inte3, 23>;
  };
  struct Proc1Intf0 : mmio::Register<Proc1Intf0, mmio::access::RW, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Proc1Intf0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Proc1Intf0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Proc1Intf0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Proc1Intf0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Proc1Intf0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Proc1Intf0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Proc1Intf0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Proc1Intf0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Proc1Intf0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Proc1Intf0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Proc1Intf0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Proc1Intf0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Proc1Intf0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Proc1Intf0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Proc1Intf0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Proc1Intf0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Proc1Intf0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Proc1Intf0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Proc1Intf0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Proc1Intf0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Proc1Intf0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Proc1Intf0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Proc1Intf0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Proc1Intf0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Proc1Intf0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Proc1Intf0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Proc1Intf0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Proc1Intf0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Proc1Intf0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Proc1Intf0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Proc1Intf0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Proc1Intf0, 31>;
  };
  struct Proc1Intf1 : mmio::Register<Proc1Intf1, mmio::access::RW, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Proc1Intf1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Proc1Intf1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Proc1Intf1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Proc1Intf1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Proc1Intf1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Proc1Intf1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Proc1Intf1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Proc1Intf1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Proc1Intf1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Proc1Intf1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Proc1Intf1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Proc1Intf1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Proc1Intf1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Proc1Intf1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Proc1Intf1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Proc1Intf1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Proc1Intf1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Proc1Intf1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Proc1Intf1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Proc1Intf1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Proc1Intf1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Proc1Intf1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Proc1Intf1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Proc1Intf1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Proc1Intf1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Proc1Intf1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Proc1Intf1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Proc1Intf1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Proc1Intf1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Proc1Intf1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Proc1Intf1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Proc1Intf1, 31>;
  };
  struct Proc1Intf2 : mmio::Register<Proc1Intf2, mmio::access::RW, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Proc1Intf2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Proc1Intf2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Proc1Intf2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Proc1Intf2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Proc1Intf2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Proc1Intf2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Proc1Intf2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Proc1Intf2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Proc1Intf2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Proc1Intf2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Proc1Intf2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Proc1Intf2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Proc1Intf2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Proc1Intf2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Proc1Intf2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Proc1Intf2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Proc1Intf2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Proc1Intf2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Proc1Intf2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Proc1Intf2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Proc1Intf2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Proc1Intf2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Proc1Intf2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Proc1Intf2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Proc1Intf2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Proc1Intf2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Proc1Intf2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Proc1Intf2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Proc1Intf2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Proc1Intf2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Proc1Intf2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Proc1Intf2, 31>;
  };
  struct Proc1Intf3 : mmio::Register<Proc1Intf3, mmio::access::RW, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Proc1Intf3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Proc1Intf3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Proc1Intf3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Proc1Intf3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Proc1Intf3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Proc1Intf3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Proc1Intf3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Proc1Intf3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Proc1Intf3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Proc1Intf3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Proc1Intf3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Proc1Intf3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Proc1Intf3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Proc1Intf3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Proc1Intf3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Proc1Intf3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Proc1Intf3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Proc1Intf3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Proc1Intf3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Proc1Intf3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Proc1Intf3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Proc1Intf3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Proc1Intf3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Proc1Intf3, 23>;
  };
  struct Proc1Ints0 : mmio::Register<Proc1Ints0, mmio::access::RO, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<Proc1Ints0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<Proc1Ints0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<Proc1Ints0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<Proc1Ints0, 3>;
    using Gpio1LevelLow = mmio::FlagField<Proc1Ints0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<Proc1Ints0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<Proc1Ints0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<Proc1Ints0, 7>;
    using Gpio2LevelLow = mmio::FlagField<Proc1Ints0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<Proc1Ints0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<Proc1Ints0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<Proc1Ints0, 11>;
    using Gpio3LevelLow = mmio::FlagField<Proc1Ints0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<Proc1Ints0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<Proc1Ints0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<Proc1Ints0, 15>;
    using Gpio4LevelLow = mmio::FlagField<Proc1Ints0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<Proc1Ints0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<Proc1Ints0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<Proc1Ints0, 19>;
    using Gpio5LevelLow = mmio::FlagField<Proc1Ints0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<Proc1Ints0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<Proc1Ints0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<Proc1Ints0, 23>;
    using Gpio6LevelLow = mmio::FlagField<Proc1Ints0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<Proc1Ints0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<Proc1Ints0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<Proc1Ints0, 27>;
    using Gpio7LevelLow = mmio::FlagField<Proc1Ints0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<Proc1Ints0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<Proc1Ints0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<Proc1Ints0, 31>;
  };
  struct Proc1Ints1 : mmio::Register<Proc1Ints1, mmio::access::RO, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<Proc1Ints1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<Proc1Ints1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<Proc1Ints1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<Proc1Ints1, 3>;
    using Gpio9LevelLow = mmio::FlagField<Proc1Ints1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<Proc1Ints1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<Proc1Ints1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<Proc1Ints1, 7>;
    using Gpio10LevelLow = mmio::FlagField<Proc1Ints1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<Proc1Ints1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<Proc1Ints1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<Proc1Ints1, 11>;
    using Gpio11LevelLow = mmio::FlagField<Proc1Ints1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<Proc1Ints1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<Proc1Ints1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<Proc1Ints1, 15>;
    using Gpio12LevelLow = mmio::FlagField<Proc1Ints1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<Proc1Ints1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<Proc1Ints1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<Proc1Ints1, 19>;
    using Gpio13LevelLow = mmio::FlagField<Proc1Ints1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<Proc1Ints1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<Proc1Ints1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<Proc1Ints1, 23>;
    using Gpio14LevelLow = mmio::FlagField<Proc1Ints1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<Proc1Ints1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<Proc1Ints1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<Proc1Ints1, 27>;
    using Gpio15LevelLow = mmio::FlagField<Proc1Ints1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<Proc1Ints1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<Proc1Ints1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<Proc1Ints1, 31>;
  };
  struct Proc1Ints2 : mmio::Register<Proc1Ints2, mmio::access::RO, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<Proc1Ints2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<Proc1Ints2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<Proc1Ints2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<Proc1Ints2, 3>;
    using Gpio17LevelLow = mmio::FlagField<Proc1Ints2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<Proc1Ints2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<Proc1Ints2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<Proc1Ints2, 7>;
    using Gpio18LevelLow = mmio::FlagField<Proc1Ints2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<Proc1Ints2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<Proc1Ints2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<Proc1Ints2, 11>;
    using Gpio19LevelLow = mmio::FlagField<Proc1Ints2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<Proc1Ints2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<Proc1Ints2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<Proc1Ints2, 15>;
    using Gpio20LevelLow = mmio::FlagField<Proc1Ints2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<Proc1Ints2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<Proc1Ints2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<Proc1Ints2, 19>;
    using Gpio21LevelLow = mmio::FlagField<Proc1Ints2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<Proc1Ints2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<Proc1Ints2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<Proc1Ints2, 23>;
    using Gpio22LevelLow = mmio::FlagField<Proc1Ints2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<Proc1Ints2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<Proc1Ints2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<Proc1Ints2, 27>;
    using Gpio23LevelLow = mmio::FlagField<Proc1Ints2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<Proc1Ints2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<Proc1Ints2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<Proc1Ints2, 31>;
  };
  struct Proc1Ints3 : mmio::Register<Proc1Ints3, mmio::access::RO, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<Proc1Ints3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<Proc1Ints3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<Proc1Ints3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<Proc1Ints3, 3>;
    using Gpio25LevelLow = mmio::FlagField<Proc1Ints3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<Proc1Ints3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<Proc1Ints3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<Proc1Ints3, 7>;
    using Gpio26LevelLow = mmio::FlagField<Proc1Ints3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<Proc1Ints3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<Proc1Ints3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<Proc1Ints3, 11>;
    using Gpio27LevelLow = mmio::FlagField<Proc1Ints3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<Proc1Ints3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<Proc1Ints3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<Proc1Ints3, 15>;
    using Gpio28LevelLow = mmio::FlagField<Proc1Ints3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<Proc1Ints3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<Proc1Ints3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<Proc1Ints3, 19>;
    using Gpio29LevelLow = mmio::FlagField<Proc1Ints3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<Proc1Ints3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<Proc1Ints3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<Proc1Ints3, 23>;
  };
  struct DormantWakeInte0 : mmio::Register<DormantWakeInte0, mmio::access::RW, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<DormantWakeInte0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<DormantWakeInte0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<DormantWakeInte0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<DormantWakeInte0, 3>;
    using Gpio1LevelLow = mmio::FlagField<DormantWakeInte0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<DormantWakeInte0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<DormantWakeInte0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<DormantWakeInte0, 7>;
    using Gpio2LevelLow = mmio::FlagField<DormantWakeInte0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<DormantWakeInte0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<DormantWakeInte0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<DormantWakeInte0, 11>;
    using Gpio3LevelLow = mmio::FlagField<DormantWakeInte0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<DormantWakeInte0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<DormantWakeInte0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<DormantWakeInte0, 15>;
    using Gpio4LevelLow = mmio::FlagField<DormantWakeInte0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<DormantWakeInte0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<DormantWakeInte0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<DormantWakeInte0, 19>;
    using Gpio5LevelLow = mmio::FlagField<DormantWakeInte0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<DormantWakeInte0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<DormantWakeInte0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<DormantWakeInte0, 23>;
    using Gpio6LevelLow = mmio::FlagField<DormantWakeInte0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<DormantWakeInte0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<DormantWakeInte0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<DormantWakeInte0, 27>;
    using Gpio7LevelLow = mmio::FlagField<DormantWakeInte0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<DormantWakeInte0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<DormantWakeInte0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<DormantWakeInte0, 31>;
  };
  struct DormantWakeInte1 : mmio::Register<DormantWakeInte1, mmio::access::RW, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<DormantWakeInte1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<DormantWakeInte1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<DormantWakeInte1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<DormantWakeInte1, 3>;
    using Gpio9LevelLow = mmio::FlagField<DormantWakeInte1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<DormantWakeInte1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<DormantWakeInte1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<DormantWakeInte1, 7>;
    using Gpio10LevelLow = mmio::FlagField<DormantWakeInte1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<DormantWakeInte1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<DormantWakeInte1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<DormantWakeInte1, 11>;
    using Gpio11LevelLow = mmio::FlagField<DormantWakeInte1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<DormantWakeInte1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<DormantWakeInte1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<DormantWakeInte1, 15>;
    using Gpio12LevelLow = mmio::FlagField<DormantWakeInte1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<DormantWakeInte1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<DormantWakeInte1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<DormantWakeInte1, 19>;
    using Gpio13LevelLow = mmio::FlagField<DormantWakeInte1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<DormantWakeInte1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<DormantWakeInte1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<DormantWakeInte1, 23>;
    using Gpio14LevelLow = mmio::FlagField<DormantWakeInte1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<DormantWakeInte1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<DormantWakeInte1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<DormantWakeInte1, 27>;
    using Gpio15LevelLow = mmio::FlagField<DormantWakeInte1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<DormantWakeInte1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<DormantWakeInte1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<DormantWakeInte1, 31>;
  };
  struct DormantWakeInte2 : mmio::Register<DormantWakeInte2, mmio::access::RW, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<DormantWakeInte2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<DormantWakeInte2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<DormantWakeInte2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<DormantWakeInte2, 3>;
    using Gpio17LevelLow = mmio::FlagField<DormantWakeInte2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<DormantWakeInte2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<DormantWakeInte2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<DormantWakeInte2, 7>;
    using Gpio18LevelLow = mmio::FlagField<DormantWakeInte2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<DormantWakeInte2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<DormantWakeInte2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<DormantWakeInte2, 11>;
    using Gpio19LevelLow = mmio::FlagField<DormantWakeInte2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<DormantWakeInte2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<DormantWakeInte2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<DormantWakeInte2, 15>;
    using Gpio20LevelLow = mmio::FlagField<DormantWakeInte2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<DormantWakeInte2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<DormantWakeInte2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<DormantWakeInte2, 19>;
    using Gpio21LevelLow = mmio::FlagField<DormantWakeInte2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<DormantWakeInte2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<DormantWakeInte2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<DormantWakeInte2, 23>;
    using Gpio22LevelLow = mmio::FlagField<DormantWakeInte2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<DormantWakeInte2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<DormantWakeInte2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<DormantWakeInte2, 27>;
    using Gpio23LevelLow = mmio::FlagField<DormantWakeInte2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<DormantWakeInte2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<DormantWakeInte2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<DormantWakeInte2, 31>;
  };
  struct DormantWakeInte3 : mmio::Register<DormantWakeInte3, mmio::access::RW, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<DormantWakeInte3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<DormantWakeInte3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<DormantWakeInte3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<DormantWakeInte3, 3>;
    using Gpio25LevelLow = mmio::FlagField<DormantWakeInte3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<DormantWakeInte3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<DormantWakeInte3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<DormantWakeInte3, 7>;
    using Gpio26LevelLow = mmio::FlagField<DormantWakeInte3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<DormantWakeInte3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<DormantWakeInte3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<DormantWakeInte3, 11>;
    using Gpio27LevelLow = mmio::FlagField<DormantWakeInte3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<DormantWakeInte3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<DormantWakeInte3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<DormantWakeInte3, 15>;
    using Gpio28LevelLow = mmio::FlagField<DormantWakeInte3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<DormantWakeInte3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<DormantWakeInte3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<DormantWakeInte3, 19>;
    using Gpio29LevelLow = mmio::FlagField<DormantWakeInte3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<DormantWakeInte3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<DormantWakeInte3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<DormantWakeInte3, 23>;
  };
  struct DormantWakeIntf0 : mmio::Register<DormantWakeIntf0, mmio::access::RW, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<DormantWakeIntf0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<DormantWakeIntf0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<DormantWakeIntf0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<DormantWakeIntf0, 3>;
    using Gpio1LevelLow = mmio::FlagField<DormantWakeIntf0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<DormantWakeIntf0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<DormantWakeIntf0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<DormantWakeIntf0, 7>;
    using Gpio2LevelLow = mmio::FlagField<DormantWakeIntf0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<DormantWakeIntf0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<DormantWakeIntf0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<DormantWakeIntf0, 11>;
    using Gpio3LevelLow = mmio::FlagField<DormantWakeIntf0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<DormantWakeIntf0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<DormantWakeIntf0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<DormantWakeIntf0, 15>;
    using Gpio4LevelLow = mmio::FlagField<DormantWakeIntf0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<DormantWakeIntf0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<DormantWakeIntf0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<DormantWakeIntf0, 19>;
    using Gpio5LevelLow = mmio::FlagField<DormantWakeIntf0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<DormantWakeIntf0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<DormantWakeIntf0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<DormantWakeIntf0, 23>;
    using Gpio6LevelLow = mmio::FlagField<DormantWakeIntf0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<DormantWakeIntf0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<DormantWakeIntf0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<DormantWakeIntf0, 27>;
    using Gpio7LevelLow = mmio::FlagField<DormantWakeIntf0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<DormantWakeIntf0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<DormantWakeIntf0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<DormantWakeIntf0, 31>;
  };
  struct DormantWakeIntf1 : mmio::Register<DormantWakeIntf1, mmio::access::RW, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<DormantWakeIntf1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<DormantWakeIntf1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<DormantWakeIntf1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<DormantWakeIntf1, 3>;
    using Gpio9LevelLow = mmio::FlagField<DormantWakeIntf1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<DormantWakeIntf1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<DormantWakeIntf1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<DormantWakeIntf1, 7>;
    using Gpio10LevelLow = mmio::FlagField<DormantWakeIntf1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<DormantWakeIntf1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<DormantWakeIntf1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<DormantWakeIntf1, 11>;
    using Gpio11LevelLow = mmio::FlagField<DormantWakeIntf1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<DormantWakeIntf1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<DormantWakeIntf1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<DormantWakeIntf1, 15>;
    using Gpio12LevelLow = mmio::FlagField<DormantWakeIntf1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<DormantWakeIntf1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<DormantWakeIntf1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<DormantWakeIntf1, 19>;
    using Gpio13LevelLow = mmio::FlagField<DormantWakeIntf1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<DormantWakeIntf1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<DormantWakeIntf1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<DormantWakeIntf1, 23>;
    using Gpio14LevelLow = mmio::FlagField<DormantWakeIntf1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<DormantWakeIntf1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<DormantWakeIntf1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<DormantWakeIntf1, 27>;
    using Gpio15LevelLow = mmio::FlagField<DormantWakeIntf1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<DormantWakeIntf1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<DormantWakeIntf1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<DormantWakeIntf1, 31>;
  };
  struct DormantWakeIntf2 : mmio::Register<DormantWakeIntf2, mmio::access::RW, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<DormantWakeIntf2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<DormantWakeIntf2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<DormantWakeIntf2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<DormantWakeIntf2, 3>;
    using Gpio17LevelLow = mmio::FlagField<DormantWakeIntf2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<DormantWakeIntf2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<DormantWakeIntf2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<DormantWakeIntf2, 7>;
    using Gpio18LevelLow = mmio::FlagField<DormantWakeIntf2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<DormantWakeIntf2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<DormantWakeIntf2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<DormantWakeIntf2, 11>;
    using Gpio19LevelLow = mmio::FlagField<DormantWakeIntf2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<DormantWakeIntf2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<DormantWakeIntf2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<DormantWakeIntf2, 15>;
    using Gpio20LevelLow = mmio::FlagField<DormantWakeIntf2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<DormantWakeIntf2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<DormantWakeIntf2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<DormantWakeIntf2, 19>;
    using Gpio21LevelLow = mmio::FlagField<DormantWakeIntf2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<DormantWakeIntf2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<DormantWakeIntf2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<DormantWakeIntf2, 23>;
    using Gpio22LevelLow = mmio::FlagField<DormantWakeIntf2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<DormantWakeIntf2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<DormantWakeIntf2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<DormantWakeIntf2, 27>;
    using Gpio23LevelLow = mmio::FlagField<DormantWakeIntf2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<DormantWakeIntf2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<DormantWakeIntf2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<DormantWakeIntf2, 31>;
  };
  struct DormantWakeIntf3 : mmio::Register<DormantWakeIntf3, mmio::access::RW, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<DormantWakeIntf3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<DormantWakeIntf3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<DormantWakeIntf3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<DormantWakeIntf3, 3>;
    using Gpio25LevelLow = mmio::FlagField<DormantWakeIntf3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<DormantWakeIntf3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<DormantWakeIntf3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<DormantWakeIntf3, 7>;
    using Gpio26LevelLow = mmio::FlagField<DormantWakeIntf3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<DormantWakeIntf3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<DormantWakeIntf3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<DormantWakeIntf3, 11>;
    using Gpio27LevelLow = mmio::FlagField<DormantWakeIntf3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<DormantWakeIntf3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<DormantWakeIntf3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<DormantWakeIntf3, 15>;
    using Gpio28LevelLow = mmio::FlagField<DormantWakeIntf3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<DormantWakeIntf3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<DormantWakeIntf3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<DormantWakeIntf3, 19>;
    using Gpio29LevelLow = mmio::FlagField<DormantWakeIntf3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<DormantWakeIntf3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<DormantWakeIntf3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<DormantWakeIntf3, 23>;
  };
  struct DormantWakeInts0 : mmio::Register<DormantWakeInts0, mmio::access::RO, AtomicOps> {
    using Gpio0LevelLow = mmio::FlagField<DormantWakeInts0, 0>;
    using Gpio0LevelHigh = mmio::FlagField<DormantWakeInts0, 1>;
    using Gpio0EdgeLow = mmio::FlagField<DormantWakeInts0, 2>;
    using Gpio0EdgeHigh = mmio::FlagField<DormantWakeInts0, 3>;
    using Gpio1LevelLow = mmio::FlagField<DormantWakeInts0, 4>;
    using Gpio1LevelHigh = mmio::FlagField<DormantWakeInts0, 5>;
    using Gpio1EdgeLow = mmio::FlagField<DormantWakeInts0, 6>;
    using Gpio1EdgeHigh = mmio::FlagField<DormantWakeInts0, 7>;
    using Gpio2LevelLow = mmio::FlagField<DormantWakeInts0, 8>;
    using Gpio2LevelHigh = mmio::FlagField<DormantWakeInts0, 9>;
    using Gpio2EdgeLow = mmio::FlagField<DormantWakeInts0, 10>;
    using Gpio2EdgeHigh = mmio::FlagField<DormantWakeInts0, 11>;
    using Gpio3LevelLow = mmio::FlagField<DormantWakeInts0, 12>;
    using Gpio3LevelHigh = mmio::FlagField<DormantWakeInts0, 13>;
    using Gpio3EdgeLow = mmio::FlagField<DormantWakeInts0, 14>;
    using Gpio3EdgeHigh = mmio::FlagField<DormantWakeInts0, 15>;
    using Gpio4LevelLow = mmio::FlagField<DormantWakeInts0, 16>;
    using Gpio4LevelHigh = mmio::FlagField<DormantWakeInts0, 17>;
    using Gpio4EdgeLow = mmio::FlagField<DormantWakeInts0, 18>;
    using Gpio4EdgeHigh = mmio::FlagField<DormantWakeInts0, 19>;
    using Gpio5LevelLow = mmio::FlagField<DormantWakeInts0, 20>;
    using Gpio5LevelHigh = mmio::FlagField<DormantWakeInts0, 21>;
    using Gpio5EdgeLow = mmio::FlagField<DormantWakeInts0, 22>;
    using Gpio5EdgeHigh = mmio::FlagField<DormantWakeInts0, 23>;
    using Gpio6LevelLow = mmio::FlagField<DormantWakeInts0, 24>;
    using Gpio6LevelHigh = mmio::FlagField<DormantWakeInts0, 25>;
    using Gpio6EdgeLow = mmio::FlagField<DormantWakeInts0, 26>;
    using Gpio6EdgeHigh = mmio::FlagField<DormantWakeInts0, 27>;
    using Gpio7LevelLow = mmio::FlagField<DormantWakeInts0, 28>;
    using Gpio7LevelHigh = mmio::FlagField<DormantWakeInts0, 29>;
    using Gpio7EdgeLow = mmio::FlagField<DormantWakeInts0, 30>;
    using Gpio7EdgeHigh = mmio::FlagField<DormantWakeInts0, 31>;
  };
  struct DormantWakeInts1 : mmio::Register<DormantWakeInts1, mmio::access::RO, AtomicOps> {
    using Gpio8LevelLow = mmio::FlagField<DormantWakeInts1, 0>;
    using Gpio8LevelHigh = mmio::FlagField<DormantWakeInts1, 1>;
    using Gpio8EdgeLow = mmio::FlagField<DormantWakeInts1, 2>;
    using Gpio8EdgeHigh = mmio::FlagField<DormantWakeInts1, 3>;
    using Gpio9LevelLow = mmio::FlagField<DormantWakeInts1, 4>;
    using Gpio9LevelHigh = mmio::FlagField<DormantWakeInts1, 5>;
    using Gpio9EdgeLow = mmio::FlagField<DormantWakeInts1, 6>;
    using Gpio9EdgeHigh = mmio::FlagField<DormantWakeInts1, 7>;
    using Gpio10LevelLow = mmio::FlagField<DormantWakeInts1, 8>;
    using Gpio10LevelHigh = mmio::FlagField<DormantWakeInts1, 9>;
    using Gpio10EdgeLow = mmio::FlagField<DormantWakeInts1, 10>;
    using Gpio10EdgeHigh = mmio::FlagField<DormantWakeInts1, 11>;
    using Gpio11LevelLow = mmio::FlagField<DormantWakeInts1, 12>;
    using Gpio11LevelHigh = mmio::FlagField<DormantWakeInts1, 13>;
    using Gpio11EdgeLow = mmio::FlagField<DormantWakeInts1, 14>;
    using Gpio11EdgeHigh = mmio::FlagField<DormantWakeInts1, 15>;
    using Gpio12LevelLow = mmio::FlagField<DormantWakeInts1, 16>;
    using Gpio12LevelHigh = mmio::FlagField<DormantWakeInts1, 17>;
    using Gpio12EdgeLow = mmio::FlagField<DormantWakeInts1, 18>;
    using Gpio12EdgeHigh = mmio::FlagField<DormantWakeInts1, 19>;
    using Gpio13LevelLow = mmio::FlagField<DormantWakeInts1, 20>;
    using Gpio13LevelHigh = mmio::FlagField<DormantWakeInts1, 21>;
    using Gpio13EdgeLow = mmio::FlagField<DormantWakeInts1, 22>;
    using Gpio13EdgeHigh = mmio::FlagField<DormantWakeInts1, 23>;
    using Gpio14LevelLow = mmio::FlagField<DormantWakeInts1, 24>;
    using Gpio14LevelHigh = mmio::FlagField<DormantWakeInts1, 25>;
    using Gpio14EdgeLow = mmio::FlagField<DormantWakeInts1, 26>;
    using Gpio14EdgeHigh = mmio::FlagField<DormantWakeInts1, 27>;
    using Gpio15LevelLow = mmio::FlagField<DormantWakeInts1, 28>;
    using Gpio15LevelHigh = mmio::FlagField<DormantWakeInts1, 29>;
    using Gpio15EdgeLow = mmio::FlagField<DormantWakeInts1, 30>;
    using Gpio15EdgeHigh = mmio::FlagField<DormantWakeInts1, 31>;
  };
  struct DormantWakeInts2 : mmio::Register<DormantWakeInts2, mmio::access::RO, AtomicOps> {
    using Gpio16LevelLow = mmio::FlagField<DormantWakeInts2, 0>;
    using Gpio16LevelHigh = mmio::FlagField<DormantWakeInts2, 1>;
    using Gpio16EdgeLow = mmio::FlagField<DormantWakeInts2, 2>;
    using Gpio16EdgeHigh = mmio::FlagField<DormantWakeInts2, 3>;
    using Gpio17LevelLow = mmio::FlagField<DormantWakeInts2, 4>;
    using Gpio17LevelHigh = mmio::FlagField<DormantWakeInts2, 5>;
    using Gpio17EdgeLow = mmio::FlagField<DormantWakeInts2, 6>;
    using Gpio17EdgeHigh = mmio::FlagField<DormantWakeInts2, 7>;
    using Gpio18LevelLow = mmio::FlagField<DormantWakeInts2, 8>;
    using Gpio18LevelHigh = mmio::FlagField<DormantWakeInts2, 9>;
    using Gpio18EdgeLow = mmio::FlagField<DormantWakeInts2, 10>;
    using Gpio18EdgeHigh = mmio::FlagField<DormantWakeInts2, 11>;
    using Gpio19LevelLow = mmio::FlagField<DormantWakeInts2, 12>;
    using Gpio19LevelHigh = mmio::FlagField<DormantWakeInts2, 13>;
    using Gpio19EdgeLow = mmio::FlagField<DormantWakeInts2, 14>;
    using Gpio19EdgeHigh = mmio::FlagField<DormantWakeInts2, 15>;
    using Gpio20LevelLow = mmio::FlagField<DormantWakeInts2, 16>;
    using Gpio20LevelHigh = mmio::FlagField<DormantWakeInts2, 17>;
    using Gpio20EdgeLow = mmio::FlagField<DormantWakeInts2, 18>;
    using Gpio20EdgeHigh = mmio::FlagField<DormantWakeInts2, 19>;
    using Gpio21LevelLow = mmio::FlagField<DormantWakeInts2, 20>;
    using Gpio21LevelHigh = mmio::FlagField<DormantWakeInts2, 21>;
    using Gpio21EdgeLow = mmio::FlagField<DormantWakeInts2, 22>;
    using Gpio21EdgeHigh = mmio::FlagField<DormantWakeInts2, 23>;
    using Gpio22LevelLow = mmio::FlagField<DormantWakeInts2, 24>;
    using Gpio22LevelHigh = mmio::FlagField<DormantWakeInts2, 25>;
    using Gpio22EdgeLow = mmio::FlagField<DormantWakeInts2, 26>;
    using Gpio22EdgeHigh = mmio::FlagField<DormantWakeInts2, 27>;
    using Gpio23LevelLow = mmio::FlagField<DormantWakeInts2, 28>;
    using Gpio23LevelHigh = mmio::FlagField<DormantWakeInts2, 29>;
    using Gpio23EdgeLow = mmio::FlagField<DormantWakeInts2, 30>;
    using Gpio23EdgeHigh = mmio::FlagField<DormantWakeInts2, 31>;
  };
  struct DormantWakeInts3 : mmio::Register<DormantWakeInts3, mmio::access::RO, AtomicOps> {
    using Gpio24LevelLow = mmio::FlagField<DormantWakeInts3, 0>;
    using Gpio24LevelHigh = mmio::FlagField<DormantWakeInts3, 1>;
    using Gpio24EdgeLow = mmio::FlagField<DormantWakeInts3, 2>;
    using Gpio24EdgeHigh = mmio::FlagField<DormantWakeInts3, 3>;
    using Gpio25LevelLow = mmio::FlagField<DormantWakeInts3, 4>;
    using Gpio25LevelHigh = mmio::FlagField<DormantWakeInts3, 5>;
    using Gpio25EdgeLow = mmio::FlagField<DormantWakeInts3, 6>;
    using Gpio25EdgeHigh = mmio::FlagField<DormantWakeInts3, 7>;
    using Gpio26LevelLow = mmio::FlagField<DormantWakeInts3, 8>;
    using Gpio26LevelHigh = mmio::FlagField<DormantWakeInts3, 9>;
    using Gpio26EdgeLow = mmio::FlagField<DormantWakeInts3, 10>;
    using Gpio26EdgeHigh = mmio::FlagField<DormantWakeInts3, 11>;
    using Gpio27LevelLow = mmio::FlagField<DormantWakeInts3, 12>;
    using Gpio27LevelHigh = mmio::FlagField<DormantWakeInts3, 13>;
    using Gpio27EdgeLow = mmio::FlagField<DormantWakeInts3, 14>;
    using Gpio27EdgeHigh = mmio::FlagField<DormantWakeInts3, 15>;
    using Gpio28LevelLow = mmio::FlagField<DormantWakeInts3, 16>;
    using Gpio28LevelHigh = mmio::FlagField<DormantWakeInts3, 17>;
    using Gpio28EdgeLow = mmio::FlagField<DormantWakeInts3, 18>;
    using Gpio28EdgeHigh = mmio::FlagField<DormantWakeInts3, 19>;
    using Gpio29LevelLow = mmio::FlagField<DormantWakeInts3, 20>;
    using Gpio29LevelHigh = mmio::FlagField<DormantWakeInts3, 21>;
    using Gpio29EdgeLow = mmio::FlagField<DormantWakeInts3, 22>;
    using Gpio29EdgeHigh = mmio::FlagField<DormantWakeInts3, 23>;
  };

  Gpio0Status gpio0_status;  // 0x0000
  Gpio0Ctrl gpio0_ctrl;  // 0x0004
  Gpio1Status gpio1_status;  // 0x0008
  Gpio1Ctrl gpio1_ctrl;  // 0x000c
  Gpio2Status gpio2_status;  // 0x0010
  Gpio2Ctrl gpio2_ctrl;  // 0x0014
  Gpio3Status gpio3_status;  // 0x0018
  Gpio3Ctrl gpio3_ctrl;  // 0x001c
  Gpio4Status gpio4_status;  // 0x0020
  Gpio4Ctrl gpio4_ctrl;  // 0x0024
  Gpio5Status gpio5_status;  // 0x0028
  Gpio5Ctrl gpio5_ctrl;  // 0x002c
  Gpio6Status gpio6_status;  // 0x0030
  Gpio6Ctrl gpio6_ctrl;  // 0x0034
  Gpio7Status gpio7_status;  // 0x0038
  Gpio7Ctrl gpio7_ctrl;  // 0x003c
  Gpio8Status gpio8_status;  // 0x0040
  Gpio8Ctrl gpio8_ctrl;  // 0x0044
  Gpio9Status gpio9_status;  // 0x0048
  Gpio9Ctrl gpio9_ctrl;  // 0x004c
  Gpio10Status gpio10_status;  // 0x0050
  Gpio10Ctrl gpio10_ctrl;  // 0x0054
  Gpio11Status gpio11_status;  // 0x0058
  Gpio11Ctrl gpio11_ctrl;  // 0x005c
  Gpio12Status gpio12_status;  // 0x0060
  Gpio12Ctrl gpio12_ctrl;  // 0x0064
  Gpio13Status gpio13_status;  // 0x0068
  Gpio13Ctrl gpio13_ctrl;  // 0x006c
  Gpio14Status gpio14_status;  // 0x0070
  Gpio14Ctrl gpio14_ctrl;  // 0x0074
  Gpio15Status gpio15_status;  // 0x0078
  Gpio15Ctrl gpio15_ctrl;  // 0x007c
  Gpio16Status gpio16_status;  // 0x0080
  Gpio16Ctrl gpio16_ctrl;  // 0x0084
  Gpio17Status gpio17_status;  // 0x0088
  Gpio17Ctrl gpio17_ctrl;  // 0x008c
  Gpio18Status gpio18_status;  // 0x0090
  Gpio18Ctrl gpio18_ctrl;  // 0x0094
  Gpio19Status gpio19_status;  // 0x0098
  Gpio19Ctrl gpio19_ctrl;  // 0x009c
  Gpio20Status gpio20_status;  // 0x00a0
  Gpio20Ctrl gpio20_ctrl;  // 0x00a4
  Gpio21Status gpio21_status;  // 0x00a8
  Gpio21Ctrl gpio21_ctrl;  // 0x00ac
  Gpio22Status gpio22_status;  // 0x00b0
  Gpio22Ctrl gpio22_ctrl;  // 0x00b4
  Gpio23Status gpio23_status;  // 0x00b8
  Gpio23Ctrl gpio23_ctrl;  // 0x00bc
  Gpio24Status gpio24_status;  // 0x00c0
  Gpio24Ctrl gpio24_ctrl;  // 0x00c4
  Gpio25Status gpio25_status;  // 0x00c8
  Gpio25Ctrl gpio25_ctrl;  // 0x00cc
  Gpio26Status gpio26_status;  // 0x00d0
  Gpio26Ctrl gpio26_ctrl;  // 0x00d4
  Gpio27Status gpio27_status;  // 0x00d8
  Gpio27Ctrl gpio27_ctrl;  // 0x00dc
  Gpio28Status gpio28_status;  // 0x00e0
  Gpio28Ctrl gpio28_ctrl;  // 0x00e4
  Gpio29Status gpio29_status;  // 0x00e8
  Gpio29Ctrl gpio29_ctrl;  // 0x00ec
  Intr0 intr0;  // 0x00f0
  Intr1 intr1;  // 0x00f4
  Intr2 intr2;  // 0x00f8
  Intr3 intr3;  // 0x00fc
  Proc0Inte0 proc0_inte0;  // 0x0100
  Proc0Inte1 proc0_inte1;  // 0x0104
  Proc0Inte2 proc0_inte2;  // 0x0108
  Proc0Inte3 proc0_inte3;  // 0x010c
  Proc0Intf0 proc0_intf0;  // 0x0110
  Proc0Intf1 proc0_intf1;  // 0x0114
  Proc0Intf2 proc0_intf2;  // 0x0118
  Proc0Intf3 proc0_intf3;  // 0x011c
  Proc0Ints0 proc0_ints0;  // 0x0120
  Proc0Ints1 proc0_ints1;  // 0x0124
  Proc0Ints2 proc0_ints2;  // 0x0128
  Proc0Ints3 proc0_ints3;  // 0x012c
  Proc1Inte0 proc1_inte0;  // 0x0130
  Proc1Inte1 proc1_inte1;  // 0x0134
  Proc1Inte2 proc1_inte2;  // 0x0138
  Proc1Inte3 proc1_inte3;  // 0x013c
  Proc1Intf0 proc1_intf0;  // 0x0140
  Proc1Intf1 proc1_intf1;  // 0x0144
  Proc1Intf2 proc1_intf2;  // 0x0148
  Proc1Intf3 proc1_intf3;  // 0x014c
  Proc1Ints0 proc1_ints0;  // 0x0150
  Proc1Ints1 proc1_ints1;  // 0x0154
  Proc1Ints2 proc1_ints2;  // 0x0158
  Proc1Ints3 proc1_ints3;  // 0x015c
  DormantWakeInte0 dormant_wake_inte0;  // 0x0160
  DormantWakeInte1 dormant_wake_inte1;  // 0x0164
  DormantWakeInte2 dormant_wake_inte2;  // 0x0168
  DormantWakeInte3 dormant_wake_inte3;  // 0x016c
  DormantWakeIntf0 dormant_wake_intf0;  // 0x0170
  DormantWakeIntf1 dormant_wake_intf1;  // 0x0174
  DormantWakeIntf2 dormant_wake_intf2;  // 0x0178
  DormantWakeIntf3 dormant_wake_intf3;  // 0x017c
  DormantWakeInts0 dormant_wake_ints0;  // 0x0180
  DormantWakeInts1 dormant_wake_ints1;  // 0x0184
  DormantWakeInts2 dormant_wake_ints2;  // 0x0188
  DormantWakeInts3 dormant_wake_ints3;  // 0x018c
};

inline constexpr std::uintptr_t kIoBank0Base = 0x40014000u;
inline IoBank0<mmio::Rp2040AtomicOps>& iobank0() noexcept {
  return addr::mmio_at<IoBank0<mmio::Rp2040AtomicOps>, kIoBank0Base>();
}

using HwIoBank0 = IoBank0<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwIoBank0>);
static_assert(sizeof(HwIoBank0) == 0x0190);
static_assert(offsetof(HwIoBank0, gpio0_status) == 0x0000);
static_assert(offsetof(HwIoBank0, gpio0_ctrl) == 0x0004);
static_assert(offsetof(HwIoBank0, gpio1_status) == 0x0008);
static_assert(offsetof(HwIoBank0, gpio1_ctrl) == 0x000c);
static_assert(offsetof(HwIoBank0, gpio2_status) == 0x0010);
static_assert(offsetof(HwIoBank0, gpio2_ctrl) == 0x0014);
static_assert(offsetof(HwIoBank0, gpio3_status) == 0x0018);
static_assert(offsetof(HwIoBank0, gpio3_ctrl) == 0x001c);
static_assert(offsetof(HwIoBank0, gpio4_status) == 0x0020);
static_assert(offsetof(HwIoBank0, gpio4_ctrl) == 0x0024);
static_assert(offsetof(HwIoBank0, gpio5_status) == 0x0028);
static_assert(offsetof(HwIoBank0, gpio5_ctrl) == 0x002c);
static_assert(offsetof(HwIoBank0, gpio6_status) == 0x0030);
static_assert(offsetof(HwIoBank0, gpio6_ctrl) == 0x0034);
static_assert(offsetof(HwIoBank0, gpio7_status) == 0x0038);
static_assert(offsetof(HwIoBank0, gpio7_ctrl) == 0x003c);
static_assert(offsetof(HwIoBank0, gpio8_status) == 0x0040);
static_assert(offsetof(HwIoBank0, gpio8_ctrl) == 0x0044);
static_assert(offsetof(HwIoBank0, gpio9_status) == 0x0048);
static_assert(offsetof(HwIoBank0, gpio9_ctrl) == 0x004c);
static_assert(offsetof(HwIoBank0, gpio10_status) == 0x0050);
static_assert(offsetof(HwIoBank0, gpio10_ctrl) == 0x0054);
static_assert(offsetof(HwIoBank0, gpio11_status) == 0x0058);
static_assert(offsetof(HwIoBank0, gpio11_ctrl) == 0x005c);
static_assert(offsetof(HwIoBank0, gpio12_status) == 0x0060);
static_assert(offsetof(HwIoBank0, gpio12_ctrl) == 0x0064);
static_assert(offsetof(HwIoBank0, gpio13_status) == 0x0068);
static_assert(offsetof(HwIoBank0, gpio13_ctrl) == 0x006c);
static_assert(offsetof(HwIoBank0, gpio14_status) == 0x0070);
static_assert(offsetof(HwIoBank0, gpio14_ctrl) == 0x0074);
static_assert(offsetof(HwIoBank0, gpio15_status) == 0x0078);
static_assert(offsetof(HwIoBank0, gpio15_ctrl) == 0x007c);
static_assert(offsetof(HwIoBank0, gpio16_status) == 0x0080);
static_assert(offsetof(HwIoBank0, gpio16_ctrl) == 0x0084);
static_assert(offsetof(HwIoBank0, gpio17_status) == 0x0088);
static_assert(offsetof(HwIoBank0, gpio17_ctrl) == 0x008c);
static_assert(offsetof(HwIoBank0, gpio18_status) == 0x0090);
static_assert(offsetof(HwIoBank0, gpio18_ctrl) == 0x0094);
static_assert(offsetof(HwIoBank0, gpio19_status) == 0x0098);
static_assert(offsetof(HwIoBank0, gpio19_ctrl) == 0x009c);
static_assert(offsetof(HwIoBank0, gpio20_status) == 0x00a0);
static_assert(offsetof(HwIoBank0, gpio20_ctrl) == 0x00a4);
static_assert(offsetof(HwIoBank0, gpio21_status) == 0x00a8);
static_assert(offsetof(HwIoBank0, gpio21_ctrl) == 0x00ac);
static_assert(offsetof(HwIoBank0, gpio22_status) == 0x00b0);
static_assert(offsetof(HwIoBank0, gpio22_ctrl) == 0x00b4);
static_assert(offsetof(HwIoBank0, gpio23_status) == 0x00b8);
static_assert(offsetof(HwIoBank0, gpio23_ctrl) == 0x00bc);
static_assert(offsetof(HwIoBank0, gpio24_status) == 0x00c0);
static_assert(offsetof(HwIoBank0, gpio24_ctrl) == 0x00c4);
static_assert(offsetof(HwIoBank0, gpio25_status) == 0x00c8);
static_assert(offsetof(HwIoBank0, gpio25_ctrl) == 0x00cc);
static_assert(offsetof(HwIoBank0, gpio26_status) == 0x00d0);
static_assert(offsetof(HwIoBank0, gpio26_ctrl) == 0x00d4);
static_assert(offsetof(HwIoBank0, gpio27_status) == 0x00d8);
static_assert(offsetof(HwIoBank0, gpio27_ctrl) == 0x00dc);
static_assert(offsetof(HwIoBank0, gpio28_status) == 0x00e0);
static_assert(offsetof(HwIoBank0, gpio28_ctrl) == 0x00e4);
static_assert(offsetof(HwIoBank0, gpio29_status) == 0x00e8);
static_assert(offsetof(HwIoBank0, gpio29_ctrl) == 0x00ec);
static_assert(offsetof(HwIoBank0, intr0) == 0x00f0);
static_assert(offsetof(HwIoBank0, intr1) == 0x00f4);
static_assert(offsetof(HwIoBank0, intr2) == 0x00f8);
static_assert(offsetof(HwIoBank0, intr3) == 0x00fc);
static_assert(offsetof(HwIoBank0, proc0_inte0) == 0x0100);
static_assert(offsetof(HwIoBank0, proc0_inte1) == 0x0104);
static_assert(offsetof(HwIoBank0, proc0_inte2) == 0x0108);
static_assert(offsetof(HwIoBank0, proc0_inte3) == 0x010c);
static_assert(offsetof(HwIoBank0, proc0_intf0) == 0x0110);
static_assert(offsetof(HwIoBank0, proc0_intf1) == 0x0114);
static_assert(offsetof(HwIoBank0, proc0_intf2) == 0x0118);
static_assert(offsetof(HwIoBank0, proc0_intf3) == 0x011c);
static_assert(offsetof(HwIoBank0, proc0_ints0) == 0x0120);
static_assert(offsetof(HwIoBank0, proc0_ints1) == 0x0124);
static_assert(offsetof(HwIoBank0, proc0_ints2) == 0x0128);
static_assert(offsetof(HwIoBank0, proc0_ints3) == 0x012c);
static_assert(offsetof(HwIoBank0, proc1_inte0) == 0x0130);
static_assert(offsetof(HwIoBank0, proc1_inte1) == 0x0134);
static_assert(offsetof(HwIoBank0, proc1_inte2) == 0x0138);
static_assert(offsetof(HwIoBank0, proc1_inte3) == 0x013c);
static_assert(offsetof(HwIoBank0, proc1_intf0) == 0x0140);
static_assert(offsetof(HwIoBank0, proc1_intf1) == 0x0144);
static_assert(offsetof(HwIoBank0, proc1_intf2) == 0x0148);
static_assert(offsetof(HwIoBank0, proc1_intf3) == 0x014c);
static_assert(offsetof(HwIoBank0, proc1_ints0) == 0x0150);
static_assert(offsetof(HwIoBank0, proc1_ints1) == 0x0154);
static_assert(offsetof(HwIoBank0, proc1_ints2) == 0x0158);
static_assert(offsetof(HwIoBank0, proc1_ints3) == 0x015c);
static_assert(offsetof(HwIoBank0, dormant_wake_inte0) == 0x0160);
static_assert(offsetof(HwIoBank0, dormant_wake_inte1) == 0x0164);
static_assert(offsetof(HwIoBank0, dormant_wake_inte2) == 0x0168);
static_assert(offsetof(HwIoBank0, dormant_wake_inte3) == 0x016c);
static_assert(offsetof(HwIoBank0, dormant_wake_intf0) == 0x0170);
static_assert(offsetof(HwIoBank0, dormant_wake_intf1) == 0x0174);
static_assert(offsetof(HwIoBank0, dormant_wake_intf2) == 0x0178);
static_assert(offsetof(HwIoBank0, dormant_wake_intf3) == 0x017c);
static_assert(offsetof(HwIoBank0, dormant_wake_ints0) == 0x0180);
static_assert(offsetof(HwIoBank0, dormant_wake_ints1) == 0x0184);
static_assert(offsetof(HwIoBank0, dormant_wake_ints2) == 0x0188);
static_assert(offsetof(HwIoBank0, dormant_wake_ints3) == 0x018c);

}  // namespace rp2040::regs::svd

#endif
