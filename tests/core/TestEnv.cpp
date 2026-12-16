#include <gtest/gtest.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "consulate/shell/Env.hpp"
#include "consulate/shell/Tokenizer.hpp"

using namespace consulate;

namespace {

std::vector<std::string> dump(const shell::EnvBase& env) {
  auto lines = std::vector<std::string>{};
  for (auto i = std::size_t{0u}; i < env.size(); ++i) {
    lines.push_back(std::string{env.key_at(i)} + "=" + std::string{env.value_at(i)});
  }
  return lines;
}

using Lines = std::vector<std::string>;

}  // namespace

TEST(EnvTest, StartsEmpty) {
  auto env = shell::Env<4, 64>{};
  EXPECT_EQ(env.size(), 0u);
  EXPECT_EQ(env.capacity(), 4u);
  EXPECT_EQ(env.bytes_capacity(), 64u);
  EXPECT_FALSE(env.get("a").has_value());
  EXPECT_FALSE(env.contains("a"));
}

TEST(EnvTest, SetAndGet) {
  auto env = shell::Env<4, 64>{};
  EXPECT_EQ(env.set("baud", "115200"), shell::EnvError::None);
  EXPECT_EQ(env.set("mode", "fast"), shell::EnvError::None);
  EXPECT_EQ(env.get("baud"), "115200");
  EXPECT_EQ(env.get("mode"), "fast");
  EXPECT_EQ(env.size(), 2u);
  EXPECT_EQ(env.bytes_used(), 4u + 6u + 4u + 4u);
}

TEST(EnvTest, EmptyValuesAreAllowed) {
  auto env = shell::Env<4, 64>{};
  EXPECT_EQ(env.set("flag", ""), shell::EnvError::None);
  ASSERT_TRUE(env.get("flag").has_value());
  EXPECT_EQ(*env.get("flag"), "");
}

TEST(EnvTest, ReplaceKeepsPositionAndNeighbours) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", "1"), shell::EnvError::None);
  ASSERT_EQ(env.set("b", "22"), shell::EnvError::None);
  ASSERT_EQ(env.set("c", "333"), shell::EnvError::None);

  EXPECT_EQ(env.set("b", "longer value"), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=1", "b=longer value", "c=333"}));

  EXPECT_EQ(env.set("b", "x"), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=1", "b=x", "c=333"}));

  EXPECT_EQ(env.set("c", ""), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=1", "b=x", "c="}));
  EXPECT_EQ(env.bytes_used(), 2u + 2u + 1u);
}

TEST(EnvTest, ReplaceLastEntryGrowsAndShrinks) {
  auto env = shell::Env<2, 32>{};
  ASSERT_EQ(env.set("k", "v"), shell::EnvError::None);
  EXPECT_EQ(env.set("k", "a much longer value"), shell::EnvError::None);
  EXPECT_EQ(env.get("k"), "a much longer value");
  EXPECT_EQ(env.set("k", "s"), shell::EnvError::None);
  EXPECT_EQ(env.get("k"), "s");
  EXPECT_EQ(env.bytes_used(), 2u);
}

TEST(EnvTest, UnsetRemovesAndCompacts) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", "1"), shell::EnvError::None);
  ASSERT_EQ(env.set("b", "22"), shell::EnvError::None);
  ASSERT_EQ(env.set("c", "333"), shell::EnvError::None);

  EXPECT_TRUE(env.unset("b"));
  EXPECT_FALSE(env.unset("b"));
  EXPECT_EQ(dump(env), (Lines{"a=1", "c=333"}));
  EXPECT_EQ(env.bytes_used(), 2u + 4u);

  EXPECT_TRUE(env.unset("a"));
  EXPECT_EQ(dump(env), (Lines{"c=333"}));
  EXPECT_TRUE(env.unset("c"));
  EXPECT_EQ(env.size(), 0u);
  EXPECT_EQ(env.bytes_used(), 0u);
}

TEST(EnvTest, UnsetWithEmptyValue) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", ""), shell::EnvError::None);
  ASSERT_EQ(env.set("b", "x"), shell::EnvError::None);
  EXPECT_TRUE(env.unset("a"));
  EXPECT_EQ(dump(env), (Lines{"b=x"}));
}

TEST(EnvTest, RejectsInvalidNames) {
  auto env = shell::Env<4, 64>{};
  EXPECT_EQ(env.set("", "x"), shell::EnvError::InvalidName);
  EXPECT_EQ(env.set("a b", "x"), shell::EnvError::InvalidName);
  EXPECT_EQ(env.set("a=b", "x"), shell::EnvError::InvalidName);
  EXPECT_EQ(env.set("a-b", "x"), shell::EnvError::InvalidName);
  EXPECT_EQ(env.set(std::string(256u, 'a'), "x"), shell::EnvError::InvalidName);
  EXPECT_EQ(env.size(), 0u);
  EXPECT_TRUE(shell::EnvBase::is_valid_name("A_1"));
}

TEST(EnvTest, ReportsFullSlotsAndFullPool) {
  auto slots = shell::Env<2, 64>{};
  ASSERT_EQ(slots.set("a", "1"), shell::EnvError::None);
  ASSERT_EQ(slots.set("b", "2"), shell::EnvError::None);
  EXPECT_EQ(slots.set("c", "3"), shell::EnvError::NoSlot);
  EXPECT_EQ(slots.set("a", "9"), shell::EnvError::None);  // replacing still works

  auto pool = shell::Env<4, 8>{};
  ASSERT_EQ(pool.set("key", "12345"), shell::EnvError::None);  // exactly 8 bytes
  EXPECT_EQ(pool.set("k", ""), shell::EnvError::NoSpace);
  EXPECT_EQ(pool.set("key", "123456"), shell::EnvError::NoSpace);
  EXPECT_EQ(pool.get("key"), "12345");  // a failed replace leaves the old value intact
  EXPECT_EQ(pool.set("key", "1"), shell::EnvError::None);
  EXPECT_EQ(pool.set("k", "abc"), shell::EnvError::None);
}

TEST(EnvTest, ClearEmptiesEverything) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", "1"), shell::EnvError::None);
  env.clear();
  EXPECT_EQ(env.size(), 0u);
  EXPECT_EQ(env.bytes_used(), 0u);
  EXPECT_FALSE(env.get("a").has_value());
}

TEST(EnvTest, ResolverFeedsTheTokenizer) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("USER", "root"), shell::EnvError::None);

  auto scratch = std::array<char, 64>{};
  auto tokens = std::array<std::string_view, 4>{};
  const auto result = shell::tokenize("echo hi-$USER-$NOPE.", scratch, tokens, env.resolver());
  ASSERT_TRUE(result.ok());
  ASSERT_EQ(result.count, 2u);
  EXPECT_EQ(tokens[1], "hi-root-.");
}

TEST(EnvTest, ErrorsHaveMessages) {
  EXPECT_EQ(shell::to_string(shell::EnvError::NoSlot), "environment is full (no free variable slot)");
  EXPECT_EQ(shell::to_string(shell::EnvError::None), "ok");
}

TEST(EnvTest, CanBeConstructedInAConstantExpression) {
  // The arrays are constructed before the base class takes spans of them, so this is a valid constant expression.
  constexpr auto constructed = [] {
    auto env = shell::Env<2, 8>{};
    (void)env;
    return true;
  }();
  static_assert(constructed);
  EXPECT_TRUE(constructed);
}

TEST(EnvTest, SettingFromAnotherVariablesValueCopiesIt) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", "1"), shell::EnvError::None);
  ASSERT_EQ(env.set("b", "hello"), shell::EnvError::None);
  ASSERT_EQ(env.set("c", "xy"), shell::EnvError::None);

  // New name: the value is appended after the existing text.
  EXPECT_EQ(env.set("d", *env.get("b")), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=1", "b=hello", "c=xy", "d=hello"}));

  // Replacing with a value that lives in a later entry (the gap opens, and the text moves with the shifted tail).
  EXPECT_EQ(env.set("a", *env.get("b")), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=hello", "b=hello", "c=xy", "d=hello"}));

  // Shrinking with the source in a later entry: copy first, then close the gap.
  EXPECT_EQ(env.set("b", *env.get("c")), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=hello", "b=xy", "c=xy", "d=hello"}));

  // Source in an earlier entry.
  EXPECT_EQ(env.set("d", *env.get("c")), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=hello", "b=xy", "c=xy", "d=xy"}));
}

TEST(EnvTest, SettingAVariableToPartOfItsOwnValue) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", "abcdef"), shell::EnvError::None);
  ASSERT_EQ(env.set("z", "tail"), shell::EnvError::None);

  const auto whole = *env.get("a");
  EXPECT_EQ(env.set("a", whole.substr(2, 3)), shell::EnvError::None);  // "cde", overlapping the old text
  EXPECT_EQ(dump(env), (Lines{"a=cde", "z=tail"}));

  EXPECT_EQ(env.set("a", *env.get("a")), shell::EnvError::None);  // identical text
  EXPECT_EQ(dump(env), (Lines{"a=cde", "z=tail"}));

  const auto grow_from = *env.get("a");
  EXPECT_EQ(env.set("a", std::string_view{grow_from.data(), grow_from.size()}.substr(0, 2)), shell::EnvError::None);
  EXPECT_EQ(dump(env), (Lines{"a=cd", "z=tail"}));
}

TEST(EnvTest, ViewsThatStraddleTheValueBeingReplacedAreRefusedUntouched) {
  auto env = shell::Env<4, 64>{};
  ASSERT_EQ(env.set("a", "12345"), shell::EnvError::None);
  ASSERT_EQ(env.set("b", "67890"), shell::EnvError::None);

  // A view that starts in a's value and runs on into b's key: part of it would move while it is being copied.
  const auto a_value = *env.get("a");
  const auto straddling = std::string_view{a_value.data() + 3, 5};
  EXPECT_EQ(env.set("a", straddling), shell::EnvError::Aliased);
  EXPECT_EQ(dump(env), (Lines{"a=12345", "b=67890"}));
  EXPECT_EQ(shell::to_string(shell::EnvError::Aliased), "value overlaps the environment's own storage");
}

TEST(EnvTest, ViewsIntoTheUnusedPartOfThePoolAreRefused) {
  auto env = shell::Env<4, 16>{};
  ASSERT_EQ(env.set("a", "x"), shell::EnvError::None);
  ASSERT_EQ(env.set("b", "hello"), shell::EnvError::None);
  const auto stale = *env.get("b");
  ASSERT_TRUE(env.unset("b"));

  EXPECT_EQ(env.set("a", stale), shell::EnvError::Aliased);
  EXPECT_EQ(env.set("cc", stale), shell::EnvError::Aliased);
  EXPECT_EQ(dump(env), (Lines{"a=x"}));
}
