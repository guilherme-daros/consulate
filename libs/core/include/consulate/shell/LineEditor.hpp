#ifndef CONSULATE_SHELL_LINE_EDITOR_HPP
#define CONSULATE_SHELL_LINE_EDITOR_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"

// Zero-heap line editor for a serial terminal (U-Boot / readline flavoured).
//
//   auto editor = shell::LineEditor<128>{};
//   switch (editor.feed(byte, out)) {
//     case shell::LineEvent::Line: run(editor.line()); break;
//     ...
//   }
//
// The editor owns the echo: every key is answered with the bytes a plain VT100 terminal needs to keep its screen in
// step with the buffer (characters, backspaces and spaces; no cursor-addressing escapes). It never looks at history or
// the command table. Keys that need them are reported as events, and the caller answers with `replace()` / `insert()`.
//
// Keys:
//   printable ASCII   insert at the cursor (the bell rings if the line is full; bytes >= 0x80 are ignored)
//   Enter (CR/LF/CRLF) -> LineEvent::Line      Ctrl-C -> LineEvent::Cancel      Tab -> LineEvent::Complete
//   Backspace / DEL, Delete (ESC [ 3 ~)         delete before / at the cursor
//   Left, Right, Home, End, Ctrl-B/F/A/E        move the cursor
//   Up / Down (and Ctrl-P / Ctrl-N)             -> LineEvent::HistoryPrev / HistoryNext
//   Ctrl-U, Ctrl-K, Ctrl-W                      kill the whole line / to the end / the word before the cursor
//
// An escape sequence that goes wrong (an unknown byte, a control character, too many parameters) is dropped and the
// offending byte is handled as if it had arrived on its own, so line noise can never wedge the editor.
//
// The non-template `LineEditorBase` holds all the logic, so every `LineEditor<N>` shares one copy of the code in flash.

namespace consulate::shell {

enum class LineEvent {
  None,         // nothing for the caller to do
  Line,         // Enter: `line()` is complete (valid until the next `feed()`)
  Cancel,       // Ctrl-C: the line was discarded
  Complete,     // Tab: the caller may `insert()` a completion or list candidates
  HistoryPrev,  // Up / Ctrl-P
  HistoryNext,  // Down / Ctrl-N
};

class LineEditorBase {
 public:
  LineEditorBase(const LineEditorBase&) = delete;
  LineEditorBase& operator=(const LineEditorBase&) = delete;

  // Processes one input byte, echoing to `out`.
  LineEvent feed(std::uint8_t byte, io::OutputStream out) noexcept {
    if (finished_) {
      reset();
    }
    return process(byte, out);
  }

  [[nodiscard]] std::string_view line() const noexcept { return std::string_view{line_.data(), length_}; }
  [[nodiscard]] std::size_t cursor() const noexcept { return cursor_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return line_.size(); }

  // Empties the line without echoing (the caller prints its own prompt). A CR that just ended a line still swallows
  // the LF of a CRLF pair that follows it.
  void reset() noexcept {
    length_ = 0u;
    cursor_ = 0u;
    finished_ = false;
    escape_ = Escape::None;
    param_ = 0u;
    param_count_ = 0u;
  }

  // Replaces the whole line (e.g. with a history entry) and redraws it; the cursor ends at the end of the new text.
  void replace(std::string_view text, io::OutputStream out) noexcept {
    const auto old_length = length_;
    out.write_repeated('\b', cursor_);
    length_ = 0u;
    for (const char ch : text) {
      if (length_ >= line_.size()) {
        break;
      }
      line_[length_++] = ch;
    }
    cursor_ = length_;
    out.write(line());
    if (old_length > length_) {
      out.write_repeated(' ', old_length - length_);
      out.write_repeated('\b', old_length - length_);
    }
  }

  // Inserts `text` at the cursor (e.g. a tab completion). Stops at the first character that does not fit and returns
  // how many characters were inserted.
  std::size_t insert(std::string_view text, io::OutputStream out) noexcept {
    auto inserted = std::size_t{0u};
    for (const char ch : text) {
      if (!insert_char(ch, out)) {
        break;
      }
      ++inserted;
    }
    return inserted;
  }

  // Writes the current line and puts the terminal cursor where the editor cursor is. Use it after printing something
  // between the prompt and the line (a list of completion candidates, for example).
  void redraw(io::OutputStream out) const noexcept {
    out.write(line());
    out.write_repeated('\b', length_ - cursor_);
  }

  // Saves the current line so it can be put back after browsing history.
  void stash() noexcept {
    stash_length_ = length_;
    for (auto i = std::size_t{0u}; i < length_; ++i) {
      stash_[i] = line_[i];
    }
  }

  [[nodiscard]] std::string_view stashed() const noexcept { return std::string_view{stash_.data(), stash_length_}; }

 protected:
  constexpr LineEditorBase(std::span<char> line, std::span<char> stash) noexcept : line_(line), stash_(stash) {}
  ~LineEditorBase() = default;

 private:
  // Escape-sequence parser: a table-driven state machine. `kEdges[state][class(byte)]` names the next state and the
  // action to run, so every transition (including how a malformed sequence resyncs) is visible in one grid.
  enum class Escape : std::uint8_t { None, Esc, Csi };

  enum class ByteClass : std::uint8_t {
    Esc,         // 0x1B
    Introducer,  // '[' or 'O'
    Digit,       // '0'..'9'
    Semicolon,   // ';'
    Final,       // 0x40..0x7E: ends a CSI sequence
    Other,       // controls, printable text, bytes >= 0x80
    Count
  };

  enum class Action : std::uint8_t {
    Key,          // not part of a sequence: handle the byte as an ordinary key
    Begin,        // ESC: (re)start a sequence
    ClearParams,  // consumed; reset the numeric parameter
    Digit,        // consumed; accumulate into the parameter (saturating)
    Dispatch,     // CSI final byte: run the key the sequence names
  };

  struct Edge {
    Escape next;
    Action action;
  };

  static constexpr auto kClasses = static_cast<std::size_t>(ByteClass::Count);

  [[nodiscard]] static constexpr ByteClass classify(std::uint8_t byte) noexcept {
    if (byte == 0x1B) {
      return ByteClass::Esc;
    }
    if (byte == '[' || byte == 'O') {
      return ByteClass::Introducer;
    }
    if (byte >= '0' && byte <= '9') {
      return ByteClass::Digit;
    }
    if (byte == ';') {
      return ByteClass::Semicolon;
    }
    if (byte >= 0x40 && byte <= 0x7E) {
      return ByteClass::Final;
    }
    return ByteClass::Other;
  }

  // Rows: Escape state (None, Esc, Csi). Columns: ByteClass (Esc, Introducer, Digit, Semicolon, Final, Other).
  // A CSI sequence is aborted by any byte that cannot belong to it; that byte is then handled as an ordinary key.
  inline static constexpr auto kEdges = std::array<std::array<Edge, kClasses>, 3>{{
      {{{Escape::Esc, Action::Begin},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key}}},
      {{{Escape::Esc, Action::Begin},
        {Escape::Csi, Action::ClearParams},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key},
        {Escape::None, Action::Key}}},
      {{{Escape::Esc, Action::Begin},
        {Escape::None, Action::Dispatch},  // '[' / 'O' inside a sequence: unknown final byte, ignored
        {Escape::Csi, Action::Digit},
        {Escape::Csi, Action::ClearParams},  // modifier separator (ESC [ 1 ; 5 C): the last parameter decides
        {Escape::None, Action::Dispatch},
        {Escape::None, Action::Key}}},
  }};

  LineEvent process(std::uint8_t byte, io::OutputStream out) noexcept {
    const auto& edge = kEdges[static_cast<std::size_t>(escape_)][static_cast<std::size_t>(classify(byte))];
    escape_ = edge.next;
    switch (edge.action) {
      case Action::Begin:
        last_was_cr_ = false;
        return LineEvent::None;
      case Action::ClearParams:
        param_ = 0u;
        param_count_ = 0u;
        return LineEvent::None;
      case Action::Digit:
        if (param_count_ == 0u) {
          param_count_ = 1u;
        }
        if (param_ < 10000u) {  // saturate: an absurd parameter is swallowed with the rest of its sequence
          param_ = param_ * 10u + (byte - '0');
        }
        return LineEvent::None;
      case Action::Dispatch:
        return dispatch_csi(byte, out);
      case Action::Key:
        break;
    }
    return handle_key(byte, out);
  }

  LineEvent handle_key(std::uint8_t byte, io::OutputStream out) noexcept {
    // CR LF pairs count as one Enter.
    if (byte == '\n' && last_was_cr_) {
      last_was_cr_ = false;
      return LineEvent::None;
    }
    last_was_cr_ = false;

    switch (byte) {
      case '\r':
        last_was_cr_ = true;
        return finish_line(out);
      case '\n':
        return finish_line(out);
      case 0x03:  // Ctrl-C
        out.write("^C\r\n");
        reset();
        return LineEvent::Cancel;
      case '\t':
        return LineEvent::Complete;
      case 0x08:  // Backspace
      case 0x7F:  // DEL
        erase_before_cursor(out);
        return LineEvent::None;
      case 0x01:  // Ctrl-A
        move_home(out);
        return LineEvent::None;
      case 0x05:  // Ctrl-E
        move_end(out);
        return LineEvent::None;
      case 0x02:  // Ctrl-B
        move_left(out);
        return LineEvent::None;
      case 0x06:  // Ctrl-F
        move_right(out);
        return LineEvent::None;
      case 0x10:  // Ctrl-P
        return LineEvent::HistoryPrev;
      case 0x0E:  // Ctrl-N
        return LineEvent::HistoryNext;
      case 0x15:  // Ctrl-U
        kill_line(out);
        return LineEvent::None;
      case 0x0B:  // Ctrl-K
        kill_to_end(out);
        return LineEvent::None;
      case 0x17:  // Ctrl-W
        kill_word(out);
        return LineEvent::None;
      default:
        break;
    }

    if (byte >= 0x20 && byte < 0x7F) {
      if (!insert_char(static_cast<char>(byte), out)) {
        out.write_char('\a');
      }
    }
    return LineEvent::None;
  }

  LineEvent dispatch_csi(std::uint8_t byte, io::OutputStream out) noexcept {
    switch (byte) {
      case 'A':
        return LineEvent::HistoryPrev;
      case 'B':
        return LineEvent::HistoryNext;
      case 'C':
        move_right(out);
        break;
      case 'D':
        move_left(out);
        break;
      case 'H':
        move_home(out);
        break;
      case 'F':
        move_end(out);
        break;
      case '~':
        if (param_ == 1u || param_ == 7u) {
          move_home(out);
        } else if (param_ == 4u || param_ == 8u) {
          move_end(out);
        } else if (param_ == 3u) {
          erase_at_cursor(out);
        }
        break;
      default:
        break;  // unknown final byte: ignore the whole sequence
    }
    return LineEvent::None;
  }

  LineEvent finish_line(io::OutputStream out) noexcept {
    out.write("\r\n");
    finished_ = true;
    return LineEvent::Line;
  }

  bool insert_char(char ch, io::OutputStream out) noexcept {
    if (length_ >= line_.size()) {
      return false;
    }
    for (auto i = length_; i > cursor_; --i) {
      line_[i] = line_[i - 1u];
    }
    line_[cursor_++] = ch;
    ++length_;
    // Echo the new character and the tail it pushed to the right, then step back over the tail.
    out.write(std::string_view{line_.data() + cursor_ - 1u, length_ - cursor_ + 1u});
    out.write_repeated('\b', length_ - cursor_);
    return true;
  }

  // Removes `count` characters starting at `from` and repaints from there; the cursor must already be at `from`.
  void remove_range(std::size_t from, std::size_t count, io::OutputStream out) noexcept {
    for (auto i = from; i + count < length_; ++i) {
      line_[i] = line_[i + count];
    }
    length_ -= count;
    out.write(std::string_view{line_.data() + from, length_ - from});
    out.write_repeated(' ', count);
    out.write_repeated('\b', length_ - from + count);
  }

  void erase_before_cursor(io::OutputStream out) noexcept {
    if (cursor_ == 0u) {
      return;
    }
    --cursor_;
    out.write_char('\b');
    remove_range(cursor_, 1u, out);
  }

  void erase_at_cursor(io::OutputStream out) noexcept {
    if (cursor_ < length_) {
      remove_range(cursor_, 1u, out);
    }
  }

  void move_left(io::OutputStream out) noexcept {
    if (cursor_ > 0u) {
      --cursor_;
      out.write_char('\b');
    }
  }

  void move_right(io::OutputStream out) noexcept {
    if (cursor_ < length_) {
      out.write_char(line_[cursor_++]);
    }
  }

  void move_home(io::OutputStream out) noexcept {
    out.write_repeated('\b', cursor_);
    cursor_ = 0u;
  }

  void move_end(io::OutputStream out) noexcept {
    out.write(std::string_view{line_.data() + cursor_, length_ - cursor_});
    cursor_ = length_;
  }

  void kill_line(io::OutputStream out) noexcept {
    move_home(out);
    kill_to_end(out);
  }

  void kill_to_end(io::OutputStream out) noexcept {
    const auto count = length_ - cursor_;
    out.write_repeated(' ', count);
    out.write_repeated('\b', count);
    length_ = cursor_;
  }

  void kill_word(io::OutputStream out) noexcept {
    auto start = cursor_;
    while (start > 0u && line_[start - 1u] == ' ') {
      --start;
    }
    while (start > 0u && line_[start - 1u] != ' ') {
      --start;
    }
    const auto count = cursor_ - start;
    if (count == 0u) {
      return;
    }
    out.write_repeated('\b', count);
    cursor_ = start;
    remove_range(start, count, out);
  }

  std::span<char> line_;
  std::span<char> stash_;
  std::size_t length_ = 0u;
  std::size_t cursor_ = 0u;
  std::size_t stash_length_ = 0u;
  std::uint32_t param_ = 0u;
  std::uint8_t param_count_ = 0u;
  Escape escape_ = Escape::None;
  bool finished_ = false;
  bool last_was_cr_ = false;
};

// The arrays live in a base class listed before `LineEditorBase`, so they exist (and their lifetime has begun) by the
// time `LineEditorBase` takes spans of them.
template <std::size_t Capacity>
struct LineEditorStorage {
  std::array<char, Capacity> text{};
  std::array<char, Capacity> saved{};
};

template <std::size_t Capacity>
class LineEditor final : private LineEditorStorage<Capacity>, public LineEditorBase {
  static_assert(Capacity > 0u, "LineEditor needs room for at least one character");

 public:
  constexpr LineEditor() noexcept : LineEditorBase(this->text, this->saved) {}
};

}  // namespace consulate::shell

#endif
