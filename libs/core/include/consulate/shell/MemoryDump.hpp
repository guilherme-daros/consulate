#ifndef CONSULATE_SHELL_MEMORY_DUMP_HPP
#define CONSULATE_SHELL_MEMORY_DUMP_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "consulate/io/Format.hpp"
#include "consulate/shell/Command.hpp"

// A U-Boot-style `md <addr> [count]` that works on any target.
//
// Reading an address nothing answers is a bus fault on most MCUs, so the command only reads inside the regions the
// board lists, and its usage text lists them:
//
//   constexpr auto kMemory = shell::MemoryMap{
//       shell::MemoryRegion{"ram", 0x1000u, 0x4fffu},
//       shell::MemoryRegion{"flash", 0x8000u, 0xffffu},
//   };
//
//   [[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(shell::Node))]]
//   constexpr shell::Node md_node{"md", "memory display (32-bit words)", kMemory.usage(), 1, 2,
//                                 &shell::invoke_function<shell::memory_display<kMemory>>, nullptr, nullptr, 0u};
//
// Regions are coarse by nature (a peripheral block may have unmapped holes), so a board should still handle faults.
// Reading a FIFO or clear-on-read register has its usual side effects.

namespace consulate::shell {

// A readable range of addresses, `first` and `last` both included. `first` must be 4-byte aligned and `last` must end
// a 4-byte word (`last % 4 == 3`); `MemoryMap` checks both at compile time.
struct MemoryRegion {
  std::string_view name;
  std::uintptr_t first;
  std::uintptr_t last;
};

namespace detail {

// Deliberately never defined: calling it in a constant expression makes a bad `MemoryMap` fail to compile, with the
// message in the diagnostic. (Exceptions are off, so `throw` is not available.)
void memory_map_error(const char* message) noexcept;

// Builds the usage text at compile time: the synopsis, then one line per region.
template <std::size_t Bytes>
struct UsageText {
  std::array<char, Bytes> text{};
  std::size_t size = 0u;
  bool overflow = false;

  constexpr void put(char ch) noexcept {
    if (size < Bytes) {
      text[size++] = ch;
    } else {
      overflow = true;
    }
  }

  constexpr void put(std::string_view str) noexcept {
    for (const char ch : str) {
      put(ch);
    }
  }

  constexpr void put_hex(std::uintptr_t value) noexcept {
    put("0x");
    for (auto shift = static_cast<int>(sizeof(std::uint32_t) * 8u) - 4; shift >= 0; shift -= 4) {
      put("0123456789abcdef"[(value >> static_cast<unsigned>(shift)) & 0xfu]);
    }
  }
};

}  // namespace detail

// The regions `md` may read, plus the usage text that lists them. `UsageBytes` bounds that text (checked at compile
// time); the default fits about eight regions.
template <std::size_t N, std::size_t UsageBytes = 384u>
class MemoryMap {
 public:
  template <typename... Regions>
  consteval explicit MemoryMap(Regions... regions) noexcept : regions_{regions...} {
    auto width = std::size_t{0u};
    for (const auto& region : regions_) {
      width = region.name.size() > width ? region.name.size() : width;
    }
    usage_.put("<addr> [count]\r\n  readable memory:");
    for (const auto& region : regions_) {
      usage_.put("\r\n    ");
      usage_.put(region.name);
      for (auto pad = region.name.size(); pad < width; ++pad) {
        usage_.put(' ');
      }
      usage_.put(' ');
      usage_.put_hex(region.first);
      usage_.put('-');
      usage_.put_hex(region.last);
    }
    // A bad region or a text that does not fit makes the constant unusable, so it fails to compile.
    if (usage_.overflow) {
      detail::memory_map_error("MemoryMap usage text does not fit: raise UsageBytes");
    }
    for (const auto& region : regions_) {
      if (region.first % 4u != 0u || region.last % 4u != 3u || region.last <= region.first) {
        detail::memory_map_error("MemoryRegion must start 4-byte aligned, end on a word boundary and not be empty");
      }
    }
  }

  [[nodiscard]] constexpr std::span<const MemoryRegion> regions() const noexcept { return regions_; }

  // "<addr> [count]" followed by one line per region, for `Node::usage`. The text is part of this object, so the map
  // must have static storage duration (a namespace-scope `constexpr` object).
  [[nodiscard]] constexpr std::string_view usage() const noexcept { return {usage_.text.data(), usage_.size}; }

 private:
  std::array<MemoryRegion, N> regions_;
  detail::UsageText<UsageBytes> usage_;
};

template <typename... Regions>
MemoryMap(Regions...) -> MemoryMap<sizeof...(Regions)>;

// The command itself, shared by every map: dumps `count` (1..256, default 16) 32-bit words from the address in
// `args[0]`, four per line, after checking that the whole range lies inside one region.
inline int display_memory(std::span<const MemoryRegion> regions, Args args, io::OutputStream out);

// Adapter that binds a map: `&invoke_function<memory_display<kMemory>>`.
template <const auto& Map>
int memory_display(Args args, io::OutputStream out) {
  return display_memory(Map.regions(), args, out);
}

namespace detail {

[[nodiscard]] inline const MemoryRegion* find_region(std::span<const MemoryRegion> regions,
                                                     std::uintptr_t address) noexcept {
  for (const auto& region : regions) {
    if (address >= region.first && address <= region.last) {
      return &region;
    }
  }
  return nullptr;
}

// Prints `count` words, four per line.
inline void dump_words(io::OutputStream out, std::uintptr_t address, std::uint32_t count) {
  for (auto index = std::uint32_t{0u}; index < count; ++index) {
    const auto word_address = address + index * 4u;
    if (index % 4u == 0u) {
      io::print(out, "{:08x}:", word_address);
    }
    const auto value = *reinterpret_cast<const volatile std::uint32_t*>(word_address);
    io::print(out, " {:08x}", value);
    if (index % 4u == 3u || index + 1u == count) {
      out.write("\r\n");
    }
  }
}

}  // namespace detail

inline int display_memory(std::span<const MemoryRegion> regions, Args args, io::OutputStream out) {
  const auto address = parse_integer<std::uintptr_t>(args[0]);
  if (!address.has_value() || (*address % 4u) != 0u) {
    return invalid_value(out, "addr", args[0], "a 4-byte aligned address");
  }
  const auto* const region = detail::find_region(regions, *address);
  if (region == nullptr) {
    return invalid_value(out, "addr", args[0], "an address inside a readable region (see 'help md')");
  }
  auto count = std::uint32_t{16u};
  if (args.size() > 1u) {
    const auto parsed = parse_integer<std::uint32_t>(args[1], 1u, 256u);
    if (!parsed.has_value()) {
      return invalid_value(out, "count", args[1], "1..256");
    }
    count = *parsed;
  }
  // Words left in the region, counted without overflow even when it ends at the top of the address space.
  const auto words_left = (region->last - *address) / 4u + 1u;
  if (count > words_left) {
    return invalid_value(out, args.size() > 1u ? "count" : "addr", args[args.size() - 1u],
                         "a range that stays inside one region");
  }
  detail::dump_words(out, *address, count);
  return kOk;
}

}  // namespace consulate::shell

#endif
