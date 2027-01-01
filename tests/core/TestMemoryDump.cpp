#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/MemoryDump.hpp"
#include "consulate/shell/Shell.hpp"

using namespace consulate;

namespace {

constexpr auto kMap = shell::MemoryMap{
    shell::MemoryRegion{"rom", 0x0000'0000u, 0x0000'3fffu},
    shell::MemoryRegion{"sram", 0x2000'0000u, 0x2004'1fffu},
};

struct Capture {
  std::string text;
  io::OutputStream stream() {
    return io::OutputStream{[](void* ctx, std::string_view chunk) noexcept {
                              static_cast<Capture*>(ctx)->text.append(chunk);
                            },
                            this};
  }
};

int run(std::span<const shell::MemoryRegion> regions, std::initializer_list<std::string_view> words, Capture& out) {
  auto args = std::array<std::string_view, 4>{};
  auto count = std::size_t{0u};
  for (const auto word : words) {
    args[count++] = word;
  }
  return shell::display_memory(regions, shell::Args{args.data(), count}, out.stream());
}

TEST(MemoryMapTest, UsageListsTheSynopsisAndEveryRegion) {
  EXPECT_EQ(kMap.usage(),
            "<addr> [count]\r\n"
            "  readable memory:\r\n"
            "    rom  0x00000000-0x00003fff\r\n"
            "    sram 0x20000000-0x20041fff");
  EXPECT_EQ(kMap.regions().size(), 2u);
}

TEST(MemoryMapTest, ShellHelpPrintsTheRegions) {
  static constexpr auto node = shell::Node{"md",
                                           "memory display",
                                           kMap.usage(),
                                           1,
                                           2,
                                           &shell::invoke_function<shell::memory_display<kMap>>,
                                           nullptr,
                                           nullptr,
                                           0u};
  auto nodes = std::array{node};
  struct Registry {
    std::span<const shell::Node> table;
    [[nodiscard]] std::span<const shell::Node> nodes() const noexcept { return table; }
  };
  const auto registry = Registry{nodes};
  auto sh = shell::Shell{registry};
  auto out = Capture{};
  EXPECT_EQ(sh.execute("help md", out.stream()), shell::kOk);
  EXPECT_NE(out.text.find("Usage: md <addr> [count]\r\n  readable memory:\r\n    rom  0x00000000-0x00003fff"),
            std::string::npos)
      << out.text;
}

TEST(DisplayMemoryTest, DumpsWordsFromAReadableRegion) {
  alignas(16) static const auto words = std::array<std::uint32_t, 6>{1u, 2u, 3u, 4u, 5u, 0xdeadbeefu};
  const auto begin = reinterpret_cast<std::uintptr_t>(words.data());
  const auto regions = std::array{shell::MemoryRegion{"test", begin, begin + sizeof(words) - 1u}};
  auto out = Capture{};
  EXPECT_EQ(run(regions, {std::string_view{std::to_string(begin)}, "6"}, out), shell::kOk);
  EXPECT_NE(out.text.find("00000001 00000002 00000003 00000004\r\n"), std::string::npos) << out.text;
  EXPECT_NE(out.text.find("00000005 deadbeef\r\n"), std::string::npos) << out.text;
}

TEST(DisplayMemoryTest, RefusesAddressesOutsideEveryRegion) {
  auto out = Capture{};
  EXPECT_EQ(run(kMap.regions(), {"0x4000"}, out), shell::kFail);
  EXPECT_NE(out.text.find("Invalid value '0x4000' for 'addr'"), std::string::npos) << out.text;
  EXPECT_NE(out.text.find("help md"), std::string::npos);
}

TEST(DisplayMemoryTest, RefusesMisalignedAndMalformedAddresses) {
  auto out = Capture{};
  EXPECT_EQ(run(kMap.regions(), {"0x2"}, out), shell::kFail);
  EXPECT_EQ(run(kMap.regions(), {"nope"}, out), shell::kFail);
  EXPECT_EQ(run(kMap.regions(), {"0x0", "0"}, out), shell::kFail);
  EXPECT_EQ(run(kMap.regions(), {"0x0", "257"}, out), shell::kFail);
}

TEST(DisplayMemoryTest, RefusesARangeThatLeavesTheRegion) {
  auto out = Capture{};
  // The last word of rom is 0x3ffc: one word fits, two do not, and neither default count (16) nor the next region
  // helps.
  EXPECT_EQ(run(kMap.regions(), {"0x3ffc", "2"}, out), shell::kFail);
  EXPECT_NE(out.text.find("for 'count'"), std::string::npos) << out.text;
  out.text.clear();
  EXPECT_EQ(run(kMap.regions(), {"0x3ffc"}, out), shell::kFail);
  EXPECT_NE(out.text.find("for 'addr'"), std::string::npos) << out.text;
}

}  // namespace
