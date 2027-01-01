#include <gtest/gtest.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "consulate/shell/Tokenizer.hpp"

using namespace consulate;

namespace {

struct Vars {
  std::optional<std::string_view> get(std::string_view name) const {
    if (name == "USER") {
      return "root";
    }
    if (name == "EMPTY") {
      return "";
    }
    if (name == "PATH_1") {
      return "/bin";
    }
    return std::nullopt;
  }
};

shell::VarResolver resolver_for(const Vars& vars) {
  return shell::VarResolver{[](const void* ctx, std::string_view name) noexcept {
                              return static_cast<const Vars*>(ctx)->get(name);
                            },
                            &vars};
}

struct Parsed {
  shell::TokenizeResult result;
  std::vector<std::string> tokens;
};

Parsed parse(std::string_view line, std::size_t scratch_size = 128u, std::size_t max_tokens = 8u) {
  static const Vars vars;
  auto scratch = std::vector<char>(scratch_size);
  auto tokens = std::vector<std::string_view>(max_tokens);
  const auto result = shell::tokenize(line, scratch, tokens, resolver_for(vars));
  auto parsed = Parsed{result, {}};
  for (auto i = std::size_t{0u}; i < result.count; ++i) {
    parsed.tokens.emplace_back(tokens[i]);
  }
  return parsed;
}

using Tokens = std::vector<std::string>;

}  // namespace

TEST(TokenizerTest, EmptyAndBlankLinesProduceNoTokens) {
  EXPECT_TRUE(parse("").result.ok());
  EXPECT_EQ(parse("").result.count, 0u);
  EXPECT_EQ(parse("   \t  ").result.count, 0u);
}

TEST(TokenizerTest, SplitsOnSpacesAndTabs) {
  EXPECT_EQ(parse("md  0x1000\t16").tokens, (Tokens{"md", "0x1000", "16"}));
  EXPECT_EQ(parse("  led on  ").tokens, (Tokens{"led", "on"}));
}

TEST(TokenizerTest, SingleQuotesAreLiteral) {
  EXPECT_EQ(parse("echo 'a  b $USER \\n'").tokens, (Tokens{"echo", "a  b $USER \\n"}));
}

TEST(TokenizerTest, DoubleQuotesKeepSpacesAndExpand) {
  EXPECT_EQ(parse("echo \"hi  $USER\"").tokens, (Tokens{"echo", "hi  root"}));
  EXPECT_EQ(parse("echo \"say \\\"x\\\" \\\\ \\$USER\"").tokens, (Tokens{"echo", "say \"x\" \\ $USER"}));
  EXPECT_EQ(parse("echo \"a\\nb\"").tokens, (Tokens{"echo", "a\\nb"}));
}

TEST(TokenizerTest, AdjacentQuotedAndBarePartsJoinIntoOneToken) {
  EXPECT_EQ(parse("x='a b'\"c d\"e").tokens, (Tokens{"x=a bc de"}));
}

TEST(TokenizerTest, EmptyQuotesProduceEmptyToken) {
  EXPECT_EQ(parse("set k \"\"").tokens, (Tokens{"set", "k", ""}));
  EXPECT_EQ(parse("set k ''").tokens, (Tokens{"set", "k", ""}));
}

TEST(TokenizerTest, BackslashEscapesOutsideQuotes) {
  EXPECT_EQ(parse("a\\ b c").tokens, (Tokens{"a b", "c"}));
  EXPECT_EQ(parse("\\$USER").tokens, (Tokens{"$USER"}));
}

TEST(TokenizerTest, ExpandsVariables) {
  EXPECT_EQ(parse("echo $USER").tokens, (Tokens{"echo", "root"}));
  EXPECT_EQ(parse("echo ${USER}x").tokens, (Tokens{"echo", "rootx"}));
  EXPECT_EQ(parse("echo $USERx").tokens, (Tokens{"echo"}));  // longest name wins, USERx is unset and the word vanishes
  EXPECT_EQ(parse("echo $PATH_1/lib").tokens, (Tokens{"echo", "/bin/lib"}));
}

TEST(TokenizerTest, AWordThatIsOnlyAnEmptyExpansionDisappears) {
  EXPECT_EQ(parse("a $NOPE b").tokens, (Tokens{"a", "b"}));
  EXPECT_EQ(parse("a $EMPTY b").tokens, (Tokens{"a", "b"}));
  EXPECT_EQ(parse("a ${NOPE} b").tokens, (Tokens{"a", "b"}));
  EXPECT_EQ(parse("a $NOPE$EMPTY b").tokens, (Tokens{"a", "b"}));
  EXPECT_EQ(parse("$NOPE").result.count, 0u);
  EXPECT_EQ(parse("$NOPE $EMPTY").result.count, 0u);
}

TEST(TokenizerTest, QuotedOrAttachedEmptyExpansionsStayAsArguments) {
  EXPECT_EQ(parse("a \"$NOPE\" b").tokens, (Tokens{"a", "", "b"}));
  EXPECT_EQ(parse("a '$NOPE' b").tokens, (Tokens{"a", "$NOPE", "b"}));
  EXPECT_EQ(parse("a $NOPE\"\" b").tokens, (Tokens{"a", "", "b"}));
  EXPECT_EQ(parse("a $NOPE'' b").tokens, (Tokens{"a", "", "b"}));
  EXPECT_EQ(parse("a x$NOPE b").tokens, (Tokens{"a", "x", "b"}));
  EXPECT_EQ(parse("a $NOPEx$USER b").tokens, (Tokens{"a", "root", "b"}));
  EXPECT_EQ(parse("a \\$NOPE b").tokens, (Tokens{"a", "$NOPE", "b"}));
}

TEST(TokenizerTest, LoneDollarIsLiteral) {
  EXPECT_EQ(parse("echo $ $! cost$").tokens, (Tokens{"echo", "$", "$!", "cost$"}));
}

TEST(TokenizerTest, CommentsRunToEndOfLine) {
  EXPECT_EQ(parse("led on # turn it on").tokens, (Tokens{"led", "on"}));
  EXPECT_EQ(parse("# nothing").result.count, 0u);
  EXPECT_EQ(parse("a#b").tokens, (Tokens{"a#b"}));
}

TEST(TokenizerTest, UnterminatedQuotesAreRejected) {
  EXPECT_EQ(parse("echo 'abc").result.error, shell::TokenizeError::UnterminatedQuote);
  EXPECT_EQ(parse("echo \"abc").result.error, shell::TokenizeError::UnterminatedQuote);
  EXPECT_EQ(parse("echo \"abc\\\"").result.error, shell::TokenizeError::UnterminatedQuote);
}

TEST(TokenizerTest, TrailingBackslashIsRejected) {
  EXPECT_EQ(parse("echo abc\\").result.error, shell::TokenizeError::TrailingEscape);
}

TEST(TokenizerTest, BadVariableReferencesAreRejected) {
  EXPECT_EQ(parse("echo ${USER").result.error, shell::TokenizeError::BadVariable);
  EXPECT_EQ(parse("echo ${}").result.error, shell::TokenizeError::BadVariable);
  EXPECT_EQ(parse("echo ${US-ER}").result.error, shell::TokenizeError::BadVariable);
}

TEST(TokenizerTest, TooManyTokensIsReported) {
  const auto parsed = parse("a b c d", 128u, 3u);
  EXPECT_EQ(parsed.result.error, shell::TokenizeError::TooManyTokens);
  EXPECT_EQ(parse("a b c", 128u, 3u).result.error, shell::TokenizeError::None);
}

TEST(TokenizerTest, ScratchOverflowIsReported) {
  EXPECT_EQ(parse("abcdef", 5u).result.error, shell::TokenizeError::ScratchFull);
  EXPECT_EQ(parse("abcde", 5u).result.error, shell::TokenizeError::None);
  EXPECT_EQ(parse("$USER$USER", 7u).result.error, shell::TokenizeError::ScratchFull);
}

TEST(TokenizerTest, WithoutResolverVariablesExpandToNothing) {
  auto scratch = std::array<char, 32>{};
  auto tokens = std::array<std::string_view, 4>{};
  const auto result = shell::tokenize("a $USER b", scratch, tokens);
  ASSERT_TRUE(result.ok());
  EXPECT_EQ(result.count, 2u);  // $USER expands to nothing without a resolver, so that word vanishes
  EXPECT_EQ(tokens[0], "a");
  EXPECT_EQ(tokens[1], "b");
}

TEST(TokenizerTest, TokensSurviveReuseOfTheInputLine) {
  auto line = std::string{"led on"};
  auto scratch = std::array<char, 32>{};
  auto tokens = std::array<std::string_view, 4>{};
  const auto result = shell::tokenize(line, scratch, tokens);
  ASSERT_TRUE(result.ok());
  line.assign("xxxxxx");
  EXPECT_EQ(tokens[0], "led");
  EXPECT_EQ(tokens[1], "on");
}

TEST(TokenizerTest, ErrorsHaveMessages) {
  EXPECT_EQ(shell::to_string(shell::TokenizeError::UnterminatedQuote), "unterminated quote");
  EXPECT_EQ(shell::to_string(shell::TokenizeError::None), "ok");
}

TEST(TokenizerTest, OpenMeansTheLineEndsInsideAWordOrAComment) {
  auto scratch = std::array<char, 32>{};
  auto tokens = std::array<std::string_view, 4>{};
  const auto open = [&](std::string_view line) {
    return shell::tokenize(line, scratch, tokens).open;
  };

  EXPECT_FALSE(open(""));
  EXPECT_FALSE(open("a "));
  EXPECT_TRUE(open("a"));
  EXPECT_TRUE(open("a\\ "));
  EXPECT_TRUE(open("# x"));
}
