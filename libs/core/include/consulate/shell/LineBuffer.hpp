#ifndef CONSULATE_SHELL_LINE_BUFFER_HPP
#define CONSULATE_SHELL_LINE_BUFFER_HPP

#include <cstddef>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"

namespace consulate::shell::detail {

// The text being edited and its cursor. Every edit also writes the bytes that keep the terminal in step.
class LineBuffer {
 public:
  explicit constexpr LineBuffer(std::span<char> line) noexcept : line_(line) {}

  [[nodiscard]] std::string_view text() const noexcept { return std::string_view{line_.data(), length_}; }
  [[nodiscard]] std::size_t cursor() const noexcept { return cursor_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return line_.size(); }

  // Empties the line without echoing.
  void clear() noexcept {
    length_ = 0u;
    cursor_ = 0u;
  }

  // Replaces the whole line (e.g. with a history entry) and redraws it; the cursor ends at the end of the new text.
  void replace(std::string_view new_text, io::OutputStream out) noexcept {
    const auto old_length = length_;
    out.write_repeated('\b', cursor_);
    length_ = 0u;
    for (const char ch : new_text) {
      if (length_ >= line_.size()) {
        break;
      }
      line_[length_++] = ch;
    }
    cursor_ = length_;
    out.write(text());
    if (old_length > length_) {
      out.write_repeated(' ', old_length - length_);
      out.write_repeated('\b', old_length - length_);
    }
  }

  // Writes the line and puts the terminal cursor where the editor cursor is.
  void redraw(io::OutputStream out) const noexcept {
    out.write(text());
    out.write_repeated('\b', length_ - cursor_);
  }

  // Inserts `ch` at the cursor; returns false (and echoes nothing) if the line is full.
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

 private:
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

  std::span<char> line_;
  std::size_t length_ = 0u;
  std::size_t cursor_ = 0u;
};

}  // namespace consulate::shell::detail

#endif
