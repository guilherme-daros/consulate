#ifndef CONSULATE_CYW43_BT_FIRMWARE_HPP
#define CONSULATE_CYW43_BT_FIRMWARE_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// Puts the Bluetooth firmware into the chip. For BtBus, which says what a `Chip` is.

namespace cyw43::detail {

inline constexpr std::size_t kBtBlockSize = 64u;  // the most that one access to the chip moves
inline constexpr std::uint32_t kBtFirmwareBase = 0x19000000u;
inline constexpr std::uint32_t kBtPowerUpAddress = kBtFirmwareBase + 0x640894u;
inline constexpr std::uint32_t kBtPowerUpValue = 0x03u;

// Up to whole words, which is all the chip takes.
[[nodiscard]] constexpr std::size_t padded(std::size_t bytes) noexcept { return (bytes + 3u) & ~std::size_t{3u}; }

// The firmware is the driver's cyw43_btfw_43439: a version string and then Intel HEX records in binary.
template <typename Chip>
class BtFirmwareLoader {
 public:
  explicit BtFirmwareLoader(Chip& chip) noexcept : chip_{chip} {}

  // False if the firmware makes no sense; part of it may have been written by then.
  [[nodiscard]] bool load(std::span<const std::uint8_t> firmware) noexcept {
    if (!has_version(firmware)) {
      return false;
    }
    auto rest = firmware.subspan(std::size_t{firmware[0]} + 2u);
    chip_.write_reg(kBtPowerUpAddress, kBtPowerUpValue);

    auto upper = std::uint32_t{0u};  // added to the address of each data record
    while (true) {
      if (rest.size() < 4u) {
        return false;
      }
      const auto count = std::size_t{rest[0]};
      const auto address = (std::uint32_t{rest[1]} << 8u) | rest[2];
      const auto type = rest[3];
      rest = rest.subspan(4u);
      if (count == 0u || type == kEndOfData) {
        return true;
      }
      if (rest.size() < count) {
        return false;
      }
      const auto data = rest.first(count);
      rest = rest.subspan(count);
      if (!load_record(type, address, data, upper)) {
        return false;
      }
    }
  }

 private:
  static constexpr std::uint8_t kData = 0x00u;
  static constexpr std::uint8_t kEndOfData = 0x01u;
  static constexpr std::uint8_t kSegmentAddress = 0x02u;
  static constexpr std::uint8_t kExtendedAddress = 0x04u;
  static constexpr std::uint8_t kLinearAddress = 0x05u;

  // Whether it starts with the length of the version string with its zero, the string, and a count of records.
  [[nodiscard]] static constexpr bool has_version(std::span<const std::uint8_t> firmware) noexcept {
    return !firmware.empty() && firmware.size() >= std::size_t{firmware[0]} + 2u && firmware[firmware[0]] == 0u;
  }

  // Does what one record of the firmware says; false if it makes no sense. `upper` is added to the address of data.
  [[nodiscard]] bool load_record(std::uint8_t type, std::uint32_t address, std::span<const std::uint8_t> data,
                                 std::uint32_t& upper) noexcept {
    if (type == kData) {
      write_unaligned(kBtFirmwareBase + upper + address, data);
      return true;
    }
    if ((type == kExtendedAddress || type == kSegmentAddress) && data.size() == 2u) {
      const auto high = (std::uint32_t{data[0]} << 8u) | data[1];
      upper = type == kExtendedAddress ? high << 16u : high << 4u;
      return true;
    }
    if (type == kLinearAddress && data.size() == 4u) {
      upper =
          (std::uint32_t{data[0]} << 24u) | (std::uint32_t{data[1]} << 16u) | (std::uint32_t{data[2]} << 8u) | data[3];
      return true;
    }
    return false;
  }

  // Writes any range in the whole words and pages that the chip takes, keeping the bytes around it.
  void write_unaligned(std::uint32_t address, std::span<const std::uint8_t> data) noexcept {
    auto block = std::array<std::uint8_t, kBtBlockSize>{};
    while (!data.empty()) {
      const auto start = address & ~3u;
      const auto lead = std::size_t{address - start};
      const auto room = std::min(kBtBlockSize, std::size_t{0x1000u - (start & 0xfffu)});
      const auto count = std::min(data.size(), room - lead);
      const auto size = padded(lead + count);
      if (lead != 0u) {
        chip_.read(start, std::span{block}.first(4u));
      }
      if (lead + count != size && (size > 4u || lead == 0u)) {
        chip_.read(start + static_cast<std::uint32_t>(size) - 4u, std::span{block}.subspan(size - 4u, 4u));
      }
      std::ranges::copy(data.first(count), block.begin() + static_cast<std::ptrdiff_t>(lead));
      chip_.write(start, std::span{block}.first(size));
      address += static_cast<std::uint32_t>(count);
      data = data.subspan(count);
    }
  }

  Chip& chip_;
};

}  // namespace cyw43::detail

#endif
