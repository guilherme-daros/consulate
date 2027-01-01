#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "consulate/io/Commands.hpp"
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

struct ScriptedInput {
  static std::string& pending() {
    static std::string bytes;
    return bytes;
  }

  static std::optional<std::uint8_t> read_byte() noexcept {
    auto& bytes = pending();
    if (bytes.empty()) {
      return std::nullopt;
    }
    const auto byte = static_cast<std::uint8_t>(bytes.front());
    bytes.erase(bytes.begin());
    return byte;
  }
};

}  // namespace

struct consulate::io::DefaultSink {
  using type = CaptureSerial;
};

struct consulate::io::DefaultSource {
  using type = ScriptedInput;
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

TEST(DefaultSinkTest, CommandTableHelpAndHelpCommandUseDefaultSink) {
  CaptureSerial::clear();

  auto commands = io::CommandTable{
      io::Command{"t", "toggle LED", [] {}},
      io::HelpCommand{"?"},
  };

  commands.print_help();
  EXPECT_EQ(CaptureSerial::buffer(), "Commands: [t] toggle LED, [?] help\r\n");

  CaptureSerial::clear();
  EXPECT_TRUE(commands.dispatch('?'));
  EXPECT_EQ(CaptureSerial::buffer(), "Commands: [t] toggle LED, [?] help\r\n");
}

TEST(DefaultSinkTest, HelpCommandParticipatesInExactFirstMatching) {
  CaptureSerial::clear();
  auto upper = 0;
  auto commands = io::CommandTable{io::HelpCommand{"h"}, io::Command{"H", "", [&] {
                                                                       ++upper;
                                                                     }}};

  EXPECT_TRUE(commands.dispatch('H'));
  EXPECT_EQ(upper, 1) << "'H' is registered exactly, so it must not fall through to the help command";
  EXPECT_TRUE(CaptureSerial::buffer().empty());

  EXPECT_TRUE(commands.dispatch('h'));
  EXPECT_EQ(upper, 1);
  EXPECT_FALSE(CaptureSerial::buffer().empty()) << "'h' matches the help command exactly";
}

TEST(DefaultSinkTest, CommandTablePollReadsFromDefaultSource) {
  auto log = std::string{};
  auto commands = io::CommandTable{
      io::Command{"a", "",
                  [&] {
                    log += 'A';
                  }},
      io::Command{"b", "",
                  [&] {
                    log += 'B';
                  }},
  };

  ScriptedInput::pending() = "abxB";
  EXPECT_EQ(commands.poll(), 3u);
  EXPECT_EQ(log, "ABB");
  EXPECT_TRUE(ScriptedInput::pending().empty());
}

TEST(DefaultSinkTest, CommandTablePollWithFallbackReadsFromDefaultSource) {
  auto unmatched = std::string{};
  auto commands = io::CommandTable{io::Command{"a", "", [] {}}};

  ScriptedInput::pending() = "xay";
  EXPECT_EQ(commands.poll([&](char key) {
    unmatched.push_back(key);
  }),
            1u);
  EXPECT_EQ(unmatched, "xy");
}
