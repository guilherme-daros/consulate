#include <gtest/gtest.h>

#include <string_view>

#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/hal/Pwm.hpp"

// The bytes are checked against the format here, in full images by tests/scripts/test_binary_info.py.

namespace {

namespace info = rp2040::binary_info;
namespace pico = rp2040::board::pico;

constexpr std::uint32_t pins(std::uint32_t function, std::uint32_t p0, std::uint32_t p1, std::uint32_t p2 = 0u,
                             std::uint32_t p3 = 0u, std::uint32_t p4 = 0u) {
  return 2u | (function << 3u) | (p0 << 7u) | (p1 << 12u) | (p2 << 17u) | (p3 << 22u) | (p4 << 27u);
}

TEST(BinaryInfo, StringsHaveTheirIdAndEndInZero) {
  constexpr auto& entry = info::Name<"Blink">::kEntry;
  EXPECT_EQ(entry.header.type, 6u);
  EXPECT_EQ(entry.header.tag, 0x5052u);
  EXPECT_EQ(entry.id, 0x02031c86u);
  EXPECT_EQ(std::string_view{entry.value}, "Blink");
}

TEST(BinaryInfo, APortListsItsPinsAndRepeatsTheLastOne) {
  EXPECT_EQ(info::Port<pico::Uart0>::kEntry.header.type, 8u);
  EXPECT_EQ(info::Port<pico::Uart0>::kEntry.encoding, pins(2u, 0u, 1u, 1u));
  EXPECT_EQ(info::Port<pico::I2c1>::kEntry.encoding, pins(3u, 6u, 7u, 7u));
  EXPECT_EQ(info::Port<pico::Spi0>::kEntry.encoding, pins(1u, 18u, 19u, 16u, 16u));
  EXPECT_EQ(info::Port<pico::Spi0Slave>::kEntry.encoding, pins(1u, 18u, 19u, 16u, 17u, 17u));
  EXPECT_EQ(info::Port<rp2040::hal::PwmOutput<25>>::kEntry.encoding, pins(4u, 25u, 25u));
}

TEST(BinaryInfo, NamedPinsAreAMask) {
  constexpr auto& entry = info::Pins<"BCLK|LRCLK|DOUT|DIN", pico::I2s0>::kEntry;
  EXPECT_EQ(entry.header.type, 9u);
  EXPECT_EQ(entry.mask, (1u << 2u) | (1u << 3u) | (1u << 20u) | (1u << 21u));
  EXPECT_EQ(std::string_view{entry.label}, "BCLK|LRCLK|DOUT|DIN");
  EXPECT_EQ((info::Pins<"both", pico::LedPin, rp2040::hal::GpioPin<0>>::kEntry.mask), (1u << 25u) | 1u);
}

TEST(BinaryInfo, EntriesAreAddressesInOrder) {
  using Text = info::Description<"text">;
  using Led = info::Pins<"LED", pico::LedPin>;
  static constexpr auto kInfo = info::entries<Text, Led>;
  ASSERT_EQ(kInfo.size(), 2u);
  EXPECT_EQ(kInfo[0], &Text::kEntry.header);
  EXPECT_EQ(kInfo[1], &Led::kEntry.header);
}

}  // namespace
