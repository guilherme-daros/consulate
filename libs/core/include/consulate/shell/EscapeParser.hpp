#ifndef CONSULATE_SHELL_ESCAPE_PARSER_HPP
#define CONSULATE_SHELL_ESCAPE_PARSER_HPP

#include <array>
#include <cstddef>
#include <cstdint>

namespace consulate::shell::detail {

// Escape-sequence parser: a table-driven state machine. `kEdges[state][class(byte)]` names the next state and the
// action to run, so every transition (including how a malformed sequence resyncs) is visible in one grid.
class EscapeParser {
 public:
  enum class Result : std::uint8_t {
    Key,       // not part of a sequence: handle the byte as an ordinary key
    Consumed,  // part of a sequence that is not complete yet
    Sequence,  // the byte ended a CSI sequence: run the key it names
  };

  [[nodiscard]] Result feed(std::uint8_t byte) noexcept {
    const auto& edge = kEdges[static_cast<std::size_t>(escape_)][static_cast<std::size_t>(classify(byte))];
    escape_ = edge.next;
    switch (edge.action) {
      case Action::Key:
        return Result::Key;
      case Action::Dispatch:
        return Result::Sequence;
      case Action::ClearParams:
        param_ = 0u;
        break;
      case Action::Digit:
        if (param_ < 10000u) {  // saturate: an absurd parameter is swallowed with the rest of its sequence
          param_ = param_ * 10u + (byte - '0');
        }
        break;
      case Action::Begin:
        break;
    }
    return Result::Consumed;
  }

  // The last numeric parameter of the sequence; 0 if it had none.
  [[nodiscard]] std::uint32_t param() const noexcept { return param_; }

  void reset() noexcept {
    escape_ = Escape::None;
    param_ = 0u;
  }

 private:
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

  std::uint32_t param_ = 0u;
  Escape escape_ = Escape::None;
};

}  // namespace consulate::shell::detail

#endif
