#include <gtest/gtest.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "consulate/io/Format.hpp"
#include "consulate/shell/Shell.hpp"

using namespace consulate;

namespace {

constexpr auto kUp = "\x1b[A";
constexpr auto kDown = "\x1b[B";
constexpr auto kLeft = "\x1b[D";

// Captures everything the shell writes. Tests mostly look for substrings, since the terminal echo is covered by the
// line editor tests.
class Terminal {
 public:
  void write(std::string_view text) { text_.append(text); }
  [[nodiscard]] const std::string& text() const { return text_; }
  void clear() { text_.clear(); }
  [[nodiscard]] bool contains(std::string_view needle) const { return text_.find(needle) != std::string::npos; }

 private:
  std::string text_;
};

// Byte-at-a-time input, like a UART or USB CDC port.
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

// Feeds text to a shell the way a terminal would, collecting the output.
template <typename Sh>
class Session {
 public:
  explicit Session(Sh& shell) : shell_(shell) {}

  void type(std::string_view text) {
    for (const char ch : text) {
      shell_.feed(static_cast<std::uint8_t>(ch), stream());
    }
  }
  void line(std::string_view text) {
    type(text);
    type("\r");
  }
  [[nodiscard]] Terminal& terminal() { return terminal_; }
  [[nodiscard]] io::OutputStream stream() {
    return io::OutputStream{[](void* ctx, std::string_view text) noexcept {
                              static_cast<Terminal*>(ctx)->write(text);
                            },
                            &terminal_};
  }

 private:
  Sh& shell_;
  Terminal terminal_;
};

}  // namespace

// ---- Argument helpers
// ------------------------------------------------------------------------------------------------

TEST(ShellParseTest, IntegersInDecimalHexAndBinary) {
  EXPECT_EQ(shell::parse_integer<int>("42"), 42);
  EXPECT_EQ(shell::parse_integer<int>("-7"), -7);
  EXPECT_EQ(shell::parse_integer<int>("+7"), 7);
  EXPECT_EQ(shell::parse_integer<std::uint32_t>("0x1F"), 31u);
  EXPECT_EQ(shell::parse_integer<std::uint32_t>("0X1f"), 31u);
  EXPECT_EQ(shell::parse_integer<std::uint8_t>("0b101"), 5u);
}

TEST(ShellParseTest, RejectsMalformedNumbers) {
  EXPECT_FALSE(shell::parse_integer<int>("").has_value());
  EXPECT_FALSE(shell::parse_integer<int>("-").has_value());
  EXPECT_FALSE(shell::parse_integer<int>("12x").has_value());
  EXPECT_FALSE(shell::parse_integer<int>("0x").has_value());
  EXPECT_FALSE(shell::parse_integer<int>("0xZZ").has_value());
  EXPECT_FALSE(shell::parse_integer<int>("1 2").has_value());
  EXPECT_FALSE(shell::parse_integer<unsigned>("-1").has_value());
}

TEST(ShellParseTest, EnforcesTypeRangeAndBounds) {
  EXPECT_EQ(shell::parse_integer<std::uint8_t>("255"), 255u);
  EXPECT_FALSE(shell::parse_integer<std::uint8_t>("256").has_value());
  EXPECT_EQ(shell::parse_integer<std::int8_t>("-128"), -128);
  EXPECT_FALSE(shell::parse_integer<std::int8_t>("-129").has_value());
  EXPECT_FALSE(shell::parse_integer<std::int8_t>("128").has_value());
  EXPECT_EQ(shell::parse_integer<std::int64_t>("-9223372036854775808"), INT64_MIN);
  EXPECT_FALSE(shell::parse_integer<std::int64_t>("9223372036854775808").has_value());
  EXPECT_EQ(shell::parse_integer<std::uint64_t>("18446744073709551615"), UINT64_MAX);
  EXPECT_FALSE(shell::parse_integer<std::uint64_t>("18446744073709551616").has_value());
  EXPECT_EQ(shell::parse_integer<int>("5", 0, 10), 5);
  EXPECT_FALSE(shell::parse_integer<int>("11", 0, 10).has_value());
  EXPECT_FALSE(shell::parse_integer<int>("-1", 0, 10).has_value());
}

TEST(ShellParseTest, Choices) {
  EXPECT_EQ(shell::parse_choice("on", {"off", "on"}), 1u);
  EXPECT_EQ(shell::parse_choice("off", {"off", "on"}), 0u);
  EXPECT_FALSE(shell::parse_choice("ON", {"off", "on"}).has_value());
}

TEST(ShellParseTest, InvalidValueMessage) {
  auto terminal = Terminal{};
  const auto out = io::OutputStream{[](void* ctx, std::string_view text) noexcept {
                                      static_cast<Terminal*>(ctx)->write(text);
                                    },
                                    &terminal};
  EXPECT_EQ(shell::invalid_value(out, "pin", "99", "0..29"), shell::kFail);
  EXPECT_EQ(terminal.text(), "Invalid value '99' for 'pin' (expected 0..29)\r\n");
}

// ---- Execution
// -------------------------------------------------------------------------------------------------------

TEST(ShellTest, RunsACommandWithItsArguments) {
  auto seen = std::vector<std::string>{};
  auto commands =
      shell::TupleRegistry{shell::Command{"led", "control the LED", "<on|off>", 1, 1, [&](shell::Args args) {
                                            seen.emplace_back(args[0]);
                                            return shell::kOk;
                                          }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  session.line("led on");
  session.line("led off");
  EXPECT_EQ(seen, (std::vector<std::string>{"on", "off"}));
}

TEST(ShellTest, PrintsThePromptAfterEveryLine) {
  auto commands = shell::TupleRegistry{shell::Command{"nop", "does nothing", "", 0, 0, [] {}}};
  auto sh = shell::Shell{commands};
  sh.set_prompt("mcu> ");
  auto session = Session{sh};

  sh.print_prompt(session.stream());
  session.line("nop");
  EXPECT_TRUE(session.terminal().contains("mcu> nop\r\nmcu> "));
}

TEST(ShellTest, AcceptsAllThreeHandlerShapes) {
  auto calls = 0;
  auto commands = shell::TupleRegistry{
      shell::Command{"a", "", "", 0, 0,
                     [&] {
                       ++calls;
                     }},
      shell::Command{"b", "", "", 0, 0,
                     [&](shell::Args) {
                       ++calls;
                     }},
      shell::Command{"c", "", "", 0, 0,
                     [&](shell::Args, io::OutputStream out) {
                       ++calls, out.write("c ran\r\n");
                     }},
  };
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("a", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("b", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("c", session.stream()), shell::kOk);
  EXPECT_EQ(calls, 3);
  EXPECT_TRUE(session.terminal().contains("c ran"));
}

TEST(ShellTest, CountsOnlyCommandsThatSucceed) {
  auto commands =
      shell::TupleRegistry{shell::Command{"ok", "", "", 0, 0, [] {}}, shell::Command{"fail", "", "", 0, 0, [] {
                                                                                       return 7;
                                                                                     }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  session.line("");
  session.line("\xffRP\x01");
  session.line("nonsense");
  session.line("fail");
  session.line("ok too many");
  EXPECT_EQ(sh.commands_succeeded(), 0u);
  session.line("ok");
  EXPECT_EQ(sh.commands_succeeded(), 1u);
}

TEST(ShellTest, ReturnsTheHandlersStatus) {
  auto commands = shell::TupleRegistry{shell::Command{"fail", "", "", 0, 0, [] {
                                                        return 7;
                                                      }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("fail", session.stream()), 7);
  EXPECT_EQ(sh.execute("", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("   # only a comment", session.stream()), shell::kOk);
}

TEST(ShellTest, UnknownCommandIsReported) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("frobnicate now", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("Unknown command 'frobnicate'"));
}

TEST(ShellTest, WrongArgumentCountPrintsUsageWithoutCallingTheHandler) {
  auto called = false;
  auto commands = shell::TupleRegistry{shell::Command{"md", "dump memory", "<addr> [count]", 1, 2, [&] {
                                                        called = true;
                                                      }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("md", session.stream()), shell::kUsage);
  EXPECT_EQ(sh.execute("md 1 2 3", session.stream()), shell::kUsage);
  EXPECT_FALSE(called);
  EXPECT_TRUE(session.terminal().contains("Usage: md <addr> [count]\r\n"));
  EXPECT_EQ(sh.execute("md 1", session.stream()), shell::kOk);
  EXPECT_TRUE(called);
}

TEST(ShellTest, HandlerReturningUsagePrintsTheUsageLine) {
  auto commands =
      shell::TupleRegistry{shell::Command{"led", "control the LED", "<on|off>", 1, 1, [](shell::Args args) {
                                            return args[0] == "on" || args[0] == "off" ? shell::kOk : shell::kUsage;
                                          }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("led maybe", session.stream()), shell::kUsage);
  EXPECT_TRUE(session.terminal().contains("Usage: led <on|off>"));
}

TEST(ShellTest, ArgumentsAreQuotedAndExpanded) {
  auto got = std::vector<std::string>{};
  auto commands = shell::TupleRegistry{shell::Command{"take", "", "", 0, 8, [&](shell::Args args) {
                                                        for (const auto arg : args) {
                                                          got.emplace_back(arg);
                                                        }
                                                      }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("set who world", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("take \"hello $who\" 'a  b' $who x\\ y", session.stream()), shell::kOk);
  EXPECT_EQ(got, (std::vector<std::string>{"hello world", "a  b", "world", "x y"}));
}

TEST(ShellTest, TokenizerErrorsAreReported) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("echo 'oops", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("Error: unterminated quote"));

  session.terminal().clear();
  EXPECT_EQ(sh.execute("echo 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("Error: too many arguments"));
}

// ---- Groups
// ----------------------------------------------------------------------------------------------------------

TEST(ShellGroupTest, DispatchesToSubcommands) {
  auto calls = std::vector<std::string>{};
  auto commands = shell::TupleRegistry{
      shell::Group{"i2c", "I2C tools",
                   shell::Command{"probe", "scan a bus", "<bus>", 1, 1,
                                  [&](shell::Args args) {
                                    calls.push_back("probe " + std::string{args[0]});
                                  }},
                   shell::Command{"read", "read bytes", "<addr> <count>", 2, 2, [&](shell::Args args) {
                                    calls.push_back("read " + std::string{args[0]} + " " + std::string{args[1]});
                                  }}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("i2c probe 0", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("i2c read 0x50 4", session.stream()), shell::kOk);
  EXPECT_EQ(calls, (std::vector<std::string>{"probe 0", "read 0x50 4"}));
}

TEST(ShellGroupTest, SubcommandArgumentCountsAreChecked) {
  auto commands = shell::TupleRegistry{
      shell::Group{"i2c", "I2C tools", shell::Command{"probe", "scan a bus", "<bus>", 1, 1, [] {}}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("i2c probe", session.stream()), shell::kUsage);
  EXPECT_TRUE(session.terminal().contains("Usage: i2c probe <bus>"));
}

TEST(ShellGroupTest, BareGroupAndUnknownSubcommandListTheChoices) {
  auto commands =
      shell::TupleRegistry{shell::Group{"i2c", "I2C tools", shell::Command{"probe", "scan a bus", "<bus>", 1, 1, [] {}},
                                        shell::Command{"read", "read bytes", "<a> <n>", 2, 2, [] {}}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("i2c", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("i2c - I2C tools"));
  EXPECT_TRUE(session.terminal().contains("Subcommands:"));
  EXPECT_TRUE(session.terminal().contains("probe - scan a bus"));
  EXPECT_TRUE(session.terminal().contains("read  - read bytes"));

  session.terminal().clear();
  EXPECT_EQ(sh.execute("i2c frob", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("Unknown subcommand 'frob'"));
  EXPECT_TRUE(session.terminal().contains("Subcommands:"));
}

TEST(ShellGroupTest, GroupsNest) {
  auto hit = std::string{};
  auto commands = shell::TupleRegistry{
      shell::Group{"sys", "system", shell::Group{"clock", "clock tools", shell::Command{"get", "show", "", 0, 0, [&] {
                                                                                          hit = "get";
                                                                                        }}}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("sys clock get", session.stream()), shell::kOk);
  EXPECT_EQ(hit, "get");
  EXPECT_EQ(sh.execute("help sys clock", session.stream()), shell::kOk);
  EXPECT_TRUE(session.terminal().contains("sys clock - clock tools"));
  EXPECT_TRUE(session.terminal().contains("get - show"));
}

// ---- Built-in commands
// -----------------------------------------------------------------------------------------------

TEST(ShellBuiltinTest, HelpListsCommandsAndBuiltins) {
  auto commands = shell::TupleRegistry{shell::Command{"led", "control the LED", "<on|off>", 1, 1, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("help", session.stream()), shell::kOk);
  EXPECT_TRUE(session.terminal().contains("Commands:\r\n"));
  EXPECT_TRUE(session.terminal().contains("led      - control the LED"));
  EXPECT_TRUE(session.terminal().contains("help     - list commands"));
  EXPECT_TRUE(session.terminal().contains("printenv - show environment variables"));

  session.terminal().clear();
  EXPECT_EQ(sh.execute("?", session.stream()), shell::kOk);
  EXPECT_TRUE(session.terminal().contains("Commands:"));
}

TEST(ShellBuiltinTest, HelpForOneCommand) {
  auto commands = shell::TupleRegistry{shell::Command{"led", "control the LED", "<on|off>", 1, 1, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("help led", session.stream()), shell::kOk);
  EXPECT_EQ(session.terminal().text(), "led - control the LED\r\nUsage: led <on|off>\r\n");

  session.terminal().clear();
  EXPECT_EQ(sh.execute("help nope", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("No help for 'nope'"));
}

TEST(ShellBuiltinTest, EnvironmentCommands) {
  auto sh = shell::Shell{};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("set baud 115200", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("set mode \"fast mode\"", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("printenv", session.stream()), shell::kOk);
  EXPECT_EQ(session.terminal().text(), "baud=115200\r\nmode=fast mode\r\n");

  session.terminal().clear();
  EXPECT_EQ(sh.execute("printenv baud", session.stream()), shell::kOk);
  EXPECT_EQ(session.terminal().text(), "115200\r\n");

  EXPECT_EQ(sh.execute("unset baud", session.stream()), shell::kOk);
  session.terminal().clear();
  EXPECT_EQ(sh.execute("printenv baud", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("\"baud\" not defined"));
  EXPECT_FALSE(sh.env().contains("baud"));
}

TEST(ShellBuiltinTest, SetReportsErrors) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("set bad-name 1", session.stream()), shell::kFail);
  EXPECT_TRUE(session.terminal().contains("invalid variable name"));
}

TEST(ShellBuiltinTest, EchoJoinsArgumentsWithSpaces) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("echo hello   there 'x y'", session.stream()), shell::kOk);
  EXPECT_EQ(session.terminal().text(), "hello there x y\r\n");
}

TEST(ShellBuiltinTest, HistoryListsTypedLines) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  session.line("echo one");
  session.line("echo two");
  session.terminal().clear();
  session.line("history");
  EXPECT_TRUE(session.terminal().contains("   1  echo one\r\n"));
  EXPECT_TRUE(session.terminal().contains("   2  echo two\r\n"));
  EXPECT_TRUE(session.terminal().contains("   3  history\r\n"));
}

TEST(ShellBuiltinTest, RegistryCommandsOverrideBuiltinsAndEarlierRegistriesWin) {
  auto first =
      shell::TupleRegistry{shell::Command{"echo", "custom echo", "", 0, 255, [](shell::Args, io::OutputStream out) {
                                            out.write("first\r\n");
                                          }}};
  auto second = shell::TupleRegistry{shell::Command{"echo", "second echo", "", 0, 255,
                                                    [](shell::Args, io::OutputStream out) {
                                                      out.write("second\r\n");
                                                    }},
                                     shell::Command{"only2", "", "", 0, 0, [](shell::Args, io::OutputStream out) {
                                                      out.write("only2\r\n");
                                                    }}};
  auto sh = shell::Shell{first, second};
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("echo", session.stream()), shell::kOk);
  EXPECT_EQ(sh.execute("only2", session.stream()), shell::kOk);
  EXPECT_EQ(session.terminal().text(), "first\r\nonly2\r\n");

  session.terminal().clear();
  EXPECT_EQ(sh.execute("help", session.stream()), shell::kOk);
  const auto& text = session.terminal().text();
  EXPECT_NE(text.find("custom echo"), std::string::npos);
  EXPECT_EQ(text.find("second echo"), std::string::npos);  // shadowed entries are not listed
  EXPECT_EQ(text.find("print the arguments"), std::string::npos);
}

// ---- Line editing, history and completion through the shell -------------------------------------------------------

TEST(ShellInteractiveTest, UpAndDownBrowseHistoryAndRestoreTheTypedLine) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  session.line("echo first");
  session.line("echo second");

  session.type("ec");
  session.type(kUp);
  EXPECT_EQ(sh.editor().line(), "echo second");
  session.type(kUp);
  EXPECT_EQ(sh.editor().line(), "echo first");
  session.type(kUp);  // already at the oldest
  EXPECT_EQ(sh.editor().line(), "echo first");
  session.type(kDown);
  EXPECT_EQ(sh.editor().line(), "echo second");
  session.type(kDown);
  EXPECT_EQ(sh.editor().line(), "ec");  // what was being typed comes back
  session.type(kDown);
  EXPECT_EQ(sh.editor().line(), "ec");
}

TEST(ShellInteractiveTest, RunningAHistoryEntryAgain) {
  auto count = 0;
  auto commands = shell::TupleRegistry{shell::Command{"tick", "", "", 0, 0, [&] {
                                                        ++count;
                                                      }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.line("tick");
  session.type(kUp);
  session.type("\r");
  EXPECT_EQ(count, 2);
}

TEST(ShellInteractiveTest, CtrlCAbandonsTheLineAndShowsANewPrompt) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  session.type("echo abc");
  session.type("\x03");
  EXPECT_TRUE(session.terminal().contains("^C\r\n> "));
  EXPECT_EQ(sh.editor().line(), "");
}

TEST(ShellInteractiveTest, TabCompletesAUniqueCommandAndAddsASpace) {
  auto commands = shell::TupleRegistry{shell::Command{"reboot", "", "", 0, 0, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.type("reb\t");
  EXPECT_EQ(sh.editor().line(), "reboot ");
}

TEST(ShellInteractiveTest, TabInsertsTheCommonPrefixThenListsCandidates) {
  auto commands =
      shell::TupleRegistry{shell::Command{"gpio", "", "", 0, 0, [] {}}, shell::Command{"gpiod", "", "", 0, 0, [] {}},
                           shell::Command{"gpset", "", "", 0, 0, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  session.type("g\t");
  EXPECT_EQ(sh.editor().line(), "gp");  // common prefix of all three

  session.terminal().clear();
  session.type("\t");  // nothing more to add: candidates are listed
  EXPECT_TRUE(session.terminal().contains("gpio"));
  EXPECT_TRUE(session.terminal().contains("gpiod"));
  EXPECT_TRUE(session.terminal().contains("gpset"));
  EXPECT_TRUE(session.terminal().contains("> gp"));  // prompt and line are redrawn
  EXPECT_EQ(sh.editor().line(), "gp");

  session.type("i\t");
  EXPECT_EQ(sh.editor().line(), "gpio");  // "gpio" and "gpiod" share "gpio"; no further progress is possible
}

TEST(ShellInteractiveTest, TabOnAnEmptyLineListsEverything) {
  auto commands = shell::TupleRegistry{shell::Command{"led", "", "", 0, 0, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.type("\t");
  EXPECT_TRUE(session.terminal().contains("led"));
  EXPECT_TRUE(session.terminal().contains("help"));
  EXPECT_TRUE(session.terminal().contains("printenv"));
}

TEST(ShellInteractiveTest, TabCompletesSubcommands) {
  auto commands = shell::TupleRegistry{shell::Group{"i2c", "", shell::Command{"probe", "", "", 0, 0, [] {}},
                                                    shell::Command{"read", "", "", 0, 0, [] {}}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.type("i2c pr\t");
  EXPECT_EQ(sh.editor().line(), "i2c probe ");
}

TEST(ShellInteractiveTest, TabWithNoMatchOrAFreeFormArgumentRingsTheBell) {
  auto commands = shell::TupleRegistry{shell::Command{"led", "", "<pin>", 1, 1, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  session.type("zzz\t");
  EXPECT_EQ(sh.editor().line(), "zzz");
  session.type("\x15led \t");  // Ctrl-U, then an argument position
  EXPECT_EQ(sh.editor().line(), "led ");
  EXPECT_NE(session.terminal().text().find('\a'), std::string::npos);
}

TEST(ShellInteractiveTest, TabCompletesAtTheCursorNotJustAtTheEnd) {
  auto commands = shell::TupleRegistry{shell::Command{"reboot", "", "", 0, 0, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.type("reb tail");
  for (auto i = 0; i < 5; ++i) {
    session.type(kLeft);
  }
  session.type("\t");
  EXPECT_EQ(sh.editor().line(), "reboot  tail");
}

TEST(ShellCompletionTest, CompletesArgumentsFromTheUsageChoices) {
  auto commands = shell::TupleRegistry{shell::Command{"led", "", "<on|off|toggle>", 1, 1, [] {}},
                                       shell::Command{"gpio", "", "<pin> [in|out] [<n>|all]", 1, 3, [] {}},
                                       shell::Group{"sys", "", shell::Command{"clock", "", "<get|set>", 1, 1, [] {}}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  const auto completes = [&](std::string_view typed) {
    session.type("\x15");
    session.type(typed);
    session.type("\t");
    return std::string{sh.editor().line()};
  };

  EXPECT_EQ(completes("led t"), "led toggle ");
  session.terminal().clear();
  EXPECT_EQ(completes("led "), "led ") << "the three choices share nothing, so they are listed";
  EXPECT_TRUE(session.terminal().contains("toggle"));
  EXPECT_EQ(completes("led o"), "led o");
  EXPECT_EQ(completes("led of"), "led off ");
  EXPECT_EQ(completes("led on "), "led on ") << "there is no second argument";
  EXPECT_EQ(completes("gpio 3 o"), "gpio 3 out ");
  EXPECT_EQ(completes("gpio "), "gpio ") << "<pin> has no choices";
  EXPECT_EQ(completes("gpio 3 in "), "gpio 3 in all ") << "the placeholder <n> is not offered";
  EXPECT_EQ(completes("sys clock g"), "sys clock get ");
}

TEST(ShellCompletionTest, UsageChoicesStopAtTheFirstLine) {
  auto offered = std::string{};
  const auto collect = [&](std::string_view choice) {
    offered.append(choice).append(",");
  };

  shell::detail::for_each_usage_choice("<addr>\r\n  a|b", 1u, collect);
  shell::detail::for_each_usage_choice("[args...]", 0u, collect);
  shell::detail::for_each_usage_choice("[command [a|b]]", 0u, collect);
  shell::detail::for_each_usage_choice("", 0u, collect);
  EXPECT_EQ(offered, "");

  shell::detail::for_each_usage_choice("[<up|down>]", 0u, collect);
  EXPECT_EQ(offered, "up,down,");
}

TEST(ShellCompletionTest, UsageChoicesSkipWhatCannotBeTypedAsItStands) {
  const auto choices = [](std::string_view usage, std::size_t index) {
    auto offered = std::string{};
    shell::detail::for_each_usage_choice(usage, index, [&](std::string_view choice) {
      offered.append(choice).append(",");
    });
    return offered;
  };

  EXPECT_EQ(choices("<n>|all|<m>", 0u), "all,");
  EXPECT_EQ(choices("<on|off>|<n>", 0u), "");
  EXPECT_EQ(choices("[a|b]|[c|d]", 0u), "");
  EXPECT_EQ(choices("{on|off}", 0u), "");
  EXPECT_EQ(choices("(on|off)", 0u), "");
  EXPECT_EQ(choices("<on | off>", 0u), "");
  EXPECT_EQ(choices("<pin>\t<in|out>", 0u), "");
  EXPECT_EQ(choices("<pin>\t<in|out>", 1u), "in,out,");
  EXPECT_EQ(choices("<a|b", 0u), "");
  EXPECT_EQ(choices("a> <c|d>", 0u), "");
  EXPECT_EQ(choices("a> <c|d>", 1u), "");
  EXPECT_EQ(choices("<", 0u), "");
  EXPECT_EQ(choices("|", 0u), "");
}

TEST(ShellCompletionTest, ArgumentPositionsFollowTheTokenizer) {
  auto commands = shell::TupleRegistry{shell::Command{"gpio", "", "<pin> [in|out] [x|y]", 1, 3, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  const auto completes = [&](std::string_view typed) {
    session.type("\x15");
    session.type(typed);
    session.type("\t");
    return std::string{sh.editor().line()};
  };

  EXPECT_EQ(completes("gpio   3   o"), "gpio   3   out ");
  EXPECT_EQ(completes("gpio \"3 4\" o"), "gpio \"3 4\" out ");
  EXPECT_EQ(completes("gpio 3\\ 4 o"), "gpio 3\\ 4 out ");
  EXPECT_EQ(completes("gpio $nope 3 o"), "gpio $nope 3 out ");

  // Inside quotes, after an escaped blank and in a comment there is nothing to complete.
  for (const auto typed : {"gpio \"3 o", "gpio '3 o", "gpio 3\\ o", "gpio 3 # o"}) {
    session.terminal().clear();
    EXPECT_EQ(completes(typed), typed);
    EXPECT_NE(session.terminal().text().find('\a'), std::string::npos) << typed;
  }
}

TEST(ShellCompletionTest, CompletionStopsAtTheEndOfTheLineBuffer) {
  auto commands = shell::TupleRegistry{shell::Command{"led", "", "<toggle|on>", 1, 1, [] {}}};
  auto sh = shell::make_shell<shell::Config{.line_bytes = 8u}>(commands);
  auto session = Session{sh};
  session.type("led to\t");
  EXPECT_EQ(sh.editor().line(), "led togg");
}

TEST(ShellCompletionTest, BuiltInsCompleteCommandAndVariableNames) {
  auto commands = shell::TupleRegistry{shell::Group{"i2c", "", shell::Command{"probe", "", "", 0, 0, [] {}}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.line("set speed 100");
  const auto completes = [&](std::string_view typed) {
    session.type("\x15");
    session.type(typed);
    session.type("\t");
    return std::string{sh.editor().line()};
  };

  EXPECT_EQ(completes("help i"), "help i2c ");
  EXPECT_EQ(completes("help i2c p"), "help i2c probe ");
  EXPECT_EQ(completes("? i"), "? i2c ");
  EXPECT_EQ(completes("set sp"), "set speed ");
  EXPECT_EQ(completes("unset sp"), "unset speed ");
  EXPECT_EQ(completes("printenv "), "printenv speed ");
  EXPECT_EQ(completes("set speed "), "set speed ") << "the value is free text";
}

TEST(ShellCompletionTest, ARegistryCommandReplacingABuiltInUsesItsOwnUsage) {
  auto commands = shell::TupleRegistry{shell::Command{"unset", "", "<all|one>", 1, 1, [] {}}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  session.type("unset a\t");
  EXPECT_EQ(sh.editor().line(), "unset all ");
}

TEST(ShellCompletionTest, TabWhileACommandRunsLeavesItsArgumentsAlone) {
  auto feed_tab = std::function<void()>{};
  auto seen = std::string{};
  auto commands = shell::TupleRegistry{shell::Command{"run", "", "<x|y>", 1, 1, [&](shell::Args args) {
                                                        feed_tab();
                                                        seen = std::string{args[0]};
                                                      }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  feed_tab = [&] {
    session.terminal().clear();
    session.type("\t");
  };

  session.line("run hello");
  EXPECT_EQ(seen, "hello");
  EXPECT_NE(session.terminal().text().find('\a'), std::string::npos);
}

// ---- Polling
// ---------------------------------------------------------------------------------------------------------

TEST(ShellPollTest, DrainsASourceIntoASink) {
  auto ran = 0;
  auto commands = shell::TupleRegistry{shell::Command{"go", "", "", 0, 0, [&] {
                                                        ++ran;
                                                      }}};
  auto sh = shell::Shell{commands};
  auto source = FakeSource{"go\rgo\r\nxx\x03"};
  auto sink = io::BufferSink<256>{};

  EXPECT_EQ(sh.poll(source, sink), 10u);
  EXPECT_EQ(ran, 2);
  EXPECT_TRUE(sink.view().ends_with("^C\r\n> "));
}

TEST(ShellConfigTest, MakeShellAppliesTheConfiguration) {
  auto sh = shell::make_shell<shell::Config{
      .line_bytes = 8, .scratch_bytes = 16, .max_args = 2, .history_entries = 2, .env_slots = 2}>();
  auto session = Session{sh};
  session.type("123456789");
  EXPECT_EQ(sh.editor().line(), "12345678");  // line_bytes = 8
  EXPECT_EQ(sh.editor().capacity(), 8u);
  EXPECT_EQ(sh.history().capacity(), 2u);
  EXPECT_EQ(sh.env().capacity(), 2u);

  session.type("\x15");
  EXPECT_EQ(sh.execute("echo a b", session.stream()), shell::kFail);  // max_args = 2: "echo a b" has three words
  EXPECT_TRUE(session.terminal().contains("too many arguments"));
}

// ---- Regressions found in review ------------------------------------------------------------------------------------

TEST(ShellInteractiveTest, CtrlCWhileBrowsingHistoryEndsTheBrowsing) {
  auto sh = shell::Shell{};
  auto session = Session{sh};
  session.line("echo 1");
  session.line("echo 2");

  session.type(kUp);
  EXPECT_EQ(sh.editor().line(), "echo 2");
  session.type("\x03");  // Ctrl-C: the line is abandoned and so is the browsing
  EXPECT_FALSE(sh.history().browsing());

  session.type("xyz");
  session.type(kUp);
  EXPECT_EQ(sh.editor().line(), "echo 2");  // the newest entry, not the one before it
  session.type(kDown);
  EXPECT_EQ(sh.editor().line(), "xyz");  // and what was typed comes back
}

TEST(ShellTest, AHandlerCannotRunAnotherLine) {
  auto sh_ptr = static_cast<shell::ShellBase*>(nullptr);
  auto inner_status = 0;
  auto inner_args = std::vector<std::string>{};
  auto commands =
      shell::TupleRegistry{shell::Command{"outer", "", "", 0, 3, [&](shell::Args args, io::OutputStream out) {
                                            inner_status =
                                                sh_ptr->execute("echo nested", out);  // refused: would reuse our tokens
                                            for (const auto arg : args) {
                                              inner_args.emplace_back(arg);  // still intact afterwards
                                            }
                                          }}};
  auto sh = shell::Shell{commands};
  sh_ptr = &sh;
  auto session = Session{sh};

  EXPECT_EQ(sh.execute("outer one two three", session.stream()), shell::kOk);
  EXPECT_EQ(inner_status, shell::kFail);
  EXPECT_EQ(inner_args, (std::vector<std::string>{"one", "two", "three"}));
  EXPECT_TRUE(session.terminal().contains("cannot run another line"));

  // The guard is released afterwards.
  session.terminal().clear();
  EXPECT_EQ(sh.execute("echo ok", session.stream()), shell::kOk);
  EXPECT_EQ(session.terminal().text(), "ok\r\n");
}

TEST(ShellTest, AnUnsetVariableAsAWholeWordIsDropped) {
  auto got = std::vector<std::string>{};
  auto commands = shell::TupleRegistry{shell::Command{"take", "", "", 0, 8, [&](shell::Args args) {
                                                        for (const auto arg : args) {
                                                          got.emplace_back(arg);
                                                        }
                                                      }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};
  EXPECT_EQ(sh.execute("take a $NOPE b \"$NOPE\"", session.stream()), shell::kOk);
  EXPECT_EQ(got, (std::vector<std::string>{"a", "b", ""}));

  // `$NOPE` as the command word leaves nothing to run.
  EXPECT_EQ(sh.execute("$NOPE", session.stream()), shell::kOk);
}

TEST(ShellInteractiveTest, TabInsideAWordInsertsAtTheCursorAndKeepsTheRest) {
  auto sh = shell::Shell{};  // the built-in `printenv` is the only command starting with "prin"
  auto session = Session{sh};
  session.type("printenv");
  for (auto i = 0; i < 4; ++i) {
    session.type(kLeft);  // cursor between "prin" and "tenv"
  }
  session.type("\t");
  // Completion works on the text before the cursor ("prin"); the text after it is left alone, as readline does.
  EXPECT_EQ(sh.editor().line(), "printenv tenv");
}

TEST(ShellConfigTest, DefaultShellFitsTheDocumentedFootprint) {
  // The numbers in docs/shell.md are for a 32-bit target; here only check the storage scales with the Config.
  constexpr auto small = shell::Config{.line_bytes = 16,
                                       .scratch_bytes = 32,
                                       .max_args = 4,
                                       .history_bytes = 32,
                                       .history_entries = 2,
                                       .env_slots = 2,
                                       .env_bytes = 32};
  auto a = shell::make_shell<small>();
  auto b = shell::Shell{};
  EXPECT_LT(sizeof(a), sizeof(b));
}

namespace {

TEST(ShellTest, ResetLineDropsAHalfTypedLineAndAHalfReceivedEscapeSequence) {
  auto seen = std::vector<std::string>{};
  auto commands =
      shell::TupleRegistry{shell::Command{"led", "control the LED", "<on|off>", 1, 1, [&](shell::Args args) {
                                            seen.emplace_back(args[0]);
                                            return shell::kOk;
                                          }}};
  auto sh = shell::Shell{commands};
  auto session = Session{sh};

  // The previous terminal left "junk" typed and an unfinished ESC [ sequence behind.
  session.type("junk\x1b[");
  sh.reset_line();
  session.line("led on");

  EXPECT_EQ(seen, (std::vector<std::string>{"on"}));
  EXPECT_FALSE(session.terminal().contains("Unknown command"));
}

}  // namespace
