#ifndef CONSULATE_RP2040_HAL_SPITRANSFER_HPP
#define CONSULATE_RP2040_HAL_SPITRANSFER_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rp2040::hal::detail {

// One full-duplex transfer over the PL022 FIFOs, moved on a byte at a time (used by Spi::transfer).
// The spans have the same length, or one of them is empty.
template <typename Regs>
class SpiTransfer {
 public:
  SpiTransfer(Regs& regs, std::span<const std::byte> tx, std::span<std::byte> rx) noexcept
      : regs_(regs), tx_(tx), rx_(rx), len_(std::max(tx.size(), rx.size())), tx_remaining_(len_), rx_remaining_(len_) {}

  [[nodiscard]] std::size_t size() const noexcept { return len_; }
  [[nodiscard]] bool done() const noexcept { return rx_remaining_ == 0u && tx_remaining_ == 0u; }

  // Sends and receives at most one byte each. False when the FIFOs let neither happen.
  [[nodiscard]] bool step() noexcept {
    const auto sent = send_next();
    const auto received = receive_next();
    return sent || received;
  }

 private:
  // Without data to send the line stays high; without room for what comes in it is dropped.
  [[nodiscard]] std::uint8_t byte_to_send(std::size_t index) const noexcept {
    return index < tx_.size() ? std::to_integer<std::uint8_t>(tx_[index]) : std::uint8_t{0xffu};
  }

  void keep_received(std::size_t index, std::byte value) noexcept {
    if (index < rx_.size()) {
      rx_[index] = value;
    }
  }

  // Only as much is under way as the receive FIFO can hold.
  [[nodiscard]] bool send_next() noexcept {
    constexpr std::size_t kFifoDepth = 8u;
    if (tx_remaining_ == 0u || !regs_.sspsr.template read<typename Regs::Sspsr::Tnf>() ||
        (rx_remaining_ - tx_remaining_) >= kFifoDepth) {
      return false;
    }
    regs_.sspdr.write_raw(byte_to_send(len_ - tx_remaining_));
    --tx_remaining_;
    return true;
  }

  [[nodiscard]] bool receive_next() noexcept {
    if (rx_remaining_ == 0u || !regs_.sspsr.template read<typename Regs::Sspsr::Rne>()) {
      return false;
    }
    keep_received(len_ - rx_remaining_, static_cast<std::byte>(regs_.sspdr.read() & 0xffu));
    --rx_remaining_;
    return true;
  }

  Regs& regs_;
  std::span<const std::byte> tx_;
  std::span<std::byte> rx_;
  std::size_t len_;
  std::size_t tx_remaining_;
  std::size_t rx_remaining_;
};

}  // namespace rp2040::hal::detail

#endif
