#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "consulate/io/Commands.hpp"

using namespace consulate;

namespace {

// Scripted byte source: yields the queued bytes, then std::nullopt.
class FakeSource {
 public:
  explicit FakeSource(std::string_view bytes) : bytes_(bytes) {}

  [[nodiscard]] std::optional<std::uint8_t> read_byte() noexcept {
    if (next_ >= bytes_.size()) {
      return std::nullopt;
    }
    return static_cast<std::uint8_t>(bytes_[next_++]);
  }

 private:
  std::string_view bytes_;
  std::size_t next_ = 0u;
};

static_assert(io::ByteSource<FakeSource>);
static_assert(!io::ByteSource<int>);

}  // namespace

TEST(CommandTableTest, DispatchRunsMatchingHandlerOnly) {
  auto toggles = 0;
  auto reads = 0;
  auto commands = io::CommandTable{
      io::Command{"t", "toggle",
                  [&] {
                    ++toggles;
                  }},
      io::Command{"r", "read",
                  [&] {
                    ++reads;
                  }},
  };

  EXPECT_TRUE(commands.dispatch('t'));
  EXPECT_EQ(toggles, 1);
  EXPECT_EQ(reads, 0);

  EXPECT_TRUE(commands.dispatch('r'));
  EXPECT_EQ(reads, 1);

  EXPECT_FALSE(commands.dispatch('x'));
  EXPECT_EQ(toggles, 1);
  EXPECT_EQ(reads, 1);
  EXPECT_EQ(commands.size(), 2u);
}

TEST(CommandTableTest, LettersMatchCaseInsensitivelyButSymbolsMatchExactly) {
  auto hits = 0;
  auto commands = io::CommandTable{io::Command{"a+", "", [&] {
                                                 ++hits;
                                               }}};

  EXPECT_TRUE(commands.dispatch('a'));
  EXPECT_TRUE(commands.dispatch('A'));
  EXPECT_TRUE(commands.dispatch('+'));
  EXPECT_FALSE(commands.dispatch('-'));
  EXPECT_FALSE(commands.dispatch('b'));
  EXPECT_EQ(hits, 3);
}

TEST(CommandTableTest, AnExactKeyBeatsACaseFoldedOneSoJAndLowerJCanBeDifferentCommands) {
  auto short_jobs = 0;
  auto long_jobs = 0;
  auto commands = io::CommandTable{io::Command{"j", "",
                                               [&] {
                                                 ++short_jobs;
                                               }},
                                   io::Command{"J", "", [&] {
                                                 ++long_jobs;
                                               }}};

  EXPECT_TRUE(commands.dispatch('j'));
  EXPECT_TRUE(commands.dispatch('J'));
  EXPECT_TRUE(commands.dispatch('J'));
  EXPECT_EQ(short_jobs, 1);
  EXPECT_EQ(long_jobs, 2);
}

TEST(CommandTableTest, ExactBeatsFoldedRegardlessOfTableOrder) {
  auto upper = 0;
  auto lower = 0;
  auto commands = io::CommandTable{io::Command{"J", "",
                                               [&] {
                                                 ++upper;
                                               }},
                                   io::Command{"j", "", [&] {
                                                 ++lower;
                                               }}};

  EXPECT_TRUE(commands.dispatch('j'));
  EXPECT_EQ(lower, 1);
  EXPECT_EQ(upper, 0) << "the earlier entry only matches 'j' case-insensitively, the later one matches it exactly";
}

TEST(CommandTableTest, ALoneCommandStillAcceptsEitherCaseWhenItsOtherCaseIsFree) {
  auto jobs = 0;
  auto other = 0;
  auto commands = io::CommandTable{io::Command{"j", "",
                                               [&] {
                                                 ++jobs;
                                               }},
                                   io::Command{"k", "", [&] {
                                                 ++other;
                                               }}};

  EXPECT_TRUE(commands.dispatch('J'));
  EXPECT_EQ(jobs, 1);
  EXPECT_EQ(other, 0);
}

TEST(CommandTableTest, FoldedMatchTakesTheFirstCommandWhenSeveralAcceptTheKey) {
  auto first = 0;
  auto second = 0;
  auto commands = io::CommandTable{io::Command{"j", "",
                                               [&] {
                                                 ++first;
                                               }},
                                   io::Command{"j", "", [&] {
                                                 ++second;
                                               }}};

  EXPECT_TRUE(commands.dispatch('J'));
  EXPECT_EQ(first, 1);
  EXPECT_EQ(second, 0);
}

TEST(CommandTableTest, UppercaseKeyInTableAlsoMatchesLowercaseInput) {
  auto hits = 0;
  auto commands = io::CommandTable{io::Command{"Q", "", [&] {
                                                 ++hits;
                                               }}};
  EXPECT_TRUE(commands.dispatch('q'));
  EXPECT_TRUE(commands.dispatch('Q'));
  EXPECT_EQ(hits, 2);
}

TEST(CommandTableTest, HandlerWithCharParameterReceivesTheTypedKey) {
  auto keys = std::string{};
  auto commands = io::CommandTable{io::Command{"+-", "faster/slower", [&](char key) {
                                                 keys.push_back(key);
                                               }}};

  EXPECT_TRUE(commands.dispatch('+'));
  EXPECT_TRUE(commands.dispatch('-'));
  EXPECT_EQ(keys, "+-");
}

TEST(CommandTableTest, FirstMatchingCommandWins) {
  auto first = 0;
  auto second = 0;
  auto commands = io::CommandTable{
      io::Command{"x", "",
                  [&] {
                    ++first;
                  }},
      io::Command{"x", "",
                  [&] {
                    ++second;
                  }},
  };
  EXPECT_TRUE(commands.dispatch('x'));
  EXPECT_EQ(first, 1);
  EXPECT_EQ(second, 0);
}

TEST(CommandTableTest, MutableHandlerKeepsItsOwnState) {
  auto observed = std::vector<int>{};
  auto commands = io::CommandTable{io::Command{"n", "", [&observed, count = 0]() mutable {
                                                 observed.push_back(++count);
                                               }}};
  commands.dispatch('n');
  commands.dispatch('n');
  commands.dispatch('n');
  EXPECT_EQ(observed, (std::vector<int>{1, 2, 3}));
}

TEST(CommandTableTest, EmptyTableMatchesNothing) {
  auto commands = io::CommandTable{};
  EXPECT_FALSE(commands.dispatch('a'));
  EXPECT_EQ(commands.size(), 0u);
}

TEST(CommandTableTest, PollDrainsSourceAndCountsMatches) {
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
  auto source = FakeSource{"abXaZb"};

  EXPECT_EQ(commands.poll(source), 4u);
  EXPECT_EQ(log, "ABAB");

  // Source is drained: a second poll does nothing.
  EXPECT_EQ(commands.poll(source), 0u);
}

TEST(CommandTableTest, PollPassesUnmatchedKeysToFallbackInOrder) {
  auto log = std::string{};
  auto unmatched = std::string{};
  auto commands = io::CommandTable{io::Command{"a", "", [&] {
                                                 log += 'A';
                                               }}};
  auto source = FakeSource{"xaya"};

  const auto matched = commands.poll(source, [&](char key) {
    unmatched.push_back(key);
  });

  EXPECT_EQ(matched, 2u);
  EXPECT_EQ(log, "AA");
  EXPECT_EQ(unmatched, "xy");
}

TEST(CommandTableTest, PrintHelpListsVisibleCommandsAndSkipsHiddenOnes) {
  auto commands = io::CommandTable{
      io::Command{"t", "toggle LED", [] {}},
      io::Command{"\r\n", "", [] {}},  // hidden: no help text
      io::Command{"+-", "faster/slower", [](char) {}},
  };

  auto out = io::BufferSink<96>{};
  commands.print_help(out);

  EXPECT_EQ(out.view(), "Commands: [t] toggle LED, [+/-] faster/slower\n");
}

TEST(CommandTableTest, PrintHelpPrintsNothingWhenAllCommandsAreHidden) {
  auto commands = io::CommandTable{io::Command{"x", "", [] {}}};
  auto out = io::BufferSink<32>{};
  commands.print_help(out);
  EXPECT_EQ(out.size(), 0u);

  auto empty = io::CommandTable{};
  empty.print_help(out);
  EXPECT_EQ(out.size(), 0u);
}

TEST(CommandTableTest, HelpCommandIsListedLikeAnyOtherCommand) {
  auto commands = io::CommandTable{
      io::Command{"t", "toggle LED", [] {}},
      io::HelpCommand{"?"},
  };
  auto out = io::BufferSink<64>{};
  commands.print_help(out);
  EXPECT_EQ(out.view(), "Commands: [t] toggle LED, [?] help\n");
}

TEST(CommandTableTest, CommandIsCopiedIntoTableSoTemporariesCannotDangle) {
  auto hits = 0;
  auto make = [&] {
    return io::CommandTable{io::Command{"k", "", [&hits] {
                                          ++hits;
                                        }}};
  };
  auto commands = make();
  commands.dispatch('k');
  EXPECT_EQ(hits, 1);
}
