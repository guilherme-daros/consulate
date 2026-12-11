#ifndef CONSULATE_IO_EDGEDETECTOR_HPP
#define CONSULATE_IO_EDGEDETECTOR_HPP

#include <cstdint>

// Zero-heap, chip-agnostic level -> edge converter for polled signals.
//
// Replaces `was_connected` flag juggling in main loops:
//
//   auto link = io::EdgeDetector{};
//   while (true) {
//     if (link.update(usb.connected()) == io::Edge::Rising) { print_banner(); }
//   }
//
// Works for any boolean input: a USB DTR line, a GPIO button, a "device ready" flag.

namespace consulate::io {

enum class Edge : std::uint8_t {
  None,     // level unchanged since the previous update()
  Rising,   // false -> true
  Falling,  // true -> false
};

class EdgeDetector {
 public:
  // `initial` is the level assumed before the first update(); false means a first `true` sample reports Rising.
  constexpr explicit EdgeDetector(bool initial = false) noexcept : level_(initial) {}

  // Records the new level and reports the transition from the previous one.
  [[nodiscard]] constexpr Edge update(bool level) noexcept {
    const auto previous = level_;
    level_ = level;
    if (level == previous) {
      return Edge::None;
    }
    return level ? Edge::Rising : Edge::Falling;
  }

  // Most recent level passed to update() (or the initial level).
  [[nodiscard]] constexpr bool level() const noexcept { return level_; }

 private:
  bool level_ = false;
};

}  // namespace consulate::io

#endif
