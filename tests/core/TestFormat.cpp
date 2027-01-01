#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include "consulate/io/Format.hpp"

using namespace consulate;

namespace {

template <typename... Args>
std::string fmt(consulate::io::FormatString<Args...> format_str, const Args&... args) {
  std::string out;
  consulate::io::print(
      [&](std::string_view sv) {
        out.append(sv);
      },
      format_str, args...);
  return out;
}

struct Point {
  std::int32_t x;
  std::int32_t y;
};

struct SerialLikeSink {
  static constexpr std::string_view kLineEnding = "\r\n";
  std::string out;
  void write_all(std::string_view sv) { out.append(sv); }
};

struct UartLikeSink {
  static constexpr std::string_view kLineEnding = "\r\n";
  std::string out;
  void puts(std::string_view sv) { out.append(sv); }
};

}  // namespace

template <>
struct consulate::io::Formatter<Point> {
  static constexpr bool validate(const consulate::io::FormatSpec& spec) noexcept {
    return !spec.has_precision && !spec.alt_form && !spec.zero_pad && (spec.type == '\0' || spec.type == 's');
  }

  static void format(const Point& p, const consulate::io::FormatSpec&, consulate::io::OutputStream out) noexcept {
    consulate::io::print(
        [&](std::string_view sv) noexcept {
          out.write(sv);
        },
        "({}, {})", p.x, p.y);
  }
};

TEST(FormatTest, LiteralsAndEscapedBraces) {
  EXPECT_EQ(fmt(""), "");
  EXPECT_EQ(fmt("hello world"), "hello world");
  EXPECT_EQ(fmt("{{escaped}}"), "{escaped}");
  EXPECT_EQ(fmt("a={{}}, b={}", 42), "a={}, b=42");
  EXPECT_EQ(fmt("{{{{{}}}}}", 7), "{{7}}");
}

TEST(FormatTest, SignedAndUnsignedIntegers) {
  EXPECT_EQ(fmt("{}", 0), "0");
  EXPECT_EQ(fmt("{}", 42), "42");
  EXPECT_EQ(fmt("{}", -42), "-42");
  EXPECT_EQ(fmt("{}", std::uint8_t{255u}), "255");
  EXPECT_EQ(fmt("{}", std::int16_t{-32768}), "-32768");
  EXPECT_EQ(fmt("{}", std::numeric_limits<std::int32_t>::min()), "-2147483648");
  EXPECT_EQ(fmt("{}", std::numeric_limits<std::uint32_t>::max()), "4294967295");
  EXPECT_EQ(fmt("{}", std::numeric_limits<std::int64_t>::min()), "-9223372036854775808");
  EXPECT_EQ(fmt("{}", std::numeric_limits<std::uint64_t>::max()), "18446744073709551615");
}

TEST(FormatTest, IntegerBasesAndAlternateForm) {
  EXPECT_EQ(fmt("{:d}", 255), "255");
  EXPECT_EQ(fmt("{:x}", 0x2au), "2a");
  EXPECT_EQ(fmt("{:X}", 0x2au), "2A");
  EXPECT_EQ(fmt("{:#x}", 0x2au), "0x2a");
  EXPECT_EQ(fmt("{:#X}", 0x2au), "0X2A");
  EXPECT_EQ(fmt("{:#x}", 0u), "0x0");
  EXPECT_EQ(fmt("{:b}", 0b10110u), "10110");
  EXPECT_EQ(fmt("{:#b}", 0b10110u), "0b10110");
  EXPECT_EQ(fmt("{:#B}", 0b10110u), "0B10110");
  EXPECT_EQ(fmt("{:o}", 0755u), "755");
  EXPECT_EQ(fmt("{:#o}", 0755u), "0755");
  EXPECT_EQ(fmt("{:#o}", 0u), "0");
  EXPECT_EQ(fmt("{:c}", 65), "A");
}

TEST(FormatTest, SignsZeroPaddingAndAlignment) {
  EXPECT_EQ(fmt("{:+d}", 5), "+5");
  EXPECT_EQ(fmt("{:+d}", -5), "-5");
  EXPECT_EQ(fmt("{: d}", 5), " 5");
  EXPECT_EQ(fmt("{:04}", 5), "0005");
  EXPECT_EQ(fmt("{:04}", -5), "-005");
  EXPECT_EQ(fmt("{:+05d}", 5), "+0005");
  EXPECT_EQ(fmt("{:#010x}", 0x2au), "0x0000002a");
  EXPECT_EQ(fmt("{:#06x}", 0u), "0x0000");
  EXPECT_EQ(fmt("{:<6}", 42), "42    ");
  EXPECT_EQ(fmt("{:>6}", 42), "    42");
  EXPECT_EQ(fmt("{:^6}", 42), "  42  ");
  EXPECT_EQ(fmt("{:*^7}", 42), "**42***");
  EXPECT_EQ(fmt("{:0>5}", 42), "00042");
}

TEST(FormatTest, BoolCharStringsAndPointers) {
  EXPECT_EQ(fmt("{} {}", true, false), "true false");
  EXPECT_EQ(fmt("{:d} {:x} {:b}", true, false, true), "1 0 1");
  EXPECT_EQ(fmt("{:>6}", true), "  true");

  EXPECT_EQ(fmt("{} {:c} {:d} {:#04x}", 'A', 'z', 'A', 'A'), "A z 65 0x41");

  const char* null_str = nullptr;
  EXPECT_EQ(fmt("{}", "consulate"), "consulate");
  EXPECT_EQ(fmt("{}", std::string_view("rp2040")), "rp2040");
  EXPECT_EQ(fmt("{}", null_str), "(null)");
  EXPECT_EQ(fmt("{:.4}", "consulate"), "cons");
  EXPECT_EQ(fmt("{:>8.4}", "consulate"), "    cons");
  EXPECT_EQ(fmt("{:_<6}", "hi"), "hi____");

  EXPECT_EQ(fmt("{}", nullptr), "0x0");
  const void* ptr = reinterpret_cast<const void*>(std::uintptr_t{0x20001234u});
  EXPECT_EQ(fmt("{}", ptr), "0x20001234");
  EXPECT_EQ(fmt("{:p}", ptr), "0x20001234");
}

TEST(FormatTest, FixedPointIntegers) {
  EXPECT_EQ(fmt("{}", consulate::io::Fixed<1>{245}), "24.5");
  EXPECT_EQ(fmt("{}", consulate::io::Fixed<1>{-5}), "-0.5");
  EXPECT_EQ(fmt("{}", consulate::io::Fixed<2>{-305}), "-3.05");
  EXPECT_EQ(fmt("{}", consulate::io::Fixed<3>{5}), "0.005");
  EXPECT_EQ(fmt("{:+}", consulate::io::Fixed<1>{123}), "+12.3");
  EXPECT_EQ(fmt("{:06}", consulate::io::Fixed<1>{45}), "0004.5");
  EXPECT_EQ(fmt("{:.0f}", consulate::io::Fixed<1>{245}), "25");
  EXPECT_EQ(fmt("{:.0f}", consulate::io::Fixed<1>{244}), "24");
  EXPECT_EQ(fmt("{:.2f}", consulate::io::Fixed<1>{245}), "24.50");
  EXPECT_EQ(fmt("{:.1f}", consulate::io::Fixed<2>{199}), "2.0");
}

TEST(FormatTest, FloatingPoint) {
  EXPECT_EQ(fmt("{:.2f}", 3.14159), "3.14");
  EXPECT_EQ(fmt("{:.2f}", 1.999), "2.00");
  EXPECT_EQ(fmt("{:.0f}", 2.6), "3");
  EXPECT_EQ(fmt("{:.1f}", -0.0), "-0.0");
  EXPECT_EQ(fmt("{:+.2f}", 2.5f), "+2.50");
  EXPECT_EQ(fmt("{:08.2f}", 3.5), "00003.50");
  EXPECT_EQ(fmt("{}", 1.5), "1.500000");
  EXPECT_EQ(fmt("{}", std::numeric_limits<double>::infinity()), "inf");
  EXPECT_EQ(fmt("{}", -std::numeric_limits<double>::infinity()), "-inf");
  EXPECT_EQ(fmt("{}", std::numeric_limits<double>::quiet_NaN()), "nan");
}

TEST(FormatTest, ExplicitPositionalIndexing) {
  EXPECT_EQ(fmt("{1} before {0}", "second", "first"), "first before second");
  EXPECT_EQ(fmt("{0} = {0:#x} = {0:#010b}", 42u), "42 = 0x2a = 0b00101010");
}

TEST(FormatTest, CustomFormatterSpecialization) {
  const Point p{.x = -12, .y = 34};
  EXPECT_EQ(fmt("pos={}", p), "pos=(-12, 34)");
}

TEST(FormatTest, BufferSinkAndFormatTo) {
  consulate::io::BufferSink<16> buf;
  consulate::io::println(buf, "val={}", 123);
  EXPECT_EQ(buf.view(), "val=123\n");
  EXPECT_FALSE(buf.truncated());

  buf.clear();
  consulate::io::print(buf, "0123456789abcdefXYZ");
  EXPECT_EQ(buf.view(), "0123456789abcdef");
  EXPECT_TRUE(buf.truncated());
  EXPECT_EQ(buf.size(), 16u);
  EXPECT_EQ(buf.total_written(), 19u);

  std::array<char, 10> raw{};
  const std::string_view slice = consulate::io::format_to(raw, "hello {}", "world");
  EXPECT_EQ(slice, "hello worl");
}

TEST(FormatTest, SinkAdaptersAndLineEndings) {
  SerialLikeSink serial;
  consulate::io::println(serial, "boot #{}", 3u);
  consulate::io::println(serial);
  EXPECT_EQ(serial.out, "boot #3\r\n\r\n");

  UartLikeSink uart;
  consulate::io::println(uart, "baud={}", 115200u);
  EXPECT_EQ(uart.out, "baud=115200\r\n");

  std::string generic;
  consulate::io::println(
      [&](std::string_view sv) {
        generic.append(sv);
      },
      "ok");
  EXPECT_EQ(generic, "ok\n");
}
