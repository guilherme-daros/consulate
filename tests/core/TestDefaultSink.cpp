#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>

#include "consulate/io/Format.hpp"

using namespace consulate;

namespace {

struct CaptureSerial {
  static constexpr std::string_view kLineEnding = "\r\n";

  static std::string& buffer() {
    static std::string buf;
    return buf;
  }

  static void clear() { buffer().clear(); }

  static void write_all(std::string_view sv) noexcept { buffer().append(sv); }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = CaptureSerial;
};

TEST(DefaultSinkTest, PrintAndPrintlnUseCompileTimeDefaultSink) {
  CaptureSerial::clear();

  io::print("boot #{}", 4u);
  io::println(" | temp={} C | reg={:#06x}", io::Fixed<1>{245}, 0x2au);
  io::println("bare literal");
  io::println();

  EXPECT_EQ(CaptureSerial::buffer(), "boot #4 | temp=24.5 C | reg=0x002a\r\nbare literal\r\n\r\n");
}

TEST(DefaultSinkTest, ExplicitSinkCoexistsWithDefaultSink) {
  CaptureSerial::clear();

  io::BufferSink<32> local;
  io::println(local, "local={}", 99);
  io::println("default={}", 7);

  EXPECT_EQ(local.view(), "local=99\n");
  EXPECT_EQ(CaptureSerial::buffer(), "default=7\r\n");
}
