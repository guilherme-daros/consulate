#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "consulate/shell/Section.hpp"
#include "consulate/shell/Shell.hpp"

// Commands declared as constexpr Nodes in the consulate_cmds section, in two translation units (this one and
// TestShellSectionOther.cpp). The linker gathers them into one section; SectionRegistry must see all of them.

using namespace consulate;

namespace {

int section_hello(shell::Args, io::OutputStream out) {
  out.write("hello from the section\r\n");
  return shell::kOk;
}

int section_greet(shell::Args args, io::OutputStream out) {
  out.write("hi ");
  out.write(args[0]);
  out.write("\r\n");
  return shell::kOk;
}

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node hello_node{"hello", "say hello", "", 0, 0, &shell::invoke_function<section_hello>,
                                 nullptr, nullptr,     0u};

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
constexpr shell::Node greet_node{"greet", "greet someone", "<name>", 1, 1, &shell::invoke_function<section_greet>,
                                 nullptr, nullptr,         0u};

struct Capture {
  std::string text;
  io::OutputStream stream() {
    return io::OutputStream{[](void* ctx, std::string_view chunk) noexcept {
                              static_cast<Capture*>(ctx)->text.append(chunk);
                            },
                            this};
  }
};

std::vector<std::string> names(const shell::SectionRegistry& registry) {
  auto result = std::vector<std::string>{};
  for (const auto& node : registry.nodes()) {
    result.emplace_back(node.name);
  }
  std::sort(result.begin(), result.end());
  return result;
}

}  // namespace

static_assert(shell::NodeRegistry<shell::SectionRegistry>);

TEST(ShellSectionTest, CollectsCommandsFromEveryTranslationUnit) {
  const auto registry = shell::SectionRegistry{};
  EXPECT_EQ(names(registry), (std::vector<std::string>{"greet", "hello", "ping"}));
}

TEST(ShellSectionTest, SectionNodesAreDescribedCorrectly) {
  const auto registry = shell::SectionRegistry{};
  const auto nodes = registry.nodes();
  const auto greet = std::find_if(nodes.begin(), nodes.end(), [](const shell::Node& node) {
    return node.name == "greet";
  });
  ASSERT_NE(greet, nodes.end());
  EXPECT_EQ(greet->help, "greet someone");
  EXPECT_EQ(greet->usage, "<name>");
  EXPECT_EQ(greet->min_args, 1u);
  EXPECT_EQ(greet->max_args, 1u);
  EXPECT_FALSE(greet->is_group());
}

TEST(ShellSectionTest, ShellRunsSectionCommands) {
  auto registry = shell::SectionRegistry{};
  auto sh = shell::Shell{registry};
  auto capture = Capture{};

  EXPECT_EQ(sh.execute("hello", capture.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("greet world", capture.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("ping", capture.stream()), shell::kOk);
  EXPECT_EQ(capture.text, "hello from the section\r\nhi world\r\npong\r\n");

  capture.text.clear();
  EXPECT_EQ(sh.execute("greet", capture.stream()), shell::kUsage);
  EXPECT_EQ(capture.text, "Usage: greet <name>\r\n");
}

TEST(ShellSectionTest, SectionAndTupleRegistriesMixAndEarlierOnesWin) {
  auto tuple =
      shell::TupleRegistry{shell::Command{"ping", "tuple ping", "", 0, 0,
                                          [](shell::Args, io::OutputStream out) {
                                            out.write("tuple pong\r\n");
                                          }},
                           shell::Command{"local", "needs a capture", "", 0, 0, [](shell::Args, io::OutputStream out) {
                                            out.write("local\r\n");
                                          }}};
  auto section = shell::SectionRegistry{};
  auto sh = shell::Shell{tuple, section};
  auto capture = Capture{};

  EXPECT_EQ(sh.execute("ping", capture.stream()), shell::kOk);   // the tuple registry is searched first
  EXPECT_EQ(sh.execute("hello", capture.stream()), shell::kOk);  // only the section knows this one
  EXPECT_EQ(sh.execute("local", capture.stream()), shell::kOk);
  EXPECT_EQ(capture.text, "tuple pong\r\nhello from the section\r\nlocal\r\n");

  capture.text.clear();
  EXPECT_EQ(sh.execute("help", capture.stream()), shell::kOk);
  EXPECT_NE(capture.text.find("tuple ping"), std::string::npos);
  EXPECT_EQ(capture.text.find("send a pong"), std::string::npos);  // the section's ping is shadowed
  EXPECT_NE(capture.text.find("say hello"), std::string::npos);
}

TEST(ShellSectionTest, TabCompletionSeesSectionCommands) {
  auto section = shell::SectionRegistry{};
  auto sh = shell::Shell{section};
  auto capture = Capture{};
  for (const char ch : std::string_view{"gre\t"}) {
    sh.feed(static_cast<std::uint8_t>(ch), capture.stream());
  }
  EXPECT_EQ(sh.editor().line(), "greet ");
}
