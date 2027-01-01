#ifndef CONSULATE_RP2040_BOOT_OTA_RECEIVER_HPP
#define CONSULATE_RP2040_BOOT_OTA_RECEIVER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/OtaUpdate.hpp"

// A byte-stream front end for OtaUpdater: the host pushes a signed .rpimg as frames, the device answers each with one
// status byte. It is the transport the OTA demo uses over USB CDC (scripts/flash is the other end), and the shape
// any real transport (a socket, a UART bridge) can copy: it holds no I/O, you feed it bytes and send back its replies.
//
//   frame   = tag (1 byte) | payload length (u16, little-endian, at most kMaxPayload) | payload
//   reply   = one byte: an OtaStatus (0 = Ok), or one of the Reply codes below
//
//   'P' prefix      64 bytes: the first 64 bytes of the .rpimg. Starts a new update (drops an unfinished one).
//   'R' relocs      4 * n bytes: relocation offsets (u32 little-endian), appended in order. Send them after 'P'.
//   'S' start       no payload: begin() with the prefix and offsets so far; erases the target slot (takes a while).
//                   Uses the prefix up: another start needs another 'P'.
//   'W' write       the next bytes of the image, in order.
//   'F' finish      64 bytes of signature + 1 byte (non-zero: install as a trial): verifies and installs.
//   'A' abort       no payload: gives the update up. Also a harmless way to ask "is anybody there?".
//
// The updater may have another user (OtaFetcher). Of an update that is not from here only 'S' takes notice: it ends it.
// After a reply that is not Ok the update is over (OtaUpdater ends it); the host starts again with 'P'. A frame that is
// malformed (unknown tag, wrong payload size, a length over kMaxPayload) gets BadFrame and the stream is not
// resynchronised: the host should close and reopen. reset() drops a half-received frame (call it after a pause).
// `MaxRelocs` words of relocation offsets are kept here for the updater, which keeps a span of them until finish().

namespace rp2040::boot {

enum class OtaReply : std::uint8_t {
  BadFrame = 0xF0u,       // unknown tag, wrong payload size, or a length that does not fit
  TooManyRelocs = 0xF1u,  // more offsets than this device can hold
  BadOrder = 0xF2u,       // 'S' before 'P'
};

template <typename Updater, std::size_t MaxRelocs>
class OtaReceiver {
 public:
  static constexpr std::size_t kMaxPayload = 512u;

  explicit OtaReceiver(Updater& updater) noexcept : updater_{updater} {}

  // One byte of the stream. Returns the reply once a frame is complete.
  [[nodiscard]] std::optional<std::uint8_t> feed(std::uint8_t byte) noexcept {
    if (header_fill_ < header_.size()) {
      header_[header_fill_++] = byte;
      if (header_fill_ < header_.size()) {
        return std::nullopt;
      }
      payload_size_ = read_u16_le(&header_[1]);
      payload_fill_ = 0u;
      if (payload_size_ > kMaxPayload) {
        header_fill_ = 0u;
        return static_cast<std::uint8_t>(OtaReply::BadFrame);
      }
      return payload_size_ == 0u ? std::optional{complete()} : std::nullopt;
    }
    payload_[payload_fill_++] = byte;
    return payload_fill_ == payload_size_ ? std::optional{complete()} : std::nullopt;
  }

  // True while part of a frame has arrived.
  [[nodiscard]] bool in_frame() const noexcept { return header_fill_ != 0u; }
  // Drops a half-received frame (the host went quiet); the update itself is left as it is.
  void reset() noexcept { header_fill_ = 0u; }
  // The host is gone: drops its update too, but not one that somebody else began. The next one starts with 'P'.
  void abort() noexcept {
    reset();
    drop_update();
    have_prefix_ = false;
  }

  // The last 'F' installed an update: the caller reboots into it once the reply has been sent.
  [[nodiscard]] bool installed() const noexcept { return installed_; }
  // An update is open (an image is being received): a progress light can follow this.
  [[nodiscard]] bool receiving() const noexcept { return updater_.busy(); }

 private:
  // The updater may be shared (OtaFetcher). An update that somebody else began ends only with 'S', which begins this
  // one.
  [[nodiscard]] bool owns_update() const noexcept { return updater_.busy() && session_ == updater_.session(); }
  void drop_update() noexcept {
    if (owns_update()) {
      updater_.abort();
    }
  }
  [[nodiscard]] OtaStatus begin() noexcept {
    const auto status = updater_.begin(prefix_, std::span<const std::uint32_t>{relocs_.data(), reloc_count_});
    if (status == OtaStatus::Ok) {
      session_ = updater_.session();
    }
    return status;
  }

  [[nodiscard]] std::uint8_t take_prefix(std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != prefix_.size()) {
      return static_cast<std::uint8_t>(OtaReply::BadFrame);
    }
    drop_update();
    std::copy(payload.begin(), payload.end(), prefix_.begin());
    reloc_count_ = 0u;
    have_prefix_ = true;
    return 0u;
  }

  [[nodiscard]] std::uint8_t start(std::span<const std::uint8_t> payload) noexcept {
    if (!payload.empty()) {
      return static_cast<std::uint8_t>(OtaReply::BadFrame);
    }
    if (!have_prefix_) {
      return static_cast<std::uint8_t>(OtaReply::BadOrder);
    }
    have_prefix_ = false;
    return static_cast<std::uint8_t>(begin());
  }

  [[nodiscard]] std::uint8_t finish(std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != ed25519::kSignatureBytes + 1u) {
      return static_cast<std::uint8_t>(OtaReply::BadFrame);
    }
    if (!owns_update()) {
      return static_cast<std::uint8_t>(OtaStatus::BadState);
    }
    const auto status = updater_.finish(
        std::span<const std::uint8_t, ed25519::kSignatureBytes>{payload.data(), ed25519::kSignatureBytes},
        payload[ed25519::kSignatureBytes] != 0u);
    installed_ = status == OtaStatus::Ok;
    return static_cast<std::uint8_t>(status);
  }

  [[nodiscard]] std::uint8_t add_relocs(std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() % 4u != 0u) {
      return static_cast<std::uint8_t>(OtaReply::BadFrame);
    }
    if (reloc_count_ + payload.size() / 4u > relocs_.size()) {
      return static_cast<std::uint8_t>(OtaReply::TooManyRelocs);
    }
    for (auto i = std::size_t{0u}; i < payload.size(); i += 4u) {
      relocs_[reloc_count_++] = read_u32_le(&payload[i]);
    }
    return 0u;
  }

  [[nodiscard]] std::uint8_t complete() noexcept {
    header_fill_ = 0u;
    const auto payload = std::span<const std::uint8_t>{payload_.data(), payload_size_};
    switch (header_[0]) {
      case 'P':
        return take_prefix(payload);
      case 'R':
        return add_relocs(payload);
      case 'S':
        return start(payload);
      case 'W':
        return static_cast<std::uint8_t>(owns_update() ? updater_.write(payload) : OtaStatus::BadState);
      case 'F':
        return finish(payload);
      case 'A':
        if (!payload.empty()) {
          return static_cast<std::uint8_t>(OtaReply::BadFrame);
        }
        drop_update();
        have_prefix_ = false;
        return 0u;
      default:
        return static_cast<std::uint8_t>(OtaReply::BadFrame);
    }
  }

  Updater& updater_;
  std::array<std::uint8_t, 3> header_{};
  std::size_t header_fill_ = 0u;
  std::size_t payload_size_ = 0u;
  std::size_t payload_fill_ = 0u;
  std::array<std::uint8_t, kMaxPayload> payload_{};
  std::array<std::uint8_t, kSignedPrefixBytes> prefix_{};
  bool have_prefix_ = false;
  std::array<std::uint32_t, MaxRelocs> relocs_{};
  std::size_t reloc_count_ = 0u;
  std::optional<std::uint32_t> session_{};  // of the update that this one began
  bool installed_ = false;
};

}  // namespace rp2040::boot

#endif
