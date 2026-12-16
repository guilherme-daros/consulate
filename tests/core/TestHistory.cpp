#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "consulate/shell/History.hpp"

using namespace consulate;

namespace {

std::vector<std::string> dump(const shell::HistoryBase& history) {
  auto lines = std::vector<std::string>{};
  for (auto i = std::size_t{0u}; i < history.size(); ++i) {
    lines.emplace_back(history.at(i));
  }
  return lines;
}

using Lines = std::vector<std::string>;

}  // namespace

TEST(HistoryTest, StartsEmpty) {
  auto history = shell::History<64, 4>{};
  EXPECT_EQ(history.size(), 0u);
  EXPECT_EQ(history.capacity(), 4u);
  EXPECT_FALSE(history.prev().has_value());
  EXPECT_FALSE(history.next().has_value());
  EXPECT_FALSE(history.browsing());
}

TEST(HistoryTest, AddStoresLinesOldestFirst) {
  auto history = shell::History<64, 4>{};
  EXPECT_TRUE(history.add("one"));
  EXPECT_TRUE(history.add("two"));
  EXPECT_EQ(dump(history), (Lines{"one", "two"}));
  EXPECT_EQ(history.bytes_used(), 6u);
}

TEST(HistoryTest, IgnoresBlankLinesAndTrimsWhitespace) {
  auto history = shell::History<64, 4>{};
  EXPECT_FALSE(history.add(""));
  EXPECT_FALSE(history.add("  \t "));
  EXPECT_TRUE(history.add("  led on \t"));
  EXPECT_EQ(dump(history), (Lines{"led on"}));
}

TEST(HistoryTest, IgnoresRepeatOfNewestEntryOnly) {
  auto history = shell::History<64, 4>{};
  EXPECT_TRUE(history.add("a"));
  EXPECT_FALSE(history.add("a"));
  EXPECT_TRUE(history.add("b"));
  EXPECT_TRUE(history.add("a"));
  EXPECT_EQ(dump(history), (Lines{"a", "b", "a"}));
}

TEST(HistoryTest, EvictsOldestWhenEntryCountIsFull) {
  auto history = shell::History<64, 3>{};
  for (const auto* line : {"a", "bb", "ccc", "dddd"}) {
    EXPECT_TRUE(history.add(line));
  }
  EXPECT_EQ(dump(history), (Lines{"bb", "ccc", "dddd"}));
  EXPECT_EQ(history.bytes_used(), 9u);
}

TEST(HistoryTest, EvictsSeveralEntriesWhenTextPoolIsFull) {
  auto history = shell::History<10, 8>{};
  EXPECT_TRUE(history.add("aaa"));
  EXPECT_TRUE(history.add("bbb"));
  EXPECT_TRUE(history.add("ccc"));
  EXPECT_TRUE(history.add("123456789"));  // needs 9 of 10 bytes, so all three older lines go
  EXPECT_EQ(dump(history), (Lines{"123456789"}));
  EXPECT_TRUE(history.add("x"));
  EXPECT_EQ(dump(history), (Lines{"123456789", "x"}));
}

TEST(HistoryTest, RejectsLineLargerThanThePool) {
  auto history = shell::History<4, 4>{};
  EXPECT_TRUE(history.add("ab"));
  EXPECT_FALSE(history.add("abcde"));
  EXPECT_EQ(dump(history), (Lines{"ab"}));  // nothing was evicted for a line that could never fit
  EXPECT_TRUE(history.add("abcd"));
  EXPECT_EQ(dump(history), (Lines{"abcd"}));
}

TEST(HistoryTest, PrevWalksBackAndStopsAtOldest) {
  auto history = shell::History<64, 4>{};
  ASSERT_TRUE(history.add("a"));
  ASSERT_TRUE(history.add("b"));
  ASSERT_TRUE(history.add("c"));

  EXPECT_EQ(history.prev(), "c");
  EXPECT_TRUE(history.browsing());
  EXPECT_EQ(history.prev(), "b");
  EXPECT_EQ(history.prev(), "a");
  EXPECT_FALSE(history.prev().has_value());
  EXPECT_EQ(history.prev().has_value(), false);
}

TEST(HistoryTest, NextWalksForwardAndReturnsEmptyPastTheNewest) {
  auto history = shell::History<64, 4>{};
  ASSERT_TRUE(history.add("a"));
  ASSERT_TRUE(history.add("b"));

  EXPECT_FALSE(history.next().has_value());  // not browsing yet
  EXPECT_EQ(history.prev(), "b");
  EXPECT_EQ(history.prev(), "a");
  EXPECT_EQ(history.next(), "b");
  const auto fresh = history.next();
  ASSERT_TRUE(fresh.has_value());
  EXPECT_TRUE(fresh->empty());
  EXPECT_FALSE(history.browsing());
  EXPECT_FALSE(history.next().has_value());
}

TEST(HistoryTest, AddResetsNavigation) {
  auto history = shell::History<64, 4>{};
  ASSERT_TRUE(history.add("a"));
  ASSERT_TRUE(history.add("b"));
  EXPECT_EQ(history.prev(), "b");
  EXPECT_EQ(history.prev(), "a");
  ASSERT_TRUE(history.add("c"));
  EXPECT_FALSE(history.browsing());
  EXPECT_EQ(history.prev(), "c");
}

TEST(HistoryTest, RejectedAddAlsoResetsNavigation) {
  auto history = shell::History<64, 4>{};
  ASSERT_TRUE(history.add("a"));
  EXPECT_EQ(history.prev(), "a");
  EXPECT_FALSE(history.add(""));
  EXPECT_FALSE(history.browsing());
}

TEST(HistoryTest, ClearForgetsEverything) {
  auto history = shell::History<64, 4>{};
  ASSERT_TRUE(history.add("a"));
  history.clear();
  EXPECT_EQ(history.size(), 0u);
  EXPECT_EQ(history.bytes_used(), 0u);
  EXPECT_FALSE(history.prev().has_value());
  EXPECT_TRUE(history.add("b"));
  EXPECT_EQ(dump(history), (Lines{"b"}));
}

TEST(HistoryTest, CanBeConstructedInAConstantExpression) {
  constexpr auto constructed = [] {
    auto history = shell::History<16, 3>{};
    (void)history;
    return true;
  }();
  static_assert(constructed);
  EXPECT_TRUE(constructed);
}
