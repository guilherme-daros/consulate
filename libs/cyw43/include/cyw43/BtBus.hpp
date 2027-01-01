#ifndef CONSULATE_CYW43_BT_BUS_HPP
#define CONSULATE_CYW43_BT_BUS_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "cyw43/BtFirmware.hpp"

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
  static constexpr std::size_t kBlockSize = detail::kBtBlockSize;
  static constexpr std::uint32_t kRingSize = 0x1000u;
  static constexpr std::size_t kHeaderSize = 4u;  // length (3 bytes), packet type
  // A read can come back corrupted while Wi-Fi is busy, so what makes no sense is read again, this often in all.
  static constexpr unsigned kReadTries = 4u;

  static constexpr std::uint32_t kFirmwareBase = detail::kBtFirmwareBase;
  static constexpr std::uint32_t kPowerUpAddress = detail::kBtPowerUpAddress;
  static constexpr std::uint32_t kPowerUpValue = detail::kBtPowerUpValue;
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
    if (!detail::BtFirmwareLoader<Chip>{chip_}.load(firmware)) {
      return std::unexpected(BtBusError::BadFirmware);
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
    const auto total = detail::padded(kHeaderSize + packet.size());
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
    release((offset + static_cast<std::uint32_t>(detail::padded(length))) & (kRingSize - 1u));
    if (length > buffer.size()) {
      return std::unexpected(BtBusError::TooLong);
    }
    return Packet{header[3], length};
  }

 private:
  static constexpr std::uint32_t kStartDelayMs = 150u;
  static constexpr unsigned kPolls = 300u;  // a millisecond apart

  struct Indices {
    std::uint32_t to_chip_in;
    std::uint32_t to_chip_out;
    std::uint32_t to_host_in;
    std::uint32_t to_host_out;
  };

  // Whether a packet of this length is among the `waiting` bytes. Compared without padding first: a huge length must
  // not overflow it.
  [[nodiscard]] static constexpr bool is_complete(std::size_t length, std::uint32_t waiting) noexcept {
    return waiting >= kHeaderSize && length <= waiting - kHeaderSize && detail::padded(length) <= waiting - kHeaderSize;
  }

  [[nodiscard]] static constexpr std::uint32_t word(std::span<const std::uint8_t> bytes) noexcept {
    return std::uint32_t{bytes[0]} | (std::uint32_t{bytes[1]} << 8u) | (std::uint32_t{bytes[2]} << 16u) |
           (std::uint32_t{bytes[3]} << 24u);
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
      if (std::ranges::all_of(all, [](std::uint32_t index) {
            return index < kRingSize && index % 4u == 0u;
          })) {
        return result;
      }
    }
    return std::unexpected(BtBusError::Corrupt);
  }

  // `count` bytes of the ring to the host, from the word at `offset`.
  void read_ring(std::uint32_t offset, std::span<std::uint8_t> out, std::size_t count) noexcept {
    auto block = std::array<std::uint8_t, kBlockSize>{};
    for (auto done = std::size_t{0u}; done < count;) {
      const auto size = std::min({detail::padded(count - done), kBlockSize, std::size_t{kRingSize - offset}});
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
