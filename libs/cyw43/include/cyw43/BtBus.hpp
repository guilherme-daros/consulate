#ifndef CONSULATE_CYW43_BT_BUS_HPP
#define CONSULATE_CYW43_BT_BUS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

// The Bluetooth side of the CYW43439. It has no bus of its own over SPI: HCI packets go through two ring buffers
// in the chip's RAM, which the host reaches over the same bus as Wi-Fi. This loads the Bluetooth firmware and moves
// packets through the rings. cyw43/Bluetooth.hpp is what programs use.
//
// `Chip` is the chip's internal address space:
//   std::uint32_t read_reg(std::uint32_t address);
//   void write_reg(std::uint32_t address, std::uint32_t value);
//   void read(std::uint32_t address, std::span<std::uint8_t> data);         // both of these: whole words, at most
//   void write(std::uint32_t address, std::span<const std::uint8_t> data);  // kBlockSize, within one 4 KiB page
//   void delay_ms(std::uint32_t ms);
//
// The protocol is that of the chip maker's shared bus (cybt_shared_bus).

namespace cyw43 {

enum class BtBusError : std::uint8_t {
  BadFirmware,
  Timeout,    // the Bluetooth core did not start, or did not wake
  QueueFull,  // the chip has not taken what was sent before
  TooLong,    // the packet does not fit; one received is dropped
  Corrupt,    // the ring buffers make no sense, however often they are read
};

template <typename Chip>
class BtBus {
 public:
  static constexpr std::size_t kBlockSize = 64u;
  static constexpr std::uint32_t kRingSize = 0x1000u;
  static constexpr std::size_t kHeaderSize = 4u;  // length (3 bytes), packet type
  // A read can come back corrupted while Wi-Fi is busy, so what makes no sense is read again, this often in all.
  static constexpr unsigned kReadTries = 4u;

  static constexpr std::uint32_t kFirmwareBase = 0x19000000u;
  static constexpr std::uint32_t kPowerUpAddress = kFirmwareBase + 0x640894u;
  static constexpr std::uint32_t kPowerUpValue = 0x03u;
  static constexpr std::uint32_t kBtControl = 0x18000c7cu;
  static constexpr std::uint32_t kHostControl = 0x18000d6cu;
  static constexpr std::uint32_t kRamBaseRegister = 0x18000d68u;
  // In kBtControl
  static constexpr std::uint32_t kAwake = 1u << 8u;
  static constexpr std::uint32_t kFirmwareReady = 1u << 24u;
  // In kHostControl
  static constexpr std::uint32_t kDataValid = 1u << 1u;  // toggled to interrupt the chip
  static constexpr std::uint32_t kWake = 1u << 17u;
  static constexpr std::uint32_t kHostReady = 1u << 24u;
  // From the RAM base: the two rings, then the four indices.
  static constexpr std::uint32_t kToChipRing = 0u;
  static constexpr std::uint32_t kToHostRing = kRingSize;
  static constexpr std::uint32_t kIndices = 2u * kRingSize;  // to chip in, out; to host in, out

  explicit BtBus(Chip& chip) noexcept : chip_{chip} {}

  // `firmware` is the driver's cyw43_btfw_43439: a version string and then Intel HEX records in binary.
  [[nodiscard]] std::expected<void, BtBusError> init(std::span<const std::uint8_t> firmware) noexcept {
    host_control_ = 0u;
    ram_base_ = 0u;
    if (const auto loaded = load(firmware); !loaded) {
      return loaded;
    }
    chip_.delay_ms(kStartDelayMs);
    if (!wait_for(kFirmwareReady)) {
      return std::unexpected(BtBusError::Timeout);
    }
    ram_base_ = chip_.read_reg(kRamBaseRegister);
    for (auto i = 0u; i < 4u; ++i) {
      chip_.write_reg(ram_base_ + kIndices + 4u * i, 0u);
    }
    if (!wait_for(kAwake)) {
      return std::unexpected(BtBusError::Timeout);
    }
    set_host_control(host_control_ | kHostReady);
    interrupt_chip();
    return {};
  }

  // One HCI packet, without the type byte that UART transports put in front.
  [[nodiscard]] std::expected<void, BtBusError> send(std::uint8_t type, std::span<const std::uint8_t> packet) noexcept {
    const auto total = padded(kHeaderSize + packet.size());
    if (packet.size() >= kRingSize || total > kRingSize - 4u) {
      return std::unexpected(BtBusError::TooLong);
    }
    if (const auto woken = wake(); !woken) {
      return woken;
    }
    const auto ring = indices();
    if (!ring) {
      return std::unexpected(ring.error());
    }
    // A word stays empty, so that a full ring does not look like an empty one.
    if (total > ((ring->to_chip_out - ring->to_chip_in - 4u) & (kRingSize - 1u))) {
      return std::unexpected(BtBusError::QueueFull);
    }
    const auto header = std::array{static_cast<std::uint8_t>(packet.size()),
                                   static_cast<std::uint8_t>(packet.size() >> 8u), std::uint8_t{0u}, type};
    auto block = std::array<std::uint8_t, kBlockSize>{};
    auto offset = ring->to_chip_in;
    for (auto done = std::size_t{0u}; done < total;) {
      const auto count = std::min({total - done, kBlockSize, std::size_t{kRingSize - offset}});
      for (auto i = std::size_t{0u}; i < count; ++i) {
        const auto at = done + i;
        block[i] = at < kHeaderSize                   ? header[at]
                   : at < kHeaderSize + packet.size() ? packet[at - kHeaderSize]
                                                      : std::uint8_t{0u};
      }
      chip_.write(ram_base_ + kToChipRing + offset, std::span{block}.first(count));
      done += count;
      offset = (offset + static_cast<std::uint32_t>(count)) & (kRingSize - 1u);
    }
    chip_.write_reg(ram_base_ + kIndices, offset);
    interrupt_chip();
    return {};
  }

  struct Packet {
    std::uint8_t type{0u};
    std::size_t length{0u};  // 0: there was none
  };

  // The next packet from the chip, into `buffer`.
  [[nodiscard]] std::expected<Packet, BtBusError> receive(std::span<std::uint8_t> buffer) noexcept {
    if (const auto woken = wake(); !woken) {
      return std::unexpected(woken.error());
    }
    auto header = std::array<std::uint8_t, kHeaderSize>{};
    auto offset = std::uint32_t{0u};
    auto length = std::size_t{0u};
    for (auto attempt = 1u;; ++attempt) {
      const auto ring = indices();
      if (!ring) {
        return std::unexpected(ring.error());
      }
      const auto waiting = (ring->to_host_in - ring->to_host_out) & (kRingSize - 1u);
      if (waiting == 0u) {
        return Packet{};
      }
      offset = ring->to_host_out;
      read_ring(offset, header, kHeaderSize);
      length = std::size_t{header[0]} | (std::size_t{header[1]} << 8u) | (std::size_t{header[2]} << 16u);
      if (is_complete(length, waiting)) {
        break;
      }
      if (attempt == kReadTries) {
        release(ring->to_host_in);  // nothing after this can be trusted either
        return std::unexpected(BtBusError::Corrupt);
      }
    }
    offset = (offset + kHeaderSize) & (kRingSize - 1u);
    if (length <= buffer.size()) {
      read_ring(offset, buffer, length);
    }
    release((offset + static_cast<std::uint32_t>(padded(length))) & (kRingSize - 1u));
    if (length > buffer.size()) {
      return std::unexpected(BtBusError::TooLong);
    }
    return Packet{header[3], length};
  }

 private:
  static constexpr std::uint32_t kStartDelayMs = 150u;
  static constexpr unsigned kPolls = 300u;  // a millisecond apart
  static constexpr std::uint8_t kData = 0x00u;
  static constexpr std::uint8_t kEndOfData = 0x01u;
  static constexpr std::uint8_t kSegmentAddress = 0x02u;
  static constexpr std::uint8_t kExtendedAddress = 0x04u;
  static constexpr std::uint8_t kLinearAddress = 0x05u;

  struct Indices {
    std::uint32_t to_chip_in;
    std::uint32_t to_chip_out;
    std::uint32_t to_host_in;
    std::uint32_t to_host_out;
  };

  [[nodiscard]] static constexpr std::size_t padded(std::size_t bytes) noexcept {
    return (bytes + 3u) & ~std::size_t{3u};
  }

  // Whether a packet of this length is among the `waiting` bytes. Compared without padding first: a huge length must
  // not overflow it.
  [[nodiscard]] static constexpr bool is_complete(std::size_t length, std::uint32_t waiting) noexcept {
    return waiting >= kHeaderSize && length <= waiting - kHeaderSize && padded(length) <= waiting - kHeaderSize;
  }

  [[nodiscard]] static constexpr std::uint32_t word(std::span<const std::uint8_t> bytes) noexcept {
    return std::uint32_t{bytes[0]} | (std::uint32_t{bytes[1]} << 8u) | (std::uint32_t{bytes[2]} << 16u) |
           (std::uint32_t{bytes[3]} << 24u);
  }

  // Does what one record of the firmware says; false if it makes no sense. `upper` is added to the address of data.
  [[nodiscard]] bool load_record(std::uint8_t type, std::uint32_t address, std::span<const std::uint8_t> data,
                                 std::uint32_t& upper) noexcept {
    if (type == kData) {
      write_unaligned(kFirmwareBase + upper + address, data);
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

  [[nodiscard]] std::expected<void, BtBusError> load(std::span<const std::uint8_t> firmware) noexcept {
    const auto bad = std::unexpected(BtBusError::BadFirmware);
    // Length of the version string with its zero, the string, and a count of records.
    if (firmware.empty() || firmware.size() < std::size_t{firmware[0]} + 2u || firmware[firmware[0]] != 0u) {
      return bad;
    }
    auto rest = firmware.subspan(std::size_t{firmware[0]} + 2u);
    chip_.write_reg(kPowerUpAddress, kPowerUpValue);

    auto upper = std::uint32_t{0u};  // added to the address of each data record
    while (true) {
      if (rest.size() < 4u) {
        return bad;
      }
      const auto count = std::size_t{rest[0]};
      const auto address = (std::uint32_t{rest[1]} << 8u) | rest[2];
      const auto type = rest[3];
      rest = rest.subspan(4u);
      if (count == 0u || type == kEndOfData) {
        return {};
      }
      if (rest.size() < count) {
        return bad;
      }
      const auto data = rest.first(count);
      rest = rest.subspan(count);
      if (!load_record(type, address, data, upper)) {
        return bad;
      }
    }
  }

  // Writes any range in the whole words and pages that the chip takes, keeping the bytes around it.
  void write_unaligned(std::uint32_t address, std::span<const std::uint8_t> data) noexcept {
    auto block = std::array<std::uint8_t, kBlockSize>{};
    while (!data.empty()) {
      const auto start = address & ~3u;
      const auto lead = std::size_t{address - start};
      const auto room = std::min(kBlockSize, std::size_t{0x1000u - (start & 0xfffu)});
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

  [[nodiscard]] bool wait_for(std::uint32_t bit) noexcept {
    for (auto poll = 0u; poll <= kPolls; ++poll) {
      if ((chip_.read_reg(kBtControl) & bit) != 0u) {
        return true;
      }
      chip_.delay_ms(1u);
    }
    return false;
  }

  // The register is only written here, and never read back: the chip can corrupt such a read while Wi-Fi is busy.
  void set_host_control(std::uint32_t value) noexcept {
    host_control_ = value;
    chip_.write_reg(kHostControl, value);
  }
  void interrupt_chip() noexcept { set_host_control(host_control_ ^ kDataValid); }

  [[nodiscard]] std::expected<void, BtBusError> wake() noexcept {
    if ((host_control_ & kWake) == 0u) {
      set_host_control(host_control_ | kWake);
    }
    if (!wait_for(kAwake)) {
      return std::unexpected(BtBusError::Timeout);
    }
    return {};
  }

  [[nodiscard]] std::expected<Indices, BtBusError> indices() noexcept {
    for (auto attempt = 0u; attempt < kReadTries; ++attempt) {
      auto bytes = std::array<std::uint8_t, 16>{};
      chip_.read(ram_base_ + kIndices, bytes);
      const auto view = std::span<const std::uint8_t>{bytes};
      const auto result = Indices{word(view), word(view.subspan(4u)), word(view.subspan(8u)), word(view.subspan(12u))};
      const auto all = std::array{result.to_chip_in, result.to_chip_out, result.to_host_in, result.to_host_out};
      if (std::ranges::all_of(all, [](std::uint32_t index) { return index < kRingSize && index % 4u == 0u; })) {
        return result;
      }
    }
    return std::unexpected(BtBusError::Corrupt);
  }

  // `count` bytes of the ring to the host, from the word at `offset`.
  void read_ring(std::uint32_t offset, std::span<std::uint8_t> out, std::size_t count) noexcept {
    auto block = std::array<std::uint8_t, kBlockSize>{};
    for (auto done = std::size_t{0u}; done < count;) {
      const auto size = std::min({padded(count - done), kBlockSize, std::size_t{kRingSize - offset}});
      chip_.read(ram_base_ + kToHostRing + offset, std::span{block}.first(size));
      const auto used = std::min(size, count - done);
      std::ranges::copy(std::span{block}.first(used), out.begin() + static_cast<std::ptrdiff_t>(done));
      done += used;
      offset = (offset + static_cast<std::uint32_t>(size)) & (kRingSize - 1u);
    }
  }

  void release(std::uint32_t new_out) noexcept {
    chip_.write_reg(ram_base_ + kIndices + 12u, new_out);
    interrupt_chip();
  }

  Chip& chip_;
  std::uint32_t ram_base_{0u};
  std::uint32_t host_control_{0u};
};

}  // namespace cyw43

#endif
