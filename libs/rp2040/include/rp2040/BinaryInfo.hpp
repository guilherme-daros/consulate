#ifndef CONSULATE_RP2040_BINARY_INFO_HPP
#define CONSULATE_RP2040_BINARY_INFO_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>

#include "rp2040/regs/types/IoBank0.hpp"

// What `picotool info -a` shows about a program: a description, its pins, its name and version. The format is
// pico-sdk's "binary info", so the same declaration works in a pico-sdk build. It is read from the file or from flash,
// never by the program itself, and costs flash only.
//
//   namespace info = rp2040::binary_info;
//
//   [[gnu::used, gnu::section(".binary_info.keep.consulate")]]
//   constexpr auto kInfo = info::entries<info::Description<"Blinks and listens">,       // shown as:
//                                        info::Port<board::pico::Uart0>,                //   0: UART0 TX   1: UART0 RX
//                                        info::Pins<"button", hal::GpioPin<14>>>;       //   14: button
//
// - The attributes are needed: nothing in the program refers to kInfo, and the linker script gathers that section.
// - The name, version and end of a bare-metal image come from the build (boot/ProgramInfo.cpp); pico-sdk adds its own.
// - The linker script puts the header that leads to the entries right after the vector table, where picotool looks.

namespace rp2040::binary_info {

// A string as a template argument.
template <std::size_t N>
struct Text {
  consteval Text(const char (&text)[N]) { std::ranges::copy(text, chars); }
  char chars[N]{};
};

namespace detail {

// The layouts of pico/binary_info/structure.h. An address takes 32 bits on the chip; host tests have wider ones.
struct Header {
  std::uint16_t type;
  std::uint16_t tag;
};

inline constexpr auto kTag = std::uint16_t{0x5052u};  // "RP": the entries that Raspberry Pi defined

struct IdAndValue {  // of type 5 the address is the value; of type 6 it is a string's
  Header header;
  std::uint32_t id;
  const char* value;
};

struct PinsWithFunction {
  Header header;
  std::uint32_t encoding;
};

struct PinsWithName {
  Header header;
  std::uint32_t mask;
  const char* label;
};

static_assert(sizeof(void*) != 4u || (sizeof(IdAndValue) == 12u && sizeof(PinsWithName) == 12u));
static_assert(sizeof(PinsWithFunction) == 8u);

template <std::uint32_t Id, Text Value>
struct String {
  static constexpr auto kEntry = IdAndValue{{6u, kTag}, Id, Value.chars};
};

// Not constexpr: reaching it is the compile error.
void pin_function_does_not_fit_4_bits();

// Up to five pins of 5 bits each; the last one is repeated to end a shorter list.
consteval std::uint32_t encode_pins(regs::GpioFunction function, const auto& pins) {
  static_assert(std::tuple_size_v<std::remove_cvref_t<decltype(pins)>> <= 5u, "at most five pins fit in one entry");
  if (static_cast<std::uint32_t>(function) > 15u) {
    pin_function_does_not_fit_4_bits();
  }
  auto encoding = 2u | (static_cast<std::uint32_t>(function) << 3u);
  auto shift = 7u;
  for (const auto pin : pins) {
    encoding |= static_cast<std::uint32_t>(pin) << shift;
    shift += 5u;
  }
  if (shift < 32u) {
    encoding |= static_cast<std::uint32_t>(pins.back()) << shift;
  }
  return encoding;
}

consteval std::uint32_t mask_of(const auto& pins) {
  auto mask = std::uint32_t{0u};
  for (const auto pin : pins) {
    mask |= std::uint32_t{1u} << pin;
  }
  return mask;
}

}  // namespace detail

template <Text Value>
using Name = detail::String<0x02031c86u, Value>;
template <Text Value>
using Version = detail::String<0x11a9bc3au, Value>;
template <Text Value>
using Description = detail::String<0xb6a07c19u, Value>;
template <Text Value>
using Url = detail::String<0x1856239au, Value>;
template <Text Value>  // any number of these
using Feature = detail::String<0xa1f4b453u, Value>;

// Where the image ends in flash: the address of a linker symbol.
template <const char* End>
struct BinaryEnd {
  static constexpr auto kEntry = detail::IdAndValue{{5u, detail::kTag}, 0x68f465deu, End};
};

// The pins of a Native* port or a PwmOutput. picotool names each one by what it does there, such as "UART0 TX".
template <typename T>
struct Port {
  static constexpr auto kEntry =
      detail::PinsWithFunction{{8u, detail::kTag}, detail::encode_pins(T::kPinFunction, T::kPins)};
};

// The pins of anything with a kPins, such as GpioPin, under one name. Names separated by | go to the pins one by one,
// from the lowest GPIO up.
template <Text Label, typename... Users>
struct Pins {
  static constexpr auto kEntry =
      detail::PinsWithName{{9u, detail::kTag}, (detail::mask_of(Users::kPins) | ...), Label.chars};
};

template <typename... Entries>
inline constexpr auto entries = std::array<const detail::Header*, sizeof...(Entries)>{&Entries::kEntry.header...};

}  // namespace rp2040::binary_info

#endif  // CONSULATE_RP2040_BINARY_INFO_HPP
