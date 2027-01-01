#ifndef CONSULATE_SHELL_LINE_EDITOR_HPP
#define CONSULATE_SHELL_LINE_EDITOR_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/EscapeParser.hpp"
#include "consulate/shell/LineBuffer.hpp"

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

namespace detail {

// Runs the control key that moves the cursor; returns false if `byte` is not one.
inline bool move_by_key(LineBuffer& buffer, std::uint8_t byte, io::OutputStream out) noexcept {
  switch (byte) {
    case 0x01:  // Ctrl-A
      buffer.move_home(out);
      return true;
    case 0x05:  // Ctrl-E
      buffer.move_end(out);
      return true;
    case 0x02:  // Ctrl-B
      buffer.move_left(out);
      return true;
    case 0x06:  // Ctrl-F
      buffer.move_right(out);
      return true;
    default:
      return false;
  }
}

// Runs the control key that deletes text; returns false if `byte` is not one.
inline bool erase_by_key(LineBuffer& buffer, std::uint8_t byte, io::OutputStream out) noexcept {
  switch (byte) {
    case 0x08:  // Backspace
    case 0x7F:  // DEL
      buffer.erase_before_cursor(out);
      return true;
    case 0x15:  // Ctrl-U
      buffer.kill_line(out);
      return true;
    case 0x0B:  // Ctrl-K
      buffer.kill_to_end(out);
      return true;
    case 0x17:  // Ctrl-W
      buffer.kill_word(out);
      return true;
    default:
      return false;
  }
}

// Inserts a printable character, or rings the bell if the line is full. Other bytes are ignored.
inline void type_key(LineBuffer& buffer, std::uint8_t byte, io::OutputStream out) noexcept {
  const auto printable = byte >= 0x20 && byte < 0x7F;
  if (printable && !buffer.insert_char(static_cast<char>(byte), out)) {
    out.write_char('\a');
  }
}

// Runs a key sent as ESC [ <param> ~. Unknown numbers are ignored.
inline void run_numbered_key(LineBuffer& buffer, std::uint32_t param, io::OutputStream out) noexcept {
  if (param == 1u || param == 7u) {
    buffer.move_home(out);
  } else if (param == 4u || param == 8u) {
    buffer.move_end(out);
  } else if (param == 3u) {
    buffer.erase_at_cursor(out);
  }
}

}  // namespace detail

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

  [[nodiscard]] std::string_view line() const noexcept { return buffer_.text(); }
  [[nodiscard]] std::size_t cursor() const noexcept { return buffer_.cursor(); }
  [[nodiscard]] std::size_t capacity() const noexcept { return buffer_.capacity(); }

  // Empties the line without echoing (the caller prints its own prompt). A CR that just ended a line still swallows
  // the LF of a CRLF pair that follows it.
  void reset() noexcept {
    buffer_.clear();
    parser_.reset();
    finished_ = false;
  }

  // Replaces the whole line (e.g. with a history entry) and redraws it; the cursor ends at the end of the new text.
  void replace(std::string_view text, io::OutputStream out) noexcept { buffer_.replace(text, out); }

  // Inserts `text` at the cursor (e.g. a tab completion). Stops at the first character that does not fit and returns
  // how many characters were inserted.
  std::size_t insert(std::string_view text, io::OutputStream out) noexcept {
    auto inserted = std::size_t{0u};
    for (const char ch : text) {
      if (!buffer_.insert_char(ch, out)) {
        break;
      }
      ++inserted;
    }
    return inserted;
  }

  // Writes the current line and puts the terminal cursor where the editor cursor is. Use it after printing something
  // between the prompt and the line (a list of completion candidates, for example).
  void redraw(io::OutputStream out) const noexcept { buffer_.redraw(out); }

  // Saves the current line so it can be put back after browsing history.
  void stash() noexcept {
    const auto text = line();
    stash_length_ = text.size();
    for (auto i = std::size_t{0u}; i < text.size(); ++i) {
      stash_[i] = text[i];
    }
  }

  [[nodiscard]] std::string_view stashed() const noexcept { return std::string_view{stash_.data(), stash_length_}; }

 protected:
  constexpr LineEditorBase(std::span<char> line, std::span<char> stash) noexcept : buffer_(line), stash_(stash) {}
  ~LineEditorBase() = default;

 private:
  LineEvent process(std::uint8_t byte, io::OutputStream out) noexcept {
    switch (parser_.feed(byte)) {
      case detail::EscapeParser::Result::Consumed:
        last_was_cr_ = false;
        return LineEvent::None;
      case detail::EscapeParser::Result::Sequence:
        return dispatch_csi(byte, out);
      case detail::EscapeParser::Result::Key:
        break;
    }
    return handle_key(byte, out);
  }

  LineEvent handle_key(std::uint8_t byte, io::OutputStream out) noexcept {
    // CR LF pairs count as one Enter.
    const auto ends_crlf = byte == '\n' && last_was_cr_;
    last_was_cr_ = byte == '\r';
    return ends_crlf ? LineEvent::None : run_key(byte, out);
  }

  LineEvent run_key(std::uint8_t byte, io::OutputStream out) noexcept {
    switch (byte) {
      case '\r':
      case '\n':
        return finish_line(out);
      case 0x03:  // Ctrl-C
        out.write("^C\r\n");
        reset();
        return LineEvent::Cancel;
      case '\t':
        return LineEvent::Complete;
      case 0x10:  // Ctrl-P
        return LineEvent::HistoryPrev;
      case 0x0E:  // Ctrl-N
        return LineEvent::HistoryNext;
      default:
        edit(byte, out);
        return LineEvent::None;
    }
  }

  void edit(std::uint8_t byte, io::OutputStream out) noexcept {
    if (!detail::move_by_key(buffer_, byte, out) && !detail::erase_by_key(buffer_, byte, out)) {
      detail::type_key(buffer_, byte, out);
    }
  }

  LineEvent dispatch_csi(std::uint8_t byte, io::OutputStream out) noexcept {
    switch (byte) {
      case 'A':
        return LineEvent::HistoryPrev;
      case 'B':
        return LineEvent::HistoryNext;
      case 'C':
        buffer_.move_right(out);
        break;
      case 'D':
        buffer_.move_left(out);
        break;
      case 'H':
        buffer_.move_home(out);
        break;
      case 'F':
        buffer_.move_end(out);
        break;
      case '~':
        detail::run_numbered_key(buffer_, parser_.param(), out);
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

  detail::LineBuffer buffer_;
  std::span<char> stash_;
  std::size_t stash_length_ = 0u;
  detail::EscapeParser parser_{};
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
