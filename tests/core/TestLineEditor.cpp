#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "consulate/shell/LineEditor.hpp"

using namespace consulate;
using shell::LineEvent;

namespace {

// Minimal VT100-ish screen: one row, overwrite mode, understands \b \r \n and ignores the bell. Used to prove that the
// editor's echo leaves the terminal showing exactly the line (and the cursor where the editor thinks it is).
class Screen {
 public:
  void write(std::string_view text) {
    for (const char ch : text) {
      switch (ch) {
        case '\b':
          if (cursor_ > 0u) {
            --cursor_;
          }
          break;
        case '\r':
          cursor_ = 0u;
          break;
        case '\n':
          rows_.push_back(row());
          row_.clear();
          cursor_ = 0u;
          break;
        case '\a':
          ++bells_;
          break;
        default:
          if (cursor_ >= row_.size()) {
            row_.resize(cursor_ + 1u, ' ');
          }
          row_[cursor_++] = ch;
          break;
      }
    }
  }

  [[nodiscard]] std::string row() const {
    auto text = row_;
    while (!text.empty() && text.back() == ' ') {
      text.pop_back();
    }
    return text;
  }
  [[nodiscard]] std::size_t cursor() const { return cursor_; }
  [[nodiscard]] int bells() const { return bells_; }
  [[nodiscard]] const std::vector<std::string>& finished_rows() const { return rows_; }

 private:
  std::string row_;
  std::size_t cursor_ = 0u;
  int bells_ = 0;
  std::vector<std::string> rows_;
};

io::OutputStream stream_for(Screen& screen) {
  return io::OutputStream{[](void* ctx, std::string_view text) noexcept {
                            static_cast<Screen*>(ctx)->write(text);
                          },
                          &screen};
}

struct Rig {
  shell::LineEditor<16> editor;
  Screen screen;
  std::vector<LineEvent> events;
  std::vector<std::string> lines;

  LineEvent feed(std::uint8_t byte) {
    const auto event = editor.feed(byte, stream_for(screen));
    if (event != LineEvent::None) {
      events.push_back(event);
    }
    if (event == LineEvent::Line) {
      lines.emplace_back(editor.line());
    }
    return event;
  }

  void type(std::string_view text) {
    for (const char ch : text) {
      feed(static_cast<std::uint8_t>(ch));
    }
  }

  // The terminal must agree with the editor about both the text and the cursor.
  void expect_in_sync(std::string_view expected_line, std::size_t expected_cursor) {
    EXPECT_EQ(editor.line(), expected_line);
    EXPECT_EQ(editor.cursor(), expected_cursor);
    auto visible = std::string{expected_line};  // Screen::row() cannot see trailing blanks
    while (!visible.empty() && visible.back() == ' ') {
      visible.pop_back();
    }
    EXPECT_EQ(screen.row(), visible);
    EXPECT_EQ(screen.cursor(), expected_cursor);
  }
};

constexpr auto kUp = "\x1b[A";
constexpr auto kDown = "\x1b[B";
constexpr auto kRight = "\x1b[C";
constexpr auto kLeft = "\x1b[D";
constexpr auto kHome = "\x1b[H";
constexpr auto kEnd = "\x1b[F";
constexpr auto kDelete = "\x1b[3~";

}  // namespace

TEST(LineEditorTest, TypingEchoesAndBuildsTheLine) {
  auto rig = Rig{};
  rig.type("led on");
  rig.expect_in_sync("led on", 6u);
  EXPECT_TRUE(rig.events.empty());
}

TEST(LineEditorTest, EnterCompletesTheLineAndEchoesNewline) {
  auto rig = Rig{};
  rig.type("md 10");
  EXPECT_EQ(rig.feed('\r'), LineEvent::Line);
  EXPECT_EQ(rig.lines, (std::vector<std::string>{"md 10"}));
  EXPECT_EQ(rig.screen.finished_rows(), (std::vector<std::string>{"md 10"}));
}

TEST(LineEditorTest, LineIsClearedByTheNextByte) {
  auto rig = Rig{};
  rig.type("a\r");
  EXPECT_EQ(rig.editor.line(), "a");  // still readable right after the event
  rig.type("b");
  rig.expect_in_sync("b", 1u);
}

TEST(LineEditorTest, CrLfCountsAsOneEnter) {
  auto rig = Rig{};
  rig.type("a\r\nb\r\n");
  EXPECT_EQ(rig.lines, (std::vector<std::string>{"a", "b"}));
  rig.type("c\n");
  EXPECT_EQ(rig.lines, (std::vector<std::string>{"a", "b", "c"}));
}

TEST(LineEditorTest, CrLfSurvivesAnExplicitResetBetweenTheTwoBytes) {
  auto rig = Rig{};
  rig.type("a\r");
  rig.editor.reset();  // the shell printing its prompt
  rig.feed('\n');
  EXPECT_EQ(rig.lines.size(), 1u);
}

TEST(LineEditorTest, EmptyLineIsStillALine) {
  auto rig = Rig{};
  EXPECT_EQ(rig.feed('\r'), LineEvent::Line);
  EXPECT_EQ(rig.lines, (std::vector<std::string>{""}));
}

TEST(LineEditorTest, BackspaceAndDelErase) {
  auto rig = Rig{};
  rig.type("abc");
  rig.feed(0x7F);
  rig.expect_in_sync("ab", 2u);
  rig.feed(0x08);
  rig.expect_in_sync("a", 1u);
  rig.feed(0x08);
  rig.feed(0x08);  // already empty: nothing happens
  rig.expect_in_sync("", 0u);
}

TEST(LineEditorTest, ArrowsMoveTheCursorAndInsertionHappensThere) {
  auto rig = Rig{};
  rig.type("ac");
  rig.type(kLeft);
  rig.expect_in_sync("ac", 1u);
  rig.type("b");
  rig.expect_in_sync("abc", 2u);
  rig.type(kRight);
  rig.expect_in_sync("abc", 3u);
  rig.type(kRight);  // already at the end
  rig.expect_in_sync("abc", 3u);
  rig.type(kHome);
  rig.expect_in_sync("abc", 0u);
  rig.type(kLeft);  // already at the start
  rig.expect_in_sync("abc", 0u);
  rig.type("_");
  rig.expect_in_sync("_abc", 1u);
  rig.type(kEnd);
  rig.expect_in_sync("_abc", 4u);
}

TEST(LineEditorTest, BackspaceInTheMiddlePullsTheTailLeft) {
  auto rig = Rig{};
  rig.type("abcd");
  rig.type(kLeft);
  rig.type(kLeft);
  rig.feed(0x7F);
  rig.expect_in_sync("acd", 1u);
}

TEST(LineEditorTest, DeleteKeyRemovesTheCharacterUnderTheCursor) {
  auto rig = Rig{};
  rig.type("abcd");
  rig.type(kHome);
  rig.type(kDelete);
  rig.expect_in_sync("bcd", 0u);
  rig.type(kEnd);
  rig.type(kDelete);  // nothing under the cursor
  rig.expect_in_sync("bcd", 3u);
}

TEST(LineEditorTest, HomeAndEndAlternateEncodings) {
  auto rig = Rig{};
  rig.type("abc");
  rig.type("\x1b[1~");
  rig.expect_in_sync("abc", 0u);
  rig.type("\x1b[4~");
  rig.expect_in_sync("abc", 3u);
  rig.type("\x1bOH");
  rig.expect_in_sync("abc", 0u);
  rig.type("\x1bOF");
  rig.expect_in_sync("abc", 3u);
  rig.type("\x1b[7~");
  rig.expect_in_sync("abc", 0u);
  rig.type("\x1b[8~");
  rig.expect_in_sync("abc", 3u);
}

TEST(LineEditorTest, ModifiedArrowsStillMove) {
  auto rig = Rig{};
  rig.type("abc");
  rig.type("\x1b[1;5D");  // Ctrl-Left
  rig.expect_in_sync("abc", 2u);
}

TEST(LineEditorTest, ControlKeyEditing) {
  auto rig = Rig{};
  rig.type("abcd");
  rig.feed(0x01);  // Ctrl-A
  rig.expect_in_sync("abcd", 0u);
  rig.feed(0x06);  // Ctrl-F
  rig.expect_in_sync("abcd", 1u);
  rig.feed(0x05);  // Ctrl-E
  rig.expect_in_sync("abcd", 4u);
  rig.feed(0x02);  // Ctrl-B
  rig.expect_in_sync("abcd", 3u);
}

TEST(LineEditorTest, CtrlUKillsTheWholeLine) {
  auto rig = Rig{};
  rig.type("abcdef");
  rig.type(kLeft);
  rig.type(kLeft);
  rig.feed(0x15);
  rig.expect_in_sync("", 0u);
}

TEST(LineEditorTest, CtrlKKillsToTheEnd) {
  auto rig = Rig{};
  rig.type("abcdef");
  rig.type(kLeft);
  rig.type(kLeft);
  rig.feed(0x0B);
  rig.expect_in_sync("abcd", 4u);
}

TEST(LineEditorTest, CtrlWKillsThePreviousWord) {
  auto rig = Rig{};
  rig.type("md 0x1000  ");
  rig.feed(0x17);
  rig.expect_in_sync("md ", 3u);
  rig.feed(0x17);
  rig.expect_in_sync("", 0u);
  rig.feed(0x17);  // nothing left
  rig.expect_in_sync("", 0u);
}

TEST(LineEditorTest, CtrlWInTheMiddleKeepsTheTail) {
  auto rig = Rig{};
  rig.type("one two three");
  for (auto i = 0; i < 5; ++i) {
    rig.type(kLeft);
  }
  rig.feed(0x17);  // cursor is after "one two "
  rig.expect_in_sync("one three", 4u);
}

TEST(LineEditorTest, CtrlCCancelsAndEchoesCaret) {
  auto rig = Rig{};
  rig.type("abc");
  EXPECT_EQ(rig.feed(0x03), LineEvent::Cancel);
  EXPECT_EQ(rig.editor.line(), "");
  EXPECT_EQ(rig.screen.finished_rows(), (std::vector<std::string>{"abc^C"}));
}

TEST(LineEditorTest, TabAndHistoryKeysAreReportedAsEvents) {
  auto rig = Rig{};
  rig.type("ab");
  EXPECT_EQ(rig.feed('\t'), LineEvent::Complete);
  rig.type(kUp);
  rig.type(kDown);
  rig.feed(0x10);
  rig.feed(0x0E);
  EXPECT_EQ(rig.events, (std::vector<LineEvent>{LineEvent::Complete, LineEvent::HistoryPrev, LineEvent::HistoryNext,
                                                LineEvent::HistoryPrev, LineEvent::HistoryNext}));
  rig.expect_in_sync("ab", 2u);  // events change nothing by themselves
}

TEST(LineEditorTest, FullLineRingsTheBellAndDropsTheCharacter) {
  auto rig = Rig{};
  rig.type("0123456789abcdef");  // exactly 16
  rig.expect_in_sync("0123456789abcdef", 16u);
  EXPECT_EQ(rig.screen.bells(), 0);
  rig.type("X");
  rig.expect_in_sync("0123456789abcdef", 16u);
  EXPECT_EQ(rig.screen.bells(), 1);
}

TEST(LineEditorTest, NonPrintableAndHighBytesAreIgnored) {
  auto rig = Rig{};
  rig.feed(0x00);
  rig.feed(0x07);
  rig.feed(0x80);
  rig.feed(0xC3);
  rig.feed(0xFF);
  rig.type("a");
  rig.expect_in_sync("a", 1u);
  EXPECT_EQ(rig.screen.bells(), 0);
}

TEST(LineEditorTest, UnknownEscapeSequencesAreSwallowed) {
  auto rig = Rig{};
  rig.type("ab");
  rig.type("\x1b[15~");  // F5
  rig.type("\x1b[Z");    // Shift-Tab
  rig.type("\x1b[2;3~");
  rig.expect_in_sync("ab", 2u);
  EXPECT_TRUE(rig.events.empty());
}

TEST(LineEditorTest, GarbageAfterEscapeResyncs) {
  auto rig = Rig{};
  rig.type("ab");
  rig.type("\x1bx");  // ESC then an ordinary byte: the byte is typed
  rig.expect_in_sync("abx", 3u);
  rig.type("\x1b");
  rig.type("\x1b");  // ESC ESC: the second starts a new sequence
  rig.type("[D");
  rig.expect_in_sync("abx", 2u);
}

TEST(LineEditorTest, ControlCharacterInsideSequenceAbortsItAndIsHandled) {
  auto rig = Rig{};
  rig.type("ab");
  rig.type("\x1b[");
  EXPECT_EQ(rig.feed('\r'), LineEvent::Line);  // Enter still works mid-sequence
  EXPECT_EQ(rig.lines, (std::vector<std::string>{"ab"}));
  rig.type("c\x1b[");
  EXPECT_EQ(rig.feed(0x03), LineEvent::Cancel);
}

TEST(LineEditorTest, HugeParameterIsTreatedAsNoise) {
  auto rig = Rig{};
  rig.type("ab");
  rig.type("\x1b[99999999999~");
  rig.expect_in_sync("ab", 2u);
  rig.type("c");  // the editor is not stuck in the sequence
  rig.expect_in_sync("abc", 3u);
}

TEST(LineEditorTest, ReplaceRedrawsWithLongerShorterAndEqualText) {
  auto rig = Rig{};
  rig.type("abc");
  rig.editor.replace("a much longer line", stream_for(rig.screen));
  rig.expect_in_sync("a much longer li", 16u);  // truncated to the 16-byte capacity

  rig.editor.replace("hi", stream_for(rig.screen));
  rig.expect_in_sync("hi", 2u);

  rig.type(kLeft);
  rig.editor.replace("xy", stream_for(rig.screen));  // cursor was mid-line
  rig.expect_in_sync("xy", 2u);

  rig.editor.replace("", stream_for(rig.screen));
  rig.expect_in_sync("", 0u);
}

TEST(LineEditorTest, InsertAddsTextAtTheCursorAndReportsHowMuchFit) {
  auto rig = Rig{};
  rig.type("led ");
  rig.type("\x1b[D");
  EXPECT_EQ(rig.editor.insert("on", stream_for(rig.screen)), 2u);
  rig.expect_in_sync("ledon ", 5u);

  auto full = Rig{};
  full.type("0123456789abcd");
  EXPECT_EQ(full.editor.insert("XYZ", stream_for(full.screen)), 2u);
  full.expect_in_sync("0123456789abcdXY", 16u);
}

TEST(LineEditorTest, StashSavesTheTypedLineForHistoryBrowsing) {
  auto rig = Rig{};
  rig.type("par");
  rig.editor.stash();
  rig.editor.replace("older command", stream_for(rig.screen));
  rig.expect_in_sync("older command", 13u);
  rig.editor.replace(rig.editor.stashed(), stream_for(rig.screen));
  rig.expect_in_sync("par", 3u);
}

TEST(LineEditorTest, RedrawRepaintsAfterOutputInBetween) {
  auto rig = Rig{};
  rig.type("abcd");
  rig.type(kLeft);
  rig.screen.write("\r\n");  // e.g. the candidate list was printed, then the prompt
  rig.screen.write("> ");
  rig.editor.redraw(stream_for(rig.screen));
  EXPECT_EQ(rig.screen.row(), "> abcd");
  EXPECT_EQ(rig.screen.cursor(), 2u + 3u);
}

TEST(LineEditorTest, ResetClearsWithoutEcho) {
  auto rig = Rig{};
  rig.type("abc");
  rig.editor.reset();
  EXPECT_EQ(rig.editor.line(), "");
  EXPECT_EQ(rig.editor.cursor(), 0u);
}

TEST(LineEditorTest, CanBeConstructedInAConstantExpression) {
  constexpr auto constructed = [] {
    auto editor = shell::LineEditor<8>{};
    (void)editor;
    return true;
  }();
  static_assert(constructed);
  EXPECT_TRUE(constructed);
}

TEST(LineEditorTest, EscapeInsideSequenceRestartsIt) {
  auto rig = Rig{};
  rig.type("abc");
  rig.type("\x1b[1\x1b[D");  // the second ESC abandons "ESC [ 1" and begins a fresh Left-arrow sequence
  rig.expect_in_sync("abc", 2u);
}

TEST(LineEditorTest, IntroducerInsideSequenceIsIgnored) {
  auto rig = Rig{};
  rig.type("abc");
  rig.type("\x1b[[D");  // '[' is an unknown final byte; the trailing 'D' is then plain text
  rig.expect_in_sync("abcD", 4u);
}

TEST(LineEditorTest, ModifierParametersUseTheLastSet) {
  auto rig = Rig{};
  rig.type("abc");
  rig.type("\x1b[1;5D");  // Ctrl-Left is treated as Left
  rig.expect_in_sync("abc", 2u);
}

TEST(LineEditorTest, EscapeBetweenCrAndLfStillEndsThePair) {
  auto rig = Rig{};
  rig.type("a\r");
  rig.type("\x1b");
  rig.feed('\n');  // ESC interrupts the CR LF pair, so this LF is a second Enter
  EXPECT_EQ(rig.lines.size(), 2u);
}
