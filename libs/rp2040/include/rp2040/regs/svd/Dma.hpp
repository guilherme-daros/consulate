#ifndef CONSULATE_RP2040_REGS_SVD_DMA_HPP
#define CONSULATE_RP2040_REGS_SVD_DMA_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: DMA (DMA with separate read and write masters)

namespace rp2040::regs::svd {

enum class DmaCh0CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh0CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh0CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh1CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh1CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh1CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh2CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh2CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh2CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh3CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh3CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh3CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh4CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh4CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh4CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh5CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh5CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh5CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh6CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh6CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh6CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh7CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh7CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh7CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh8CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh8CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh8CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh9CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh9CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh9CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh10CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh10CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh10CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaCh11CtrlTrigDataSize : std::uint32_t {
  SizeByte = 0x0u,
  SizeHalfword = 0x1u,
  SizeWord = 0x2u,
};

enum class DmaCh11CtrlTrigRingSize : std::uint32_t {
  RingNone = 0x0u,
};

enum class DmaCh11CtrlTrigTreqSel : std::uint32_t {
  Pio0Tx0 = 0x0u,
  Pio0Tx1 = 0x1u,
  Pio0Tx2 = 0x2u,
  Pio0Tx3 = 0x3u,
  Pio0Rx0 = 0x4u,
  Pio0Rx1 = 0x5u,
  Pio0Rx2 = 0x6u,
  Pio0Rx3 = 0x7u,
  Pio1Tx0 = 0x8u,
  Pio1Tx1 = 0x9u,
  Pio1Tx2 = 0xau,
  Pio1Tx3 = 0xbu,
  Pio1Rx0 = 0xcu,
  Pio1Rx1 = 0xdu,
  Pio1Rx2 = 0xeu,
  Pio1Rx3 = 0xfu,
  Spi0Tx = 0x10u,
  Spi0Rx = 0x11u,
  Spi1Tx = 0x12u,
  Spi1Rx = 0x13u,
  Uart0Tx = 0x14u,
  Uart0Rx = 0x15u,
  Uart1Tx = 0x16u,
  Uart1Rx = 0x17u,
  PwmWrap0 = 0x18u,
  PwmWrap1 = 0x19u,
  PwmWrap2 = 0x1au,
  PwmWrap3 = 0x1bu,
  PwmWrap4 = 0x1cu,
  PwmWrap5 = 0x1du,
  PwmWrap6 = 0x1eu,
  PwmWrap7 = 0x1fu,
  I2c0Tx = 0x20u,
  I2c0Rx = 0x21u,
  I2c1Tx = 0x22u,
  I2c1Rx = 0x23u,
  Adc = 0x24u,
  XipStream = 0x25u,
  XipSsitx = 0x26u,
  XipSsirx = 0x27u,
  Timer0 = 0x3bu,
  Timer1 = 0x3cu,
  Timer2 = 0x3du,
  Timer3 = 0x3eu,
  Permanent = 0x3fu,
};

enum class DmaSniffCtrlCalc : std::uint32_t {
  Crc32 = 0x0u,
  Crc32r = 0x1u,
  Crc16 = 0x2u,
  Crc16r = 0x3u,
  Even = 0xeu,
  Sum = 0xfu,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct Dma {
  struct Ch0ReadAddr : mmio::Register<Ch0ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch0ReadAddrField = mmio::Field<Ch0ReadAddr, 0, 32>;
  };
  struct Ch0WriteAddr : mmio::Register<Ch0WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch0WriteAddrField = mmio::Field<Ch0WriteAddr, 0, 32>;
  };
  struct Ch0TransCount : mmio::Register<Ch0TransCount, mmio::access::RW, AtomicOps> {
    using Ch0TransCountField = mmio::Field<Ch0TransCount, 0, 32>;
  };
  struct Ch0CtrlTrig : mmio::Register<Ch0CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch0CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch0CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch0CtrlTrig, 2, 2, DmaCh0CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch0CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch0CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch0CtrlTrig, 6, 4, DmaCh0CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch0CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch0CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch0CtrlTrig, 15, 6, DmaCh0CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch0CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch0CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch0CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch0CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch0CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch0CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch0CtrlTrig, 31>;
  };
  struct Ch0Al1Ctrl : mmio::Register<Ch0Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch0Al1CtrlField = mmio::Field<Ch0Al1Ctrl, 0, 32>;
  };
  struct Ch0Al1ReadAddr : mmio::Register<Ch0Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch0Al1ReadAddrField = mmio::Field<Ch0Al1ReadAddr, 0, 32>;
  };
  struct Ch0Al1WriteAddr : mmio::Register<Ch0Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch0Al1WriteAddrField = mmio::Field<Ch0Al1WriteAddr, 0, 32>;
  };
  struct Ch0Al1TransCountTrig : mmio::Register<Ch0Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch0Al1TransCountTrigField = mmio::Field<Ch0Al1TransCountTrig, 0, 32>;
  };
  struct Ch0Al2Ctrl : mmio::Register<Ch0Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch0Al2CtrlField = mmio::Field<Ch0Al2Ctrl, 0, 32>;
  };
  struct Ch0Al2TransCount : mmio::Register<Ch0Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch0Al2TransCountField = mmio::Field<Ch0Al2TransCount, 0, 32>;
  };
  struct Ch0Al2ReadAddr : mmio::Register<Ch0Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch0Al2ReadAddrField = mmio::Field<Ch0Al2ReadAddr, 0, 32>;
  };
  struct Ch0Al2WriteAddrTrig : mmio::Register<Ch0Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch0Al2WriteAddrTrigField = mmio::Field<Ch0Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch0Al3Ctrl : mmio::Register<Ch0Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch0Al3CtrlField = mmio::Field<Ch0Al3Ctrl, 0, 32>;
  };
  struct Ch0Al3WriteAddr : mmio::Register<Ch0Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch0Al3WriteAddrField = mmio::Field<Ch0Al3WriteAddr, 0, 32>;
  };
  struct Ch0Al3TransCount : mmio::Register<Ch0Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch0Al3TransCountField = mmio::Field<Ch0Al3TransCount, 0, 32>;
  };
  struct Ch0Al3ReadAddrTrig : mmio::Register<Ch0Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch0Al3ReadAddrTrigField = mmio::Field<Ch0Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch1ReadAddr : mmio::Register<Ch1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch1ReadAddrField = mmio::Field<Ch1ReadAddr, 0, 32>;
  };
  struct Ch1WriteAddr : mmio::Register<Ch1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch1WriteAddrField = mmio::Field<Ch1WriteAddr, 0, 32>;
  };
  struct Ch1TransCount : mmio::Register<Ch1TransCount, mmio::access::RW, AtomicOps> {
    using Ch1TransCountField = mmio::Field<Ch1TransCount, 0, 32>;
  };
  struct Ch1CtrlTrig : mmio::Register<Ch1CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch1CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch1CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch1CtrlTrig, 2, 2, DmaCh1CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch1CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch1CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch1CtrlTrig, 6, 4, DmaCh1CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch1CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch1CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch1CtrlTrig, 15, 6, DmaCh1CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch1CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch1CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch1CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch1CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch1CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch1CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch1CtrlTrig, 31>;
  };
  struct Ch1Al1Ctrl : mmio::Register<Ch1Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch1Al1CtrlField = mmio::Field<Ch1Al1Ctrl, 0, 32>;
  };
  struct Ch1Al1ReadAddr : mmio::Register<Ch1Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch1Al1ReadAddrField = mmio::Field<Ch1Al1ReadAddr, 0, 32>;
  };
  struct Ch1Al1WriteAddr : mmio::Register<Ch1Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch1Al1WriteAddrField = mmio::Field<Ch1Al1WriteAddr, 0, 32>;
  };
  struct Ch1Al1TransCountTrig : mmio::Register<Ch1Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch1Al1TransCountTrigField = mmio::Field<Ch1Al1TransCountTrig, 0, 32>;
  };
  struct Ch1Al2Ctrl : mmio::Register<Ch1Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch1Al2CtrlField = mmio::Field<Ch1Al2Ctrl, 0, 32>;
  };
  struct Ch1Al2TransCount : mmio::Register<Ch1Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch1Al2TransCountField = mmio::Field<Ch1Al2TransCount, 0, 32>;
  };
  struct Ch1Al2ReadAddr : mmio::Register<Ch1Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch1Al2ReadAddrField = mmio::Field<Ch1Al2ReadAddr, 0, 32>;
  };
  struct Ch1Al2WriteAddrTrig : mmio::Register<Ch1Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch1Al2WriteAddrTrigField = mmio::Field<Ch1Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch1Al3Ctrl : mmio::Register<Ch1Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch1Al3CtrlField = mmio::Field<Ch1Al3Ctrl, 0, 32>;
  };
  struct Ch1Al3WriteAddr : mmio::Register<Ch1Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch1Al3WriteAddrField = mmio::Field<Ch1Al3WriteAddr, 0, 32>;
  };
  struct Ch1Al3TransCount : mmio::Register<Ch1Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch1Al3TransCountField = mmio::Field<Ch1Al3TransCount, 0, 32>;
  };
  struct Ch1Al3ReadAddrTrig : mmio::Register<Ch1Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch1Al3ReadAddrTrigField = mmio::Field<Ch1Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch2ReadAddr : mmio::Register<Ch2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch2ReadAddrField = mmio::Field<Ch2ReadAddr, 0, 32>;
  };
  struct Ch2WriteAddr : mmio::Register<Ch2WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch2WriteAddrField = mmio::Field<Ch2WriteAddr, 0, 32>;
  };
  struct Ch2TransCount : mmio::Register<Ch2TransCount, mmio::access::RW, AtomicOps> {
    using Ch2TransCountField = mmio::Field<Ch2TransCount, 0, 32>;
  };
  struct Ch2CtrlTrig : mmio::Register<Ch2CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch2CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch2CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch2CtrlTrig, 2, 2, DmaCh2CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch2CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch2CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch2CtrlTrig, 6, 4, DmaCh2CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch2CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch2CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch2CtrlTrig, 15, 6, DmaCh2CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch2CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch2CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch2CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch2CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch2CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch2CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch2CtrlTrig, 31>;
  };
  struct Ch2Al1Ctrl : mmio::Register<Ch2Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch2Al1CtrlField = mmio::Field<Ch2Al1Ctrl, 0, 32>;
  };
  struct Ch2Al1ReadAddr : mmio::Register<Ch2Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch2Al1ReadAddrField = mmio::Field<Ch2Al1ReadAddr, 0, 32>;
  };
  struct Ch2Al1WriteAddr : mmio::Register<Ch2Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch2Al1WriteAddrField = mmio::Field<Ch2Al1WriteAddr, 0, 32>;
  };
  struct Ch2Al1TransCountTrig : mmio::Register<Ch2Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch2Al1TransCountTrigField = mmio::Field<Ch2Al1TransCountTrig, 0, 32>;
  };
  struct Ch2Al2Ctrl : mmio::Register<Ch2Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch2Al2CtrlField = mmio::Field<Ch2Al2Ctrl, 0, 32>;
  };
  struct Ch2Al2TransCount : mmio::Register<Ch2Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch2Al2TransCountField = mmio::Field<Ch2Al2TransCount, 0, 32>;
  };
  struct Ch2Al2ReadAddr : mmio::Register<Ch2Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch2Al2ReadAddrField = mmio::Field<Ch2Al2ReadAddr, 0, 32>;
  };
  struct Ch2Al2WriteAddrTrig : mmio::Register<Ch2Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch2Al2WriteAddrTrigField = mmio::Field<Ch2Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch2Al3Ctrl : mmio::Register<Ch2Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch2Al3CtrlField = mmio::Field<Ch2Al3Ctrl, 0, 32>;
  };
  struct Ch2Al3WriteAddr : mmio::Register<Ch2Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch2Al3WriteAddrField = mmio::Field<Ch2Al3WriteAddr, 0, 32>;
  };
  struct Ch2Al3TransCount : mmio::Register<Ch2Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch2Al3TransCountField = mmio::Field<Ch2Al3TransCount, 0, 32>;
  };
  struct Ch2Al3ReadAddrTrig : mmio::Register<Ch2Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch2Al3ReadAddrTrigField = mmio::Field<Ch2Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch3ReadAddr : mmio::Register<Ch3ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch3ReadAddrField = mmio::Field<Ch3ReadAddr, 0, 32>;
  };
  struct Ch3WriteAddr : mmio::Register<Ch3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch3WriteAddrField = mmio::Field<Ch3WriteAddr, 0, 32>;
  };
  struct Ch3TransCount : mmio::Register<Ch3TransCount, mmio::access::RW, AtomicOps> {
    using Ch3TransCountField = mmio::Field<Ch3TransCount, 0, 32>;
  };
  struct Ch3CtrlTrig : mmio::Register<Ch3CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch3CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch3CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch3CtrlTrig, 2, 2, DmaCh3CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch3CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch3CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch3CtrlTrig, 6, 4, DmaCh3CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch3CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch3CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch3CtrlTrig, 15, 6, DmaCh3CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch3CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch3CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch3CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch3CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch3CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch3CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch3CtrlTrig, 31>;
  };
  struct Ch3Al1Ctrl : mmio::Register<Ch3Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch3Al1CtrlField = mmio::Field<Ch3Al1Ctrl, 0, 32>;
  };
  struct Ch3Al1ReadAddr : mmio::Register<Ch3Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch3Al1ReadAddrField = mmio::Field<Ch3Al1ReadAddr, 0, 32>;
  };
  struct Ch3Al1WriteAddr : mmio::Register<Ch3Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch3Al1WriteAddrField = mmio::Field<Ch3Al1WriteAddr, 0, 32>;
  };
  struct Ch3Al1TransCountTrig : mmio::Register<Ch3Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch3Al1TransCountTrigField = mmio::Field<Ch3Al1TransCountTrig, 0, 32>;
  };
  struct Ch3Al2Ctrl : mmio::Register<Ch3Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch3Al2CtrlField = mmio::Field<Ch3Al2Ctrl, 0, 32>;
  };
  struct Ch3Al2TransCount : mmio::Register<Ch3Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch3Al2TransCountField = mmio::Field<Ch3Al2TransCount, 0, 32>;
  };
  struct Ch3Al2ReadAddr : mmio::Register<Ch3Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch3Al2ReadAddrField = mmio::Field<Ch3Al2ReadAddr, 0, 32>;
  };
  struct Ch3Al2WriteAddrTrig : mmio::Register<Ch3Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch3Al2WriteAddrTrigField = mmio::Field<Ch3Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch3Al3Ctrl : mmio::Register<Ch3Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch3Al3CtrlField = mmio::Field<Ch3Al3Ctrl, 0, 32>;
  };
  struct Ch3Al3WriteAddr : mmio::Register<Ch3Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch3Al3WriteAddrField = mmio::Field<Ch3Al3WriteAddr, 0, 32>;
  };
  struct Ch3Al3TransCount : mmio::Register<Ch3Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch3Al3TransCountField = mmio::Field<Ch3Al3TransCount, 0, 32>;
  };
  struct Ch3Al3ReadAddrTrig : mmio::Register<Ch3Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch3Al3ReadAddrTrigField = mmio::Field<Ch3Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch4ReadAddr : mmio::Register<Ch4ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch4ReadAddrField = mmio::Field<Ch4ReadAddr, 0, 32>;
  };
  struct Ch4WriteAddr : mmio::Register<Ch4WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch4WriteAddrField = mmio::Field<Ch4WriteAddr, 0, 32>;
  };
  struct Ch4TransCount : mmio::Register<Ch4TransCount, mmio::access::RW, AtomicOps> {
    using Ch4TransCountField = mmio::Field<Ch4TransCount, 0, 32>;
  };
  struct Ch4CtrlTrig : mmio::Register<Ch4CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch4CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch4CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch4CtrlTrig, 2, 2, DmaCh4CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch4CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch4CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch4CtrlTrig, 6, 4, DmaCh4CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch4CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch4CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch4CtrlTrig, 15, 6, DmaCh4CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch4CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch4CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch4CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch4CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch4CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch4CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch4CtrlTrig, 31>;
  };
  struct Ch4Al1Ctrl : mmio::Register<Ch4Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch4Al1CtrlField = mmio::Field<Ch4Al1Ctrl, 0, 32>;
  };
  struct Ch4Al1ReadAddr : mmio::Register<Ch4Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch4Al1ReadAddrField = mmio::Field<Ch4Al1ReadAddr, 0, 32>;
  };
  struct Ch4Al1WriteAddr : mmio::Register<Ch4Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch4Al1WriteAddrField = mmio::Field<Ch4Al1WriteAddr, 0, 32>;
  };
  struct Ch4Al1TransCountTrig : mmio::Register<Ch4Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch4Al1TransCountTrigField = mmio::Field<Ch4Al1TransCountTrig, 0, 32>;
  };
  struct Ch4Al2Ctrl : mmio::Register<Ch4Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch4Al2CtrlField = mmio::Field<Ch4Al2Ctrl, 0, 32>;
  };
  struct Ch4Al2TransCount : mmio::Register<Ch4Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch4Al2TransCountField = mmio::Field<Ch4Al2TransCount, 0, 32>;
  };
  struct Ch4Al2ReadAddr : mmio::Register<Ch4Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch4Al2ReadAddrField = mmio::Field<Ch4Al2ReadAddr, 0, 32>;
  };
  struct Ch4Al2WriteAddrTrig : mmio::Register<Ch4Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch4Al2WriteAddrTrigField = mmio::Field<Ch4Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch4Al3Ctrl : mmio::Register<Ch4Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch4Al3CtrlField = mmio::Field<Ch4Al3Ctrl, 0, 32>;
  };
  struct Ch4Al3WriteAddr : mmio::Register<Ch4Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch4Al3WriteAddrField = mmio::Field<Ch4Al3WriteAddr, 0, 32>;
  };
  struct Ch4Al3TransCount : mmio::Register<Ch4Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch4Al3TransCountField = mmio::Field<Ch4Al3TransCount, 0, 32>;
  };
  struct Ch4Al3ReadAddrTrig : mmio::Register<Ch4Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch4Al3ReadAddrTrigField = mmio::Field<Ch4Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch5ReadAddr : mmio::Register<Ch5ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch5ReadAddrField = mmio::Field<Ch5ReadAddr, 0, 32>;
  };
  struct Ch5WriteAddr : mmio::Register<Ch5WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch5WriteAddrField = mmio::Field<Ch5WriteAddr, 0, 32>;
  };
  struct Ch5TransCount : mmio::Register<Ch5TransCount, mmio::access::RW, AtomicOps> {
    using Ch5TransCountField = mmio::Field<Ch5TransCount, 0, 32>;
  };
  struct Ch5CtrlTrig : mmio::Register<Ch5CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch5CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch5CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch5CtrlTrig, 2, 2, DmaCh5CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch5CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch5CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch5CtrlTrig, 6, 4, DmaCh5CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch5CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch5CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch5CtrlTrig, 15, 6, DmaCh5CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch5CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch5CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch5CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch5CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch5CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch5CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch5CtrlTrig, 31>;
  };
  struct Ch5Al1Ctrl : mmio::Register<Ch5Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch5Al1CtrlField = mmio::Field<Ch5Al1Ctrl, 0, 32>;
  };
  struct Ch5Al1ReadAddr : mmio::Register<Ch5Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch5Al1ReadAddrField = mmio::Field<Ch5Al1ReadAddr, 0, 32>;
  };
  struct Ch5Al1WriteAddr : mmio::Register<Ch5Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch5Al1WriteAddrField = mmio::Field<Ch5Al1WriteAddr, 0, 32>;
  };
  struct Ch5Al1TransCountTrig : mmio::Register<Ch5Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch5Al1TransCountTrigField = mmio::Field<Ch5Al1TransCountTrig, 0, 32>;
  };
  struct Ch5Al2Ctrl : mmio::Register<Ch5Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch5Al2CtrlField = mmio::Field<Ch5Al2Ctrl, 0, 32>;
  };
  struct Ch5Al2TransCount : mmio::Register<Ch5Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch5Al2TransCountField = mmio::Field<Ch5Al2TransCount, 0, 32>;
  };
  struct Ch5Al2ReadAddr : mmio::Register<Ch5Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch5Al2ReadAddrField = mmio::Field<Ch5Al2ReadAddr, 0, 32>;
  };
  struct Ch5Al2WriteAddrTrig : mmio::Register<Ch5Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch5Al2WriteAddrTrigField = mmio::Field<Ch5Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch5Al3Ctrl : mmio::Register<Ch5Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch5Al3CtrlField = mmio::Field<Ch5Al3Ctrl, 0, 32>;
  };
  struct Ch5Al3WriteAddr : mmio::Register<Ch5Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch5Al3WriteAddrField = mmio::Field<Ch5Al3WriteAddr, 0, 32>;
  };
  struct Ch5Al3TransCount : mmio::Register<Ch5Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch5Al3TransCountField = mmio::Field<Ch5Al3TransCount, 0, 32>;
  };
  struct Ch5Al3ReadAddrTrig : mmio::Register<Ch5Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch5Al3ReadAddrTrigField = mmio::Field<Ch5Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch6ReadAddr : mmio::Register<Ch6ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch6ReadAddrField = mmio::Field<Ch6ReadAddr, 0, 32>;
  };
  struct Ch6WriteAddr : mmio::Register<Ch6WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch6WriteAddrField = mmio::Field<Ch6WriteAddr, 0, 32>;
  };
  struct Ch6TransCount : mmio::Register<Ch6TransCount, mmio::access::RW, AtomicOps> {
    using Ch6TransCountField = mmio::Field<Ch6TransCount, 0, 32>;
  };
  struct Ch6CtrlTrig : mmio::Register<Ch6CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch6CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch6CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch6CtrlTrig, 2, 2, DmaCh6CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch6CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch6CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch6CtrlTrig, 6, 4, DmaCh6CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch6CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch6CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch6CtrlTrig, 15, 6, DmaCh6CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch6CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch6CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch6CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch6CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch6CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch6CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch6CtrlTrig, 31>;
  };
  struct Ch6Al1Ctrl : mmio::Register<Ch6Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch6Al1CtrlField = mmio::Field<Ch6Al1Ctrl, 0, 32>;
  };
  struct Ch6Al1ReadAddr : mmio::Register<Ch6Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch6Al1ReadAddrField = mmio::Field<Ch6Al1ReadAddr, 0, 32>;
  };
  struct Ch6Al1WriteAddr : mmio::Register<Ch6Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch6Al1WriteAddrField = mmio::Field<Ch6Al1WriteAddr, 0, 32>;
  };
  struct Ch6Al1TransCountTrig : mmio::Register<Ch6Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch6Al1TransCountTrigField = mmio::Field<Ch6Al1TransCountTrig, 0, 32>;
  };
  struct Ch6Al2Ctrl : mmio::Register<Ch6Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch6Al2CtrlField = mmio::Field<Ch6Al2Ctrl, 0, 32>;
  };
  struct Ch6Al2TransCount : mmio::Register<Ch6Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch6Al2TransCountField = mmio::Field<Ch6Al2TransCount, 0, 32>;
  };
  struct Ch6Al2ReadAddr : mmio::Register<Ch6Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch6Al2ReadAddrField = mmio::Field<Ch6Al2ReadAddr, 0, 32>;
  };
  struct Ch6Al2WriteAddrTrig : mmio::Register<Ch6Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch6Al2WriteAddrTrigField = mmio::Field<Ch6Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch6Al3Ctrl : mmio::Register<Ch6Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch6Al3CtrlField = mmio::Field<Ch6Al3Ctrl, 0, 32>;
  };
  struct Ch6Al3WriteAddr : mmio::Register<Ch6Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch6Al3WriteAddrField = mmio::Field<Ch6Al3WriteAddr, 0, 32>;
  };
  struct Ch6Al3TransCount : mmio::Register<Ch6Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch6Al3TransCountField = mmio::Field<Ch6Al3TransCount, 0, 32>;
  };
  struct Ch6Al3ReadAddrTrig : mmio::Register<Ch6Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch6Al3ReadAddrTrigField = mmio::Field<Ch6Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch7ReadAddr : mmio::Register<Ch7ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch7ReadAddrField = mmio::Field<Ch7ReadAddr, 0, 32>;
  };
  struct Ch7WriteAddr : mmio::Register<Ch7WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch7WriteAddrField = mmio::Field<Ch7WriteAddr, 0, 32>;
  };
  struct Ch7TransCount : mmio::Register<Ch7TransCount, mmio::access::RW, AtomicOps> {
    using Ch7TransCountField = mmio::Field<Ch7TransCount, 0, 32>;
  };
  struct Ch7CtrlTrig : mmio::Register<Ch7CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch7CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch7CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch7CtrlTrig, 2, 2, DmaCh7CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch7CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch7CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch7CtrlTrig, 6, 4, DmaCh7CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch7CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch7CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch7CtrlTrig, 15, 6, DmaCh7CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch7CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch7CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch7CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch7CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch7CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch7CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch7CtrlTrig, 31>;
  };
  struct Ch7Al1Ctrl : mmio::Register<Ch7Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch7Al1CtrlField = mmio::Field<Ch7Al1Ctrl, 0, 32>;
  };
  struct Ch7Al1ReadAddr : mmio::Register<Ch7Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch7Al1ReadAddrField = mmio::Field<Ch7Al1ReadAddr, 0, 32>;
  };
  struct Ch7Al1WriteAddr : mmio::Register<Ch7Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch7Al1WriteAddrField = mmio::Field<Ch7Al1WriteAddr, 0, 32>;
  };
  struct Ch7Al1TransCountTrig : mmio::Register<Ch7Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch7Al1TransCountTrigField = mmio::Field<Ch7Al1TransCountTrig, 0, 32>;
  };
  struct Ch7Al2Ctrl : mmio::Register<Ch7Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch7Al2CtrlField = mmio::Field<Ch7Al2Ctrl, 0, 32>;
  };
  struct Ch7Al2TransCount : mmio::Register<Ch7Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch7Al2TransCountField = mmio::Field<Ch7Al2TransCount, 0, 32>;
  };
  struct Ch7Al2ReadAddr : mmio::Register<Ch7Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch7Al2ReadAddrField = mmio::Field<Ch7Al2ReadAddr, 0, 32>;
  };
  struct Ch7Al2WriteAddrTrig : mmio::Register<Ch7Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch7Al2WriteAddrTrigField = mmio::Field<Ch7Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch7Al3Ctrl : mmio::Register<Ch7Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch7Al3CtrlField = mmio::Field<Ch7Al3Ctrl, 0, 32>;
  };
  struct Ch7Al3WriteAddr : mmio::Register<Ch7Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch7Al3WriteAddrField = mmio::Field<Ch7Al3WriteAddr, 0, 32>;
  };
  struct Ch7Al3TransCount : mmio::Register<Ch7Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch7Al3TransCountField = mmio::Field<Ch7Al3TransCount, 0, 32>;
  };
  struct Ch7Al3ReadAddrTrig : mmio::Register<Ch7Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch7Al3ReadAddrTrigField = mmio::Field<Ch7Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch8ReadAddr : mmio::Register<Ch8ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch8ReadAddrField = mmio::Field<Ch8ReadAddr, 0, 32>;
  };
  struct Ch8WriteAddr : mmio::Register<Ch8WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch8WriteAddrField = mmio::Field<Ch8WriteAddr, 0, 32>;
  };
  struct Ch8TransCount : mmio::Register<Ch8TransCount, mmio::access::RW, AtomicOps> {
    using Ch8TransCountField = mmio::Field<Ch8TransCount, 0, 32>;
  };
  struct Ch8CtrlTrig : mmio::Register<Ch8CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch8CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch8CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch8CtrlTrig, 2, 2, DmaCh8CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch8CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch8CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch8CtrlTrig, 6, 4, DmaCh8CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch8CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch8CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch8CtrlTrig, 15, 6, DmaCh8CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch8CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch8CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch8CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch8CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch8CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch8CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch8CtrlTrig, 31>;
  };
  struct Ch8Al1Ctrl : mmio::Register<Ch8Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch8Al1CtrlField = mmio::Field<Ch8Al1Ctrl, 0, 32>;
  };
  struct Ch8Al1ReadAddr : mmio::Register<Ch8Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch8Al1ReadAddrField = mmio::Field<Ch8Al1ReadAddr, 0, 32>;
  };
  struct Ch8Al1WriteAddr : mmio::Register<Ch8Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch8Al1WriteAddrField = mmio::Field<Ch8Al1WriteAddr, 0, 32>;
  };
  struct Ch8Al1TransCountTrig : mmio::Register<Ch8Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch8Al1TransCountTrigField = mmio::Field<Ch8Al1TransCountTrig, 0, 32>;
  };
  struct Ch8Al2Ctrl : mmio::Register<Ch8Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch8Al2CtrlField = mmio::Field<Ch8Al2Ctrl, 0, 32>;
  };
  struct Ch8Al2TransCount : mmio::Register<Ch8Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch8Al2TransCountField = mmio::Field<Ch8Al2TransCount, 0, 32>;
  };
  struct Ch8Al2ReadAddr : mmio::Register<Ch8Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch8Al2ReadAddrField = mmio::Field<Ch8Al2ReadAddr, 0, 32>;
  };
  struct Ch8Al2WriteAddrTrig : mmio::Register<Ch8Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch8Al2WriteAddrTrigField = mmio::Field<Ch8Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch8Al3Ctrl : mmio::Register<Ch8Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch8Al3CtrlField = mmio::Field<Ch8Al3Ctrl, 0, 32>;
  };
  struct Ch8Al3WriteAddr : mmio::Register<Ch8Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch8Al3WriteAddrField = mmio::Field<Ch8Al3WriteAddr, 0, 32>;
  };
  struct Ch8Al3TransCount : mmio::Register<Ch8Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch8Al3TransCountField = mmio::Field<Ch8Al3TransCount, 0, 32>;
  };
  struct Ch8Al3ReadAddrTrig : mmio::Register<Ch8Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch8Al3ReadAddrTrigField = mmio::Field<Ch8Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch9ReadAddr : mmio::Register<Ch9ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch9ReadAddrField = mmio::Field<Ch9ReadAddr, 0, 32>;
  };
  struct Ch9WriteAddr : mmio::Register<Ch9WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch9WriteAddrField = mmio::Field<Ch9WriteAddr, 0, 32>;
  };
  struct Ch9TransCount : mmio::Register<Ch9TransCount, mmio::access::RW, AtomicOps> {
    using Ch9TransCountField = mmio::Field<Ch9TransCount, 0, 32>;
  };
  struct Ch9CtrlTrig : mmio::Register<Ch9CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch9CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch9CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch9CtrlTrig, 2, 2, DmaCh9CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch9CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch9CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch9CtrlTrig, 6, 4, DmaCh9CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch9CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch9CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch9CtrlTrig, 15, 6, DmaCh9CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch9CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch9CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch9CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch9CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch9CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch9CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch9CtrlTrig, 31>;
  };
  struct Ch9Al1Ctrl : mmio::Register<Ch9Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch9Al1CtrlField = mmio::Field<Ch9Al1Ctrl, 0, 32>;
  };
  struct Ch9Al1ReadAddr : mmio::Register<Ch9Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch9Al1ReadAddrField = mmio::Field<Ch9Al1ReadAddr, 0, 32>;
  };
  struct Ch9Al1WriteAddr : mmio::Register<Ch9Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch9Al1WriteAddrField = mmio::Field<Ch9Al1WriteAddr, 0, 32>;
  };
  struct Ch9Al1TransCountTrig : mmio::Register<Ch9Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch9Al1TransCountTrigField = mmio::Field<Ch9Al1TransCountTrig, 0, 32>;
  };
  struct Ch9Al2Ctrl : mmio::Register<Ch9Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch9Al2CtrlField = mmio::Field<Ch9Al2Ctrl, 0, 32>;
  };
  struct Ch9Al2TransCount : mmio::Register<Ch9Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch9Al2TransCountField = mmio::Field<Ch9Al2TransCount, 0, 32>;
  };
  struct Ch9Al2ReadAddr : mmio::Register<Ch9Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch9Al2ReadAddrField = mmio::Field<Ch9Al2ReadAddr, 0, 32>;
  };
  struct Ch9Al2WriteAddrTrig : mmio::Register<Ch9Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch9Al2WriteAddrTrigField = mmio::Field<Ch9Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch9Al3Ctrl : mmio::Register<Ch9Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch9Al3CtrlField = mmio::Field<Ch9Al3Ctrl, 0, 32>;
  };
  struct Ch9Al3WriteAddr : mmio::Register<Ch9Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch9Al3WriteAddrField = mmio::Field<Ch9Al3WriteAddr, 0, 32>;
  };
  struct Ch9Al3TransCount : mmio::Register<Ch9Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch9Al3TransCountField = mmio::Field<Ch9Al3TransCount, 0, 32>;
  };
  struct Ch9Al3ReadAddrTrig : mmio::Register<Ch9Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch9Al3ReadAddrTrigField = mmio::Field<Ch9Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch10ReadAddr : mmio::Register<Ch10ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch10ReadAddrField = mmio::Field<Ch10ReadAddr, 0, 32>;
  };
  struct Ch10WriteAddr : mmio::Register<Ch10WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch10WriteAddrField = mmio::Field<Ch10WriteAddr, 0, 32>;
  };
  struct Ch10TransCount : mmio::Register<Ch10TransCount, mmio::access::RW, AtomicOps> {
    using Ch10TransCountField = mmio::Field<Ch10TransCount, 0, 32>;
  };
  struct Ch10CtrlTrig : mmio::Register<Ch10CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch10CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch10CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch10CtrlTrig, 2, 2, DmaCh10CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch10CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch10CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch10CtrlTrig, 6, 4, DmaCh10CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch10CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch10CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch10CtrlTrig, 15, 6, DmaCh10CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch10CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch10CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch10CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch10CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch10CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch10CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch10CtrlTrig, 31>;
  };
  struct Ch10Al1Ctrl : mmio::Register<Ch10Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch10Al1CtrlField = mmio::Field<Ch10Al1Ctrl, 0, 32>;
  };
  struct Ch10Al1ReadAddr : mmio::Register<Ch10Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch10Al1ReadAddrField = mmio::Field<Ch10Al1ReadAddr, 0, 32>;
  };
  struct Ch10Al1WriteAddr : mmio::Register<Ch10Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch10Al1WriteAddrField = mmio::Field<Ch10Al1WriteAddr, 0, 32>;
  };
  struct Ch10Al1TransCountTrig : mmio::Register<Ch10Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch10Al1TransCountTrigField = mmio::Field<Ch10Al1TransCountTrig, 0, 32>;
  };
  struct Ch10Al2Ctrl : mmio::Register<Ch10Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch10Al2CtrlField = mmio::Field<Ch10Al2Ctrl, 0, 32>;
  };
  struct Ch10Al2TransCount : mmio::Register<Ch10Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch10Al2TransCountField = mmio::Field<Ch10Al2TransCount, 0, 32>;
  };
  struct Ch10Al2ReadAddr : mmio::Register<Ch10Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch10Al2ReadAddrField = mmio::Field<Ch10Al2ReadAddr, 0, 32>;
  };
  struct Ch10Al2WriteAddrTrig : mmio::Register<Ch10Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch10Al2WriteAddrTrigField = mmio::Field<Ch10Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch10Al3Ctrl : mmio::Register<Ch10Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch10Al3CtrlField = mmio::Field<Ch10Al3Ctrl, 0, 32>;
  };
  struct Ch10Al3WriteAddr : mmio::Register<Ch10Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch10Al3WriteAddrField = mmio::Field<Ch10Al3WriteAddr, 0, 32>;
  };
  struct Ch10Al3TransCount : mmio::Register<Ch10Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch10Al3TransCountField = mmio::Field<Ch10Al3TransCount, 0, 32>;
  };
  struct Ch10Al3ReadAddrTrig : mmio::Register<Ch10Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch10Al3ReadAddrTrigField = mmio::Field<Ch10Al3ReadAddrTrig, 0, 32>;
  };
  struct Ch11ReadAddr : mmio::Register<Ch11ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch11ReadAddrField = mmio::Field<Ch11ReadAddr, 0, 32>;
  };
  struct Ch11WriteAddr : mmio::Register<Ch11WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch11WriteAddrField = mmio::Field<Ch11WriteAddr, 0, 32>;
  };
  struct Ch11TransCount : mmio::Register<Ch11TransCount, mmio::access::RW, AtomicOps> {
    using Ch11TransCountField = mmio::Field<Ch11TransCount, 0, 32>;
  };
  struct Ch11CtrlTrig : mmio::Register<Ch11CtrlTrig, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<Ch11CtrlTrig, 0>;
    using HighPriority = mmio::FlagField<Ch11CtrlTrig, 1>;
    using DataSize = mmio::EnumField<Ch11CtrlTrig, 2, 2, DmaCh11CtrlTrigDataSize>;
    using IncrRead = mmio::FlagField<Ch11CtrlTrig, 4>;
    using IncrWrite = mmio::FlagField<Ch11CtrlTrig, 5>;
    using RingSize = mmio::EnumField<Ch11CtrlTrig, 6, 4, DmaCh11CtrlTrigRingSize>;
    using RingSel = mmio::FlagField<Ch11CtrlTrig, 10>;
    using ChainTo = mmio::Field<Ch11CtrlTrig, 11, 4>;
    using TreqSel = mmio::EnumField<Ch11CtrlTrig, 15, 6, DmaCh11CtrlTrigTreqSel>;
    using IrqQuiet = mmio::FlagField<Ch11CtrlTrig, 21>;
    using Bswap = mmio::FlagField<Ch11CtrlTrig, 22>;
    using SniffEn = mmio::FlagField<Ch11CtrlTrig, 23>;
    using Busy = mmio::FlagField<Ch11CtrlTrig, 24>;
    using WriteError = mmio::FlagField<Ch11CtrlTrig, 29>;
    using ReadError = mmio::FlagField<Ch11CtrlTrig, 30>;
    using AhbError = mmio::FlagField<Ch11CtrlTrig, 31>;
  };
  struct Ch11Al1Ctrl : mmio::Register<Ch11Al1Ctrl, mmio::access::RW, AtomicOps> {
    using Ch11Al1CtrlField = mmio::Field<Ch11Al1Ctrl, 0, 32>;
  };
  struct Ch11Al1ReadAddr : mmio::Register<Ch11Al1ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch11Al1ReadAddrField = mmio::Field<Ch11Al1ReadAddr, 0, 32>;
  };
  struct Ch11Al1WriteAddr : mmio::Register<Ch11Al1WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch11Al1WriteAddrField = mmio::Field<Ch11Al1WriteAddr, 0, 32>;
  };
  struct Ch11Al1TransCountTrig : mmio::Register<Ch11Al1TransCountTrig, mmio::access::RW, AtomicOps> {
    using Ch11Al1TransCountTrigField = mmio::Field<Ch11Al1TransCountTrig, 0, 32>;
  };
  struct Ch11Al2Ctrl : mmio::Register<Ch11Al2Ctrl, mmio::access::RW, AtomicOps> {
    using Ch11Al2CtrlField = mmio::Field<Ch11Al2Ctrl, 0, 32>;
  };
  struct Ch11Al2TransCount : mmio::Register<Ch11Al2TransCount, mmio::access::RW, AtomicOps> {
    using Ch11Al2TransCountField = mmio::Field<Ch11Al2TransCount, 0, 32>;
  };
  struct Ch11Al2ReadAddr : mmio::Register<Ch11Al2ReadAddr, mmio::access::RW, AtomicOps> {
    using Ch11Al2ReadAddrField = mmio::Field<Ch11Al2ReadAddr, 0, 32>;
  };
  struct Ch11Al2WriteAddrTrig : mmio::Register<Ch11Al2WriteAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch11Al2WriteAddrTrigField = mmio::Field<Ch11Al2WriteAddrTrig, 0, 32>;
  };
  struct Ch11Al3Ctrl : mmio::Register<Ch11Al3Ctrl, mmio::access::RW, AtomicOps> {
    using Ch11Al3CtrlField = mmio::Field<Ch11Al3Ctrl, 0, 32>;
  };
  struct Ch11Al3WriteAddr : mmio::Register<Ch11Al3WriteAddr, mmio::access::RW, AtomicOps> {
    using Ch11Al3WriteAddrField = mmio::Field<Ch11Al3WriteAddr, 0, 32>;
  };
  struct Ch11Al3TransCount : mmio::Register<Ch11Al3TransCount, mmio::access::RW, AtomicOps> {
    using Ch11Al3TransCountField = mmio::Field<Ch11Al3TransCount, 0, 32>;
  };
  struct Ch11Al3ReadAddrTrig : mmio::Register<Ch11Al3ReadAddrTrig, mmio::access::RW, AtomicOps> {
    using Ch11Al3ReadAddrTrigField = mmio::Field<Ch11Al3ReadAddrTrig, 0, 32>;
  };
  struct Intr : mmio::Register<Intr, mmio::access::RW1C, AtomicOps> {
    using IntrField = mmio::Field<Intr, 0, 16>;
  };
  struct Inte0 : mmio::Register<Inte0, mmio::access::RW, AtomicOps> {
    using Inte0Field = mmio::Field<Inte0, 0, 16>;
  };
  struct Intf0 : mmio::Register<Intf0, mmio::access::RW, AtomicOps> {
    using Intf0Field = mmio::Field<Intf0, 0, 16>;
  };
  struct Ints0 : mmio::Register<Ints0, mmio::access::RW1C, AtomicOps> {
    using Ints0Field = mmio::Field<Ints0, 0, 16>;
  };
  struct Inte1 : mmio::Register<Inte1, mmio::access::RW, AtomicOps> {
    using Inte1Field = mmio::Field<Inte1, 0, 16>;
  };
  struct Intf1 : mmio::Register<Intf1, mmio::access::RW, AtomicOps> {
    using Intf1Field = mmio::Field<Intf1, 0, 16>;
  };
  struct Ints1 : mmio::Register<Ints1, mmio::access::RW1C, AtomicOps> {
    using Ints1Field = mmio::Field<Ints1, 0, 16>;
  };
  struct Timer0 : mmio::Register<Timer0, mmio::access::RW, AtomicOps> {
    using Y = mmio::Field<Timer0, 0, 16>;
    using X = mmio::Field<Timer0, 16, 16>;
  };
  struct Timer1 : mmio::Register<Timer1, mmio::access::RW, AtomicOps> {
    using Y = mmio::Field<Timer1, 0, 16>;
    using X = mmio::Field<Timer1, 16, 16>;
  };
  struct Timer2 : mmio::Register<Timer2, mmio::access::RW, AtomicOps> {
    using Y = mmio::Field<Timer2, 0, 16>;
    using X = mmio::Field<Timer2, 16, 16>;
  };
  struct Timer3 : mmio::Register<Timer3, mmio::access::RW, AtomicOps> {
    using Y = mmio::Field<Timer3, 0, 16>;
    using X = mmio::Field<Timer3, 16, 16>;
  };
  struct MultiChanTrigger : mmio::Register<MultiChanTrigger, mmio::access::RW1C, AtomicOps> {
    using MultiChanTriggerField = mmio::Field<MultiChanTrigger, 0, 16>;
  };
  struct SniffCtrl : mmio::Register<SniffCtrl, mmio::access::RW, AtomicOps> {
    using En = mmio::FlagField<SniffCtrl, 0>;
    using Dmach = mmio::Field<SniffCtrl, 1, 4>;
    using Calc = mmio::EnumField<SniffCtrl, 5, 4, DmaSniffCtrlCalc>;
    using Bswap = mmio::FlagField<SniffCtrl, 9>;
    using OutRev = mmio::FlagField<SniffCtrl, 10>;
    using OutInv = mmio::FlagField<SniffCtrl, 11>;
  };
  struct SniffData : mmio::Register<SniffData, mmio::access::RW, AtomicOps> {
    using SniffDataField = mmio::Field<SniffData, 0, 32>;
  };
  struct FifoLevels : mmio::Register<FifoLevels, mmio::access::RO, AtomicOps> {
    using TdfLvl = mmio::Field<FifoLevels, 0, 8>;
    using WafLvl = mmio::Field<FifoLevels, 8, 8>;
    using RafLvl = mmio::Field<FifoLevels, 16, 8>;
  };
  struct ChanAbort : mmio::Register<ChanAbort, mmio::access::RW1C, AtomicOps> {
    using ChanAbortField = mmio::Field<ChanAbort, 0, 16>;
  };
  struct NChannels : mmio::Register<NChannels, mmio::access::RO, AtomicOps> {
    using NChannelsField = mmio::Field<NChannels, 0, 5>;
  };
  struct Ch0DbgCtdreq : mmio::Register<Ch0DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch0DbgCtdreqField = mmio::Field<Ch0DbgCtdreq, 0, 6>;
  };
  struct Ch0DbgTcr : mmio::Register<Ch0DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch0DbgTcrField = mmio::Field<Ch0DbgTcr, 0, 32>;
  };
  struct Ch1DbgCtdreq : mmio::Register<Ch1DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch1DbgCtdreqField = mmio::Field<Ch1DbgCtdreq, 0, 6>;
  };
  struct Ch1DbgTcr : mmio::Register<Ch1DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch1DbgTcrField = mmio::Field<Ch1DbgTcr, 0, 32>;
  };
  struct Ch2DbgCtdreq : mmio::Register<Ch2DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch2DbgCtdreqField = mmio::Field<Ch2DbgCtdreq, 0, 6>;
  };
  struct Ch2DbgTcr : mmio::Register<Ch2DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch2DbgTcrField = mmio::Field<Ch2DbgTcr, 0, 32>;
  };
  struct Ch3DbgCtdreq : mmio::Register<Ch3DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch3DbgCtdreqField = mmio::Field<Ch3DbgCtdreq, 0, 6>;
  };
  struct Ch3DbgTcr : mmio::Register<Ch3DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch3DbgTcrField = mmio::Field<Ch3DbgTcr, 0, 32>;
  };
  struct Ch4DbgCtdreq : mmio::Register<Ch4DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch4DbgCtdreqField = mmio::Field<Ch4DbgCtdreq, 0, 6>;
  };
  struct Ch4DbgTcr : mmio::Register<Ch4DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch4DbgTcrField = mmio::Field<Ch4DbgTcr, 0, 32>;
  };
  struct Ch5DbgCtdreq : mmio::Register<Ch5DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch5DbgCtdreqField = mmio::Field<Ch5DbgCtdreq, 0, 6>;
  };
  struct Ch5DbgTcr : mmio::Register<Ch5DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch5DbgTcrField = mmio::Field<Ch5DbgTcr, 0, 32>;
  };
  struct Ch6DbgCtdreq : mmio::Register<Ch6DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch6DbgCtdreqField = mmio::Field<Ch6DbgCtdreq, 0, 6>;
  };
  struct Ch6DbgTcr : mmio::Register<Ch6DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch6DbgTcrField = mmio::Field<Ch6DbgTcr, 0, 32>;
  };
  struct Ch7DbgCtdreq : mmio::Register<Ch7DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch7DbgCtdreqField = mmio::Field<Ch7DbgCtdreq, 0, 6>;
  };
  struct Ch7DbgTcr : mmio::Register<Ch7DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch7DbgTcrField = mmio::Field<Ch7DbgTcr, 0, 32>;
  };
  struct Ch8DbgCtdreq : mmio::Register<Ch8DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch8DbgCtdreqField = mmio::Field<Ch8DbgCtdreq, 0, 6>;
  };
  struct Ch8DbgTcr : mmio::Register<Ch8DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch8DbgTcrField = mmio::Field<Ch8DbgTcr, 0, 32>;
  };
  struct Ch9DbgCtdreq : mmio::Register<Ch9DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch9DbgCtdreqField = mmio::Field<Ch9DbgCtdreq, 0, 6>;
  };
  struct Ch9DbgTcr : mmio::Register<Ch9DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch9DbgTcrField = mmio::Field<Ch9DbgTcr, 0, 32>;
  };
  struct Ch10DbgCtdreq : mmio::Register<Ch10DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch10DbgCtdreqField = mmio::Field<Ch10DbgCtdreq, 0, 6>;
  };
  struct Ch10DbgTcr : mmio::Register<Ch10DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch10DbgTcrField = mmio::Field<Ch10DbgTcr, 0, 32>;
  };
  struct Ch11DbgCtdreq : mmio::Register<Ch11DbgCtdreq, mmio::access::RW1C, AtomicOps> {
    using Ch11DbgCtdreqField = mmio::Field<Ch11DbgCtdreq, 0, 6>;
  };
  struct Ch11DbgTcr : mmio::Register<Ch11DbgTcr, mmio::access::RO, AtomicOps> {
    using Ch11DbgTcrField = mmio::Field<Ch11DbgTcr, 0, 32>;
  };

  Ch0ReadAddr ch0_read_addr;  // 0x0000
  Ch0WriteAddr ch0_write_addr;  // 0x0004
  Ch0TransCount ch0_trans_count;  // 0x0008
  Ch0CtrlTrig ch0_ctrl_trig;  // 0x000c
  Ch0Al1Ctrl ch0_al1_ctrl;  // 0x0010
  Ch0Al1ReadAddr ch0_al1_read_addr;  // 0x0014
  Ch0Al1WriteAddr ch0_al1_write_addr;  // 0x0018
  Ch0Al1TransCountTrig ch0_al1_trans_count_trig;  // 0x001c
  Ch0Al2Ctrl ch0_al2_ctrl;  // 0x0020
  Ch0Al2TransCount ch0_al2_trans_count;  // 0x0024
  Ch0Al2ReadAddr ch0_al2_read_addr;  // 0x0028
  Ch0Al2WriteAddrTrig ch0_al2_write_addr_trig;  // 0x002c
  Ch0Al3Ctrl ch0_al3_ctrl;  // 0x0030
  Ch0Al3WriteAddr ch0_al3_write_addr;  // 0x0034
  Ch0Al3TransCount ch0_al3_trans_count;  // 0x0038
  Ch0Al3ReadAddrTrig ch0_al3_read_addr_trig;  // 0x003c
  Ch1ReadAddr ch1_read_addr;  // 0x0040
  Ch1WriteAddr ch1_write_addr;  // 0x0044
  Ch1TransCount ch1_trans_count;  // 0x0048
  Ch1CtrlTrig ch1_ctrl_trig;  // 0x004c
  Ch1Al1Ctrl ch1_al1_ctrl;  // 0x0050
  Ch1Al1ReadAddr ch1_al1_read_addr;  // 0x0054
  Ch1Al1WriteAddr ch1_al1_write_addr;  // 0x0058
  Ch1Al1TransCountTrig ch1_al1_trans_count_trig;  // 0x005c
  Ch1Al2Ctrl ch1_al2_ctrl;  // 0x0060
  Ch1Al2TransCount ch1_al2_trans_count;  // 0x0064
  Ch1Al2ReadAddr ch1_al2_read_addr;  // 0x0068
  Ch1Al2WriteAddrTrig ch1_al2_write_addr_trig;  // 0x006c
  Ch1Al3Ctrl ch1_al3_ctrl;  // 0x0070
  Ch1Al3WriteAddr ch1_al3_write_addr;  // 0x0074
  Ch1Al3TransCount ch1_al3_trans_count;  // 0x0078
  Ch1Al3ReadAddrTrig ch1_al3_read_addr_trig;  // 0x007c
  Ch2ReadAddr ch2_read_addr;  // 0x0080
  Ch2WriteAddr ch2_write_addr;  // 0x0084
  Ch2TransCount ch2_trans_count;  // 0x0088
  Ch2CtrlTrig ch2_ctrl_trig;  // 0x008c
  Ch2Al1Ctrl ch2_al1_ctrl;  // 0x0090
  Ch2Al1ReadAddr ch2_al1_read_addr;  // 0x0094
  Ch2Al1WriteAddr ch2_al1_write_addr;  // 0x0098
  Ch2Al1TransCountTrig ch2_al1_trans_count_trig;  // 0x009c
  Ch2Al2Ctrl ch2_al2_ctrl;  // 0x00a0
  Ch2Al2TransCount ch2_al2_trans_count;  // 0x00a4
  Ch2Al2ReadAddr ch2_al2_read_addr;  // 0x00a8
  Ch2Al2WriteAddrTrig ch2_al2_write_addr_trig;  // 0x00ac
  Ch2Al3Ctrl ch2_al3_ctrl;  // 0x00b0
  Ch2Al3WriteAddr ch2_al3_write_addr;  // 0x00b4
  Ch2Al3TransCount ch2_al3_trans_count;  // 0x00b8
  Ch2Al3ReadAddrTrig ch2_al3_read_addr_trig;  // 0x00bc
  Ch3ReadAddr ch3_read_addr;  // 0x00c0
  Ch3WriteAddr ch3_write_addr;  // 0x00c4
  Ch3TransCount ch3_trans_count;  // 0x00c8
  Ch3CtrlTrig ch3_ctrl_trig;  // 0x00cc
  Ch3Al1Ctrl ch3_al1_ctrl;  // 0x00d0
  Ch3Al1ReadAddr ch3_al1_read_addr;  // 0x00d4
  Ch3Al1WriteAddr ch3_al1_write_addr;  // 0x00d8
  Ch3Al1TransCountTrig ch3_al1_trans_count_trig;  // 0x00dc
  Ch3Al2Ctrl ch3_al2_ctrl;  // 0x00e0
  Ch3Al2TransCount ch3_al2_trans_count;  // 0x00e4
  Ch3Al2ReadAddr ch3_al2_read_addr;  // 0x00e8
  Ch3Al2WriteAddrTrig ch3_al2_write_addr_trig;  // 0x00ec
  Ch3Al3Ctrl ch3_al3_ctrl;  // 0x00f0
  Ch3Al3WriteAddr ch3_al3_write_addr;  // 0x00f4
  Ch3Al3TransCount ch3_al3_trans_count;  // 0x00f8
  Ch3Al3ReadAddrTrig ch3_al3_read_addr_trig;  // 0x00fc
  Ch4ReadAddr ch4_read_addr;  // 0x0100
  Ch4WriteAddr ch4_write_addr;  // 0x0104
  Ch4TransCount ch4_trans_count;  // 0x0108
  Ch4CtrlTrig ch4_ctrl_trig;  // 0x010c
  Ch4Al1Ctrl ch4_al1_ctrl;  // 0x0110
  Ch4Al1ReadAddr ch4_al1_read_addr;  // 0x0114
  Ch4Al1WriteAddr ch4_al1_write_addr;  // 0x0118
  Ch4Al1TransCountTrig ch4_al1_trans_count_trig;  // 0x011c
  Ch4Al2Ctrl ch4_al2_ctrl;  // 0x0120
  Ch4Al2TransCount ch4_al2_trans_count;  // 0x0124
  Ch4Al2ReadAddr ch4_al2_read_addr;  // 0x0128
  Ch4Al2WriteAddrTrig ch4_al2_write_addr_trig;  // 0x012c
  Ch4Al3Ctrl ch4_al3_ctrl;  // 0x0130
  Ch4Al3WriteAddr ch4_al3_write_addr;  // 0x0134
  Ch4Al3TransCount ch4_al3_trans_count;  // 0x0138
  Ch4Al3ReadAddrTrig ch4_al3_read_addr_trig;  // 0x013c
  Ch5ReadAddr ch5_read_addr;  // 0x0140
  Ch5WriteAddr ch5_write_addr;  // 0x0144
  Ch5TransCount ch5_trans_count;  // 0x0148
  Ch5CtrlTrig ch5_ctrl_trig;  // 0x014c
  Ch5Al1Ctrl ch5_al1_ctrl;  // 0x0150
  Ch5Al1ReadAddr ch5_al1_read_addr;  // 0x0154
  Ch5Al1WriteAddr ch5_al1_write_addr;  // 0x0158
  Ch5Al1TransCountTrig ch5_al1_trans_count_trig;  // 0x015c
  Ch5Al2Ctrl ch5_al2_ctrl;  // 0x0160
  Ch5Al2TransCount ch5_al2_trans_count;  // 0x0164
  Ch5Al2ReadAddr ch5_al2_read_addr;  // 0x0168
  Ch5Al2WriteAddrTrig ch5_al2_write_addr_trig;  // 0x016c
  Ch5Al3Ctrl ch5_al3_ctrl;  // 0x0170
  Ch5Al3WriteAddr ch5_al3_write_addr;  // 0x0174
  Ch5Al3TransCount ch5_al3_trans_count;  // 0x0178
  Ch5Al3ReadAddrTrig ch5_al3_read_addr_trig;  // 0x017c
  Ch6ReadAddr ch6_read_addr;  // 0x0180
  Ch6WriteAddr ch6_write_addr;  // 0x0184
  Ch6TransCount ch6_trans_count;  // 0x0188
  Ch6CtrlTrig ch6_ctrl_trig;  // 0x018c
  Ch6Al1Ctrl ch6_al1_ctrl;  // 0x0190
  Ch6Al1ReadAddr ch6_al1_read_addr;  // 0x0194
  Ch6Al1WriteAddr ch6_al1_write_addr;  // 0x0198
  Ch6Al1TransCountTrig ch6_al1_trans_count_trig;  // 0x019c
  Ch6Al2Ctrl ch6_al2_ctrl;  // 0x01a0
  Ch6Al2TransCount ch6_al2_trans_count;  // 0x01a4
  Ch6Al2ReadAddr ch6_al2_read_addr;  // 0x01a8
  Ch6Al2WriteAddrTrig ch6_al2_write_addr_trig;  // 0x01ac
  Ch6Al3Ctrl ch6_al3_ctrl;  // 0x01b0
  Ch6Al3WriteAddr ch6_al3_write_addr;  // 0x01b4
  Ch6Al3TransCount ch6_al3_trans_count;  // 0x01b8
  Ch6Al3ReadAddrTrig ch6_al3_read_addr_trig;  // 0x01bc
  Ch7ReadAddr ch7_read_addr;  // 0x01c0
  Ch7WriteAddr ch7_write_addr;  // 0x01c4
  Ch7TransCount ch7_trans_count;  // 0x01c8
  Ch7CtrlTrig ch7_ctrl_trig;  // 0x01cc
  Ch7Al1Ctrl ch7_al1_ctrl;  // 0x01d0
  Ch7Al1ReadAddr ch7_al1_read_addr;  // 0x01d4
  Ch7Al1WriteAddr ch7_al1_write_addr;  // 0x01d8
  Ch7Al1TransCountTrig ch7_al1_trans_count_trig;  // 0x01dc
  Ch7Al2Ctrl ch7_al2_ctrl;  // 0x01e0
  Ch7Al2TransCount ch7_al2_trans_count;  // 0x01e4
  Ch7Al2ReadAddr ch7_al2_read_addr;  // 0x01e8
  Ch7Al2WriteAddrTrig ch7_al2_write_addr_trig;  // 0x01ec
  Ch7Al3Ctrl ch7_al3_ctrl;  // 0x01f0
  Ch7Al3WriteAddr ch7_al3_write_addr;  // 0x01f4
  Ch7Al3TransCount ch7_al3_trans_count;  // 0x01f8
  Ch7Al3ReadAddrTrig ch7_al3_read_addr_trig;  // 0x01fc
  Ch8ReadAddr ch8_read_addr;  // 0x0200
  Ch8WriteAddr ch8_write_addr;  // 0x0204
  Ch8TransCount ch8_trans_count;  // 0x0208
  Ch8CtrlTrig ch8_ctrl_trig;  // 0x020c
  Ch8Al1Ctrl ch8_al1_ctrl;  // 0x0210
  Ch8Al1ReadAddr ch8_al1_read_addr;  // 0x0214
  Ch8Al1WriteAddr ch8_al1_write_addr;  // 0x0218
  Ch8Al1TransCountTrig ch8_al1_trans_count_trig;  // 0x021c
  Ch8Al2Ctrl ch8_al2_ctrl;  // 0x0220
  Ch8Al2TransCount ch8_al2_trans_count;  // 0x0224
  Ch8Al2ReadAddr ch8_al2_read_addr;  // 0x0228
  Ch8Al2WriteAddrTrig ch8_al2_write_addr_trig;  // 0x022c
  Ch8Al3Ctrl ch8_al3_ctrl;  // 0x0230
  Ch8Al3WriteAddr ch8_al3_write_addr;  // 0x0234
  Ch8Al3TransCount ch8_al3_trans_count;  // 0x0238
  Ch8Al3ReadAddrTrig ch8_al3_read_addr_trig;  // 0x023c
  Ch9ReadAddr ch9_read_addr;  // 0x0240
  Ch9WriteAddr ch9_write_addr;  // 0x0244
  Ch9TransCount ch9_trans_count;  // 0x0248
  Ch9CtrlTrig ch9_ctrl_trig;  // 0x024c
  Ch9Al1Ctrl ch9_al1_ctrl;  // 0x0250
  Ch9Al1ReadAddr ch9_al1_read_addr;  // 0x0254
  Ch9Al1WriteAddr ch9_al1_write_addr;  // 0x0258
  Ch9Al1TransCountTrig ch9_al1_trans_count_trig;  // 0x025c
  Ch9Al2Ctrl ch9_al2_ctrl;  // 0x0260
  Ch9Al2TransCount ch9_al2_trans_count;  // 0x0264
  Ch9Al2ReadAddr ch9_al2_read_addr;  // 0x0268
  Ch9Al2WriteAddrTrig ch9_al2_write_addr_trig;  // 0x026c
  Ch9Al3Ctrl ch9_al3_ctrl;  // 0x0270
  Ch9Al3WriteAddr ch9_al3_write_addr;  // 0x0274
  Ch9Al3TransCount ch9_al3_trans_count;  // 0x0278
  Ch9Al3ReadAddrTrig ch9_al3_read_addr_trig;  // 0x027c
  Ch10ReadAddr ch10_read_addr;  // 0x0280
  Ch10WriteAddr ch10_write_addr;  // 0x0284
  Ch10TransCount ch10_trans_count;  // 0x0288
  Ch10CtrlTrig ch10_ctrl_trig;  // 0x028c
  Ch10Al1Ctrl ch10_al1_ctrl;  // 0x0290
  Ch10Al1ReadAddr ch10_al1_read_addr;  // 0x0294
  Ch10Al1WriteAddr ch10_al1_write_addr;  // 0x0298
  Ch10Al1TransCountTrig ch10_al1_trans_count_trig;  // 0x029c
  Ch10Al2Ctrl ch10_al2_ctrl;  // 0x02a0
  Ch10Al2TransCount ch10_al2_trans_count;  // 0x02a4
  Ch10Al2ReadAddr ch10_al2_read_addr;  // 0x02a8
  Ch10Al2WriteAddrTrig ch10_al2_write_addr_trig;  // 0x02ac
  Ch10Al3Ctrl ch10_al3_ctrl;  // 0x02b0
  Ch10Al3WriteAddr ch10_al3_write_addr;  // 0x02b4
  Ch10Al3TransCount ch10_al3_trans_count;  // 0x02b8
  Ch10Al3ReadAddrTrig ch10_al3_read_addr_trig;  // 0x02bc
  Ch11ReadAddr ch11_read_addr;  // 0x02c0
  Ch11WriteAddr ch11_write_addr;  // 0x02c4
  Ch11TransCount ch11_trans_count;  // 0x02c8
  Ch11CtrlTrig ch11_ctrl_trig;  // 0x02cc
  Ch11Al1Ctrl ch11_al1_ctrl;  // 0x02d0
  Ch11Al1ReadAddr ch11_al1_read_addr;  // 0x02d4
  Ch11Al1WriteAddr ch11_al1_write_addr;  // 0x02d8
  Ch11Al1TransCountTrig ch11_al1_trans_count_trig;  // 0x02dc
  Ch11Al2Ctrl ch11_al2_ctrl;  // 0x02e0
  Ch11Al2TransCount ch11_al2_trans_count;  // 0x02e4
  Ch11Al2ReadAddr ch11_al2_read_addr;  // 0x02e8
  Ch11Al2WriteAddrTrig ch11_al2_write_addr_trig;  // 0x02ec
  Ch11Al3Ctrl ch11_al3_ctrl;  // 0x02f0
  Ch11Al3WriteAddr ch11_al3_write_addr;  // 0x02f4
  Ch11Al3TransCount ch11_al3_trans_count;  // 0x02f8
  Ch11Al3ReadAddrTrig ch11_al3_read_addr_trig;  // 0x02fc
  std::uint32_t _pad0[64];
  Intr intr;  // 0x0400
  Inte0 inte0;  // 0x0404
  Intf0 intf0;  // 0x0408
  Ints0 ints0;  // 0x040c
  std::uint32_t _pad1;
  Inte1 inte1;  // 0x0414
  Intf1 intf1;  // 0x0418
  Ints1 ints1;  // 0x041c
  Timer0 timer0;  // 0x0420
  Timer1 timer1;  // 0x0424
  Timer2 timer2;  // 0x0428
  Timer3 timer3;  // 0x042c
  MultiChanTrigger multi_chan_trigger;  // 0x0430
  SniffCtrl sniff_ctrl;  // 0x0434
  SniffData sniff_data;  // 0x0438
  std::uint32_t _pad2;
  FifoLevels fifo_levels;  // 0x0440
  ChanAbort chan_abort;  // 0x0444
  NChannels n_channels;  // 0x0448
  std::uint32_t _pad3[237];
  Ch0DbgCtdreq ch0_dbg_ctdreq;  // 0x0800
  Ch0DbgTcr ch0_dbg_tcr;  // 0x0804
  std::uint32_t _pad4[14];
  Ch1DbgCtdreq ch1_dbg_ctdreq;  // 0x0840
  Ch1DbgTcr ch1_dbg_tcr;  // 0x0844
  std::uint32_t _pad5[14];
  Ch2DbgCtdreq ch2_dbg_ctdreq;  // 0x0880
  Ch2DbgTcr ch2_dbg_tcr;  // 0x0884
  std::uint32_t _pad6[14];
  Ch3DbgCtdreq ch3_dbg_ctdreq;  // 0x08c0
  Ch3DbgTcr ch3_dbg_tcr;  // 0x08c4
  std::uint32_t _pad7[14];
  Ch4DbgCtdreq ch4_dbg_ctdreq;  // 0x0900
  Ch4DbgTcr ch4_dbg_tcr;  // 0x0904
  std::uint32_t _pad8[14];
  Ch5DbgCtdreq ch5_dbg_ctdreq;  // 0x0940
  Ch5DbgTcr ch5_dbg_tcr;  // 0x0944
  std::uint32_t _pad9[14];
  Ch6DbgCtdreq ch6_dbg_ctdreq;  // 0x0980
  Ch6DbgTcr ch6_dbg_tcr;  // 0x0984
  std::uint32_t _pad10[14];
  Ch7DbgCtdreq ch7_dbg_ctdreq;  // 0x09c0
  Ch7DbgTcr ch7_dbg_tcr;  // 0x09c4
  std::uint32_t _pad11[14];
  Ch8DbgCtdreq ch8_dbg_ctdreq;  // 0x0a00
  Ch8DbgTcr ch8_dbg_tcr;  // 0x0a04
  std::uint32_t _pad12[14];
  Ch9DbgCtdreq ch9_dbg_ctdreq;  // 0x0a40
  Ch9DbgTcr ch9_dbg_tcr;  // 0x0a44
  std::uint32_t _pad13[14];
  Ch10DbgCtdreq ch10_dbg_ctdreq;  // 0x0a80
  Ch10DbgTcr ch10_dbg_tcr;  // 0x0a84
  std::uint32_t _pad14[14];
  Ch11DbgCtdreq ch11_dbg_ctdreq;  // 0x0ac0
  Ch11DbgTcr ch11_dbg_tcr;  // 0x0ac4
};

inline constexpr std::uintptr_t kDmaBase = 0x50000000u;
inline Dma<mmio::Rp2040AtomicOps>& dma() noexcept {
  return addr::mmio_at<Dma<mmio::Rp2040AtomicOps>, kDmaBase>();
}

using HwDma = Dma<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwDma>);
static_assert(sizeof(HwDma) == 0x0ac8);
static_assert(offsetof(HwDma, ch0_read_addr) == 0x0000);
static_assert(offsetof(HwDma, ch0_write_addr) == 0x0004);
static_assert(offsetof(HwDma, ch0_trans_count) == 0x0008);
static_assert(offsetof(HwDma, ch0_ctrl_trig) == 0x000c);
static_assert(offsetof(HwDma, ch0_al1_ctrl) == 0x0010);
static_assert(offsetof(HwDma, ch0_al1_read_addr) == 0x0014);
static_assert(offsetof(HwDma, ch0_al1_write_addr) == 0x0018);
static_assert(offsetof(HwDma, ch0_al1_trans_count_trig) == 0x001c);
static_assert(offsetof(HwDma, ch0_al2_ctrl) == 0x0020);
static_assert(offsetof(HwDma, ch0_al2_trans_count) == 0x0024);
static_assert(offsetof(HwDma, ch0_al2_read_addr) == 0x0028);
static_assert(offsetof(HwDma, ch0_al2_write_addr_trig) == 0x002c);
static_assert(offsetof(HwDma, ch0_al3_ctrl) == 0x0030);
static_assert(offsetof(HwDma, ch0_al3_write_addr) == 0x0034);
static_assert(offsetof(HwDma, ch0_al3_trans_count) == 0x0038);
static_assert(offsetof(HwDma, ch0_al3_read_addr_trig) == 0x003c);
static_assert(offsetof(HwDma, ch1_read_addr) == 0x0040);
static_assert(offsetof(HwDma, ch1_write_addr) == 0x0044);
static_assert(offsetof(HwDma, ch1_trans_count) == 0x0048);
static_assert(offsetof(HwDma, ch1_ctrl_trig) == 0x004c);
static_assert(offsetof(HwDma, ch1_al1_ctrl) == 0x0050);
static_assert(offsetof(HwDma, ch1_al1_read_addr) == 0x0054);
static_assert(offsetof(HwDma, ch1_al1_write_addr) == 0x0058);
static_assert(offsetof(HwDma, ch1_al1_trans_count_trig) == 0x005c);
static_assert(offsetof(HwDma, ch1_al2_ctrl) == 0x0060);
static_assert(offsetof(HwDma, ch1_al2_trans_count) == 0x0064);
static_assert(offsetof(HwDma, ch1_al2_read_addr) == 0x0068);
static_assert(offsetof(HwDma, ch1_al2_write_addr_trig) == 0x006c);
static_assert(offsetof(HwDma, ch1_al3_ctrl) == 0x0070);
static_assert(offsetof(HwDma, ch1_al3_write_addr) == 0x0074);
static_assert(offsetof(HwDma, ch1_al3_trans_count) == 0x0078);
static_assert(offsetof(HwDma, ch1_al3_read_addr_trig) == 0x007c);
static_assert(offsetof(HwDma, ch2_read_addr) == 0x0080);
static_assert(offsetof(HwDma, ch2_write_addr) == 0x0084);
static_assert(offsetof(HwDma, ch2_trans_count) == 0x0088);
static_assert(offsetof(HwDma, ch2_ctrl_trig) == 0x008c);
static_assert(offsetof(HwDma, ch2_al1_ctrl) == 0x0090);
static_assert(offsetof(HwDma, ch2_al1_read_addr) == 0x0094);
static_assert(offsetof(HwDma, ch2_al1_write_addr) == 0x0098);
static_assert(offsetof(HwDma, ch2_al1_trans_count_trig) == 0x009c);
static_assert(offsetof(HwDma, ch2_al2_ctrl) == 0x00a0);
static_assert(offsetof(HwDma, ch2_al2_trans_count) == 0x00a4);
static_assert(offsetof(HwDma, ch2_al2_read_addr) == 0x00a8);
static_assert(offsetof(HwDma, ch2_al2_write_addr_trig) == 0x00ac);
static_assert(offsetof(HwDma, ch2_al3_ctrl) == 0x00b0);
static_assert(offsetof(HwDma, ch2_al3_write_addr) == 0x00b4);
static_assert(offsetof(HwDma, ch2_al3_trans_count) == 0x00b8);
static_assert(offsetof(HwDma, ch2_al3_read_addr_trig) == 0x00bc);
static_assert(offsetof(HwDma, ch3_read_addr) == 0x00c0);
static_assert(offsetof(HwDma, ch3_write_addr) == 0x00c4);
static_assert(offsetof(HwDma, ch3_trans_count) == 0x00c8);
static_assert(offsetof(HwDma, ch3_ctrl_trig) == 0x00cc);
static_assert(offsetof(HwDma, ch3_al1_ctrl) == 0x00d0);
static_assert(offsetof(HwDma, ch3_al1_read_addr) == 0x00d4);
static_assert(offsetof(HwDma, ch3_al1_write_addr) == 0x00d8);
static_assert(offsetof(HwDma, ch3_al1_trans_count_trig) == 0x00dc);
static_assert(offsetof(HwDma, ch3_al2_ctrl) == 0x00e0);
static_assert(offsetof(HwDma, ch3_al2_trans_count) == 0x00e4);
static_assert(offsetof(HwDma, ch3_al2_read_addr) == 0x00e8);
static_assert(offsetof(HwDma, ch3_al2_write_addr_trig) == 0x00ec);
static_assert(offsetof(HwDma, ch3_al3_ctrl) == 0x00f0);
static_assert(offsetof(HwDma, ch3_al3_write_addr) == 0x00f4);
static_assert(offsetof(HwDma, ch3_al3_trans_count) == 0x00f8);
static_assert(offsetof(HwDma, ch3_al3_read_addr_trig) == 0x00fc);
static_assert(offsetof(HwDma, ch4_read_addr) == 0x0100);
static_assert(offsetof(HwDma, ch4_write_addr) == 0x0104);
static_assert(offsetof(HwDma, ch4_trans_count) == 0x0108);
static_assert(offsetof(HwDma, ch4_ctrl_trig) == 0x010c);
static_assert(offsetof(HwDma, ch4_al1_ctrl) == 0x0110);
static_assert(offsetof(HwDma, ch4_al1_read_addr) == 0x0114);
static_assert(offsetof(HwDma, ch4_al1_write_addr) == 0x0118);
static_assert(offsetof(HwDma, ch4_al1_trans_count_trig) == 0x011c);
static_assert(offsetof(HwDma, ch4_al2_ctrl) == 0x0120);
static_assert(offsetof(HwDma, ch4_al2_trans_count) == 0x0124);
static_assert(offsetof(HwDma, ch4_al2_read_addr) == 0x0128);
static_assert(offsetof(HwDma, ch4_al2_write_addr_trig) == 0x012c);
static_assert(offsetof(HwDma, ch4_al3_ctrl) == 0x0130);
static_assert(offsetof(HwDma, ch4_al3_write_addr) == 0x0134);
static_assert(offsetof(HwDma, ch4_al3_trans_count) == 0x0138);
static_assert(offsetof(HwDma, ch4_al3_read_addr_trig) == 0x013c);
static_assert(offsetof(HwDma, ch5_read_addr) == 0x0140);
static_assert(offsetof(HwDma, ch5_write_addr) == 0x0144);
static_assert(offsetof(HwDma, ch5_trans_count) == 0x0148);
static_assert(offsetof(HwDma, ch5_ctrl_trig) == 0x014c);
static_assert(offsetof(HwDma, ch5_al1_ctrl) == 0x0150);
static_assert(offsetof(HwDma, ch5_al1_read_addr) == 0x0154);
static_assert(offsetof(HwDma, ch5_al1_write_addr) == 0x0158);
static_assert(offsetof(HwDma, ch5_al1_trans_count_trig) == 0x015c);
static_assert(offsetof(HwDma, ch5_al2_ctrl) == 0x0160);
static_assert(offsetof(HwDma, ch5_al2_trans_count) == 0x0164);
static_assert(offsetof(HwDma, ch5_al2_read_addr) == 0x0168);
static_assert(offsetof(HwDma, ch5_al2_write_addr_trig) == 0x016c);
static_assert(offsetof(HwDma, ch5_al3_ctrl) == 0x0170);
static_assert(offsetof(HwDma, ch5_al3_write_addr) == 0x0174);
static_assert(offsetof(HwDma, ch5_al3_trans_count) == 0x0178);
static_assert(offsetof(HwDma, ch5_al3_read_addr_trig) == 0x017c);
static_assert(offsetof(HwDma, ch6_read_addr) == 0x0180);
static_assert(offsetof(HwDma, ch6_write_addr) == 0x0184);
static_assert(offsetof(HwDma, ch6_trans_count) == 0x0188);
static_assert(offsetof(HwDma, ch6_ctrl_trig) == 0x018c);
static_assert(offsetof(HwDma, ch6_al1_ctrl) == 0x0190);
static_assert(offsetof(HwDma, ch6_al1_read_addr) == 0x0194);
static_assert(offsetof(HwDma, ch6_al1_write_addr) == 0x0198);
static_assert(offsetof(HwDma, ch6_al1_trans_count_trig) == 0x019c);
static_assert(offsetof(HwDma, ch6_al2_ctrl) == 0x01a0);
static_assert(offsetof(HwDma, ch6_al2_trans_count) == 0x01a4);
static_assert(offsetof(HwDma, ch6_al2_read_addr) == 0x01a8);
static_assert(offsetof(HwDma, ch6_al2_write_addr_trig) == 0x01ac);
static_assert(offsetof(HwDma, ch6_al3_ctrl) == 0x01b0);
static_assert(offsetof(HwDma, ch6_al3_write_addr) == 0x01b4);
static_assert(offsetof(HwDma, ch6_al3_trans_count) == 0x01b8);
static_assert(offsetof(HwDma, ch6_al3_read_addr_trig) == 0x01bc);
static_assert(offsetof(HwDma, ch7_read_addr) == 0x01c0);
static_assert(offsetof(HwDma, ch7_write_addr) == 0x01c4);
static_assert(offsetof(HwDma, ch7_trans_count) == 0x01c8);
static_assert(offsetof(HwDma, ch7_ctrl_trig) == 0x01cc);
static_assert(offsetof(HwDma, ch7_al1_ctrl) == 0x01d0);
static_assert(offsetof(HwDma, ch7_al1_read_addr) == 0x01d4);
static_assert(offsetof(HwDma, ch7_al1_write_addr) == 0x01d8);
static_assert(offsetof(HwDma, ch7_al1_trans_count_trig) == 0x01dc);
static_assert(offsetof(HwDma, ch7_al2_ctrl) == 0x01e0);
static_assert(offsetof(HwDma, ch7_al2_trans_count) == 0x01e4);
static_assert(offsetof(HwDma, ch7_al2_read_addr) == 0x01e8);
static_assert(offsetof(HwDma, ch7_al2_write_addr_trig) == 0x01ec);
static_assert(offsetof(HwDma, ch7_al3_ctrl) == 0x01f0);
static_assert(offsetof(HwDma, ch7_al3_write_addr) == 0x01f4);
static_assert(offsetof(HwDma, ch7_al3_trans_count) == 0x01f8);
static_assert(offsetof(HwDma, ch7_al3_read_addr_trig) == 0x01fc);
static_assert(offsetof(HwDma, ch8_read_addr) == 0x0200);
static_assert(offsetof(HwDma, ch8_write_addr) == 0x0204);
static_assert(offsetof(HwDma, ch8_trans_count) == 0x0208);
static_assert(offsetof(HwDma, ch8_ctrl_trig) == 0x020c);
static_assert(offsetof(HwDma, ch8_al1_ctrl) == 0x0210);
static_assert(offsetof(HwDma, ch8_al1_read_addr) == 0x0214);
static_assert(offsetof(HwDma, ch8_al1_write_addr) == 0x0218);
static_assert(offsetof(HwDma, ch8_al1_trans_count_trig) == 0x021c);
static_assert(offsetof(HwDma, ch8_al2_ctrl) == 0x0220);
static_assert(offsetof(HwDma, ch8_al2_trans_count) == 0x0224);
static_assert(offsetof(HwDma, ch8_al2_read_addr) == 0x0228);
static_assert(offsetof(HwDma, ch8_al2_write_addr_trig) == 0x022c);
static_assert(offsetof(HwDma, ch8_al3_ctrl) == 0x0230);
static_assert(offsetof(HwDma, ch8_al3_write_addr) == 0x0234);
static_assert(offsetof(HwDma, ch8_al3_trans_count) == 0x0238);
static_assert(offsetof(HwDma, ch8_al3_read_addr_trig) == 0x023c);
static_assert(offsetof(HwDma, ch9_read_addr) == 0x0240);
static_assert(offsetof(HwDma, ch9_write_addr) == 0x0244);
static_assert(offsetof(HwDma, ch9_trans_count) == 0x0248);
static_assert(offsetof(HwDma, ch9_ctrl_trig) == 0x024c);
static_assert(offsetof(HwDma, ch9_al1_ctrl) == 0x0250);
static_assert(offsetof(HwDma, ch9_al1_read_addr) == 0x0254);
static_assert(offsetof(HwDma, ch9_al1_write_addr) == 0x0258);
static_assert(offsetof(HwDma, ch9_al1_trans_count_trig) == 0x025c);
static_assert(offsetof(HwDma, ch9_al2_ctrl) == 0x0260);
static_assert(offsetof(HwDma, ch9_al2_trans_count) == 0x0264);
static_assert(offsetof(HwDma, ch9_al2_read_addr) == 0x0268);
static_assert(offsetof(HwDma, ch9_al2_write_addr_trig) == 0x026c);
static_assert(offsetof(HwDma, ch9_al3_ctrl) == 0x0270);
static_assert(offsetof(HwDma, ch9_al3_write_addr) == 0x0274);
static_assert(offsetof(HwDma, ch9_al3_trans_count) == 0x0278);
static_assert(offsetof(HwDma, ch9_al3_read_addr_trig) == 0x027c);
static_assert(offsetof(HwDma, ch10_read_addr) == 0x0280);
static_assert(offsetof(HwDma, ch10_write_addr) == 0x0284);
static_assert(offsetof(HwDma, ch10_trans_count) == 0x0288);
static_assert(offsetof(HwDma, ch10_ctrl_trig) == 0x028c);
static_assert(offsetof(HwDma, ch10_al1_ctrl) == 0x0290);
static_assert(offsetof(HwDma, ch10_al1_read_addr) == 0x0294);
static_assert(offsetof(HwDma, ch10_al1_write_addr) == 0x0298);
static_assert(offsetof(HwDma, ch10_al1_trans_count_trig) == 0x029c);
static_assert(offsetof(HwDma, ch10_al2_ctrl) == 0x02a0);
static_assert(offsetof(HwDma, ch10_al2_trans_count) == 0x02a4);
static_assert(offsetof(HwDma, ch10_al2_read_addr) == 0x02a8);
static_assert(offsetof(HwDma, ch10_al2_write_addr_trig) == 0x02ac);
static_assert(offsetof(HwDma, ch10_al3_ctrl) == 0x02b0);
static_assert(offsetof(HwDma, ch10_al3_write_addr) == 0x02b4);
static_assert(offsetof(HwDma, ch10_al3_trans_count) == 0x02b8);
static_assert(offsetof(HwDma, ch10_al3_read_addr_trig) == 0x02bc);
static_assert(offsetof(HwDma, ch11_read_addr) == 0x02c0);
static_assert(offsetof(HwDma, ch11_write_addr) == 0x02c4);
static_assert(offsetof(HwDma, ch11_trans_count) == 0x02c8);
static_assert(offsetof(HwDma, ch11_ctrl_trig) == 0x02cc);
static_assert(offsetof(HwDma, ch11_al1_ctrl) == 0x02d0);
static_assert(offsetof(HwDma, ch11_al1_read_addr) == 0x02d4);
static_assert(offsetof(HwDma, ch11_al1_write_addr) == 0x02d8);
static_assert(offsetof(HwDma, ch11_al1_trans_count_trig) == 0x02dc);
static_assert(offsetof(HwDma, ch11_al2_ctrl) == 0x02e0);
static_assert(offsetof(HwDma, ch11_al2_trans_count) == 0x02e4);
static_assert(offsetof(HwDma, ch11_al2_read_addr) == 0x02e8);
static_assert(offsetof(HwDma, ch11_al2_write_addr_trig) == 0x02ec);
static_assert(offsetof(HwDma, ch11_al3_ctrl) == 0x02f0);
static_assert(offsetof(HwDma, ch11_al3_write_addr) == 0x02f4);
static_assert(offsetof(HwDma, ch11_al3_trans_count) == 0x02f8);
static_assert(offsetof(HwDma, ch11_al3_read_addr_trig) == 0x02fc);
static_assert(offsetof(HwDma, intr) == 0x0400);
static_assert(offsetof(HwDma, inte0) == 0x0404);
static_assert(offsetof(HwDma, intf0) == 0x0408);
static_assert(offsetof(HwDma, ints0) == 0x040c);
static_assert(offsetof(HwDma, inte1) == 0x0414);
static_assert(offsetof(HwDma, intf1) == 0x0418);
static_assert(offsetof(HwDma, ints1) == 0x041c);
static_assert(offsetof(HwDma, timer0) == 0x0420);
static_assert(offsetof(HwDma, timer1) == 0x0424);
static_assert(offsetof(HwDma, timer2) == 0x0428);
static_assert(offsetof(HwDma, timer3) == 0x042c);
static_assert(offsetof(HwDma, multi_chan_trigger) == 0x0430);
static_assert(offsetof(HwDma, sniff_ctrl) == 0x0434);
static_assert(offsetof(HwDma, sniff_data) == 0x0438);
static_assert(offsetof(HwDma, fifo_levels) == 0x0440);
static_assert(offsetof(HwDma, chan_abort) == 0x0444);
static_assert(offsetof(HwDma, n_channels) == 0x0448);
static_assert(offsetof(HwDma, ch0_dbg_ctdreq) == 0x0800);
static_assert(offsetof(HwDma, ch0_dbg_tcr) == 0x0804);
static_assert(offsetof(HwDma, ch1_dbg_ctdreq) == 0x0840);
static_assert(offsetof(HwDma, ch1_dbg_tcr) == 0x0844);
static_assert(offsetof(HwDma, ch2_dbg_ctdreq) == 0x0880);
static_assert(offsetof(HwDma, ch2_dbg_tcr) == 0x0884);
static_assert(offsetof(HwDma, ch3_dbg_ctdreq) == 0x08c0);
static_assert(offsetof(HwDma, ch3_dbg_tcr) == 0x08c4);
static_assert(offsetof(HwDma, ch4_dbg_ctdreq) == 0x0900);
static_assert(offsetof(HwDma, ch4_dbg_tcr) == 0x0904);
static_assert(offsetof(HwDma, ch5_dbg_ctdreq) == 0x0940);
static_assert(offsetof(HwDma, ch5_dbg_tcr) == 0x0944);
static_assert(offsetof(HwDma, ch6_dbg_ctdreq) == 0x0980);
static_assert(offsetof(HwDma, ch6_dbg_tcr) == 0x0984);
static_assert(offsetof(HwDma, ch7_dbg_ctdreq) == 0x09c0);
static_assert(offsetof(HwDma, ch7_dbg_tcr) == 0x09c4);
static_assert(offsetof(HwDma, ch8_dbg_ctdreq) == 0x0a00);
static_assert(offsetof(HwDma, ch8_dbg_tcr) == 0x0a04);
static_assert(offsetof(HwDma, ch9_dbg_ctdreq) == 0x0a40);
static_assert(offsetof(HwDma, ch9_dbg_tcr) == 0x0a44);
static_assert(offsetof(HwDma, ch10_dbg_ctdreq) == 0x0a80);
static_assert(offsetof(HwDma, ch10_dbg_tcr) == 0x0a84);
static_assert(offsetof(HwDma, ch11_dbg_ctdreq) == 0x0ac0);
static_assert(offsetof(HwDma, ch11_dbg_tcr) == 0x0ac4);

}  // namespace rp2040::regs::svd

#endif
