#ifndef CONSULATE_RP2040_BOOT_OTA_FILE_PARTS_HPP
#define CONSULATE_RP2040_BOOT_OTA_FILE_PARTS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/OtaStatus.hpp"
#include "rp2040/boot/Signing.hpp"
#include "rp2040/hal/Flash.hpp"

// The parts of an .rpimg file as OtaFetcher asks for them: the header, the relocation offsets from the end of the file,
// then the image. The first two are kept here, the image goes straight to the updater.

namespace rp2040::boot::detail {

enum class OtaFetchStage : std::uint8_t { Idle, Header, Relocs, Image };

template <std::size_t MaxRelocs>
class OtaFileParts {
 public:
  [[nodiscard]] const SignedHeader& header() const noexcept { return header_; }

  [[nodiscard]] std::span<const std::uint8_t, kSignedPrefixBytes> prefix() const noexcept {
    return std::span{file_header_}.template first<kSignedPrefixBytes>();
  }

  [[nodiscard]] std::span<const std::uint8_t, ed25519::kSignatureBytes> signature() const noexcept {
    return std::span{file_header_}.template subspan<kSignatureAt, ed25519::kSignatureBytes>();
  }

  [[nodiscard]] std::span<const std::uint32_t> relocs() const noexcept {
    return std::span{relocs_}.first(header_.reloc_count);
  }

  // Asks the source for what is missing of this stage's part of the file. `received`: of the image.
  template <typename Source>
  void ask(Source& source, OtaFetchStage stage, std::uint32_t received, std::uint64_t now_us) noexcept {
    switch (stage) {
      case OtaFetchStage::Header:
        filled_ = 0u;
        source.start(0u, kHeaderBytes, now_us);
        break;
      case OtaFetchStage::Relocs:
        source.start(kHeaderBytes + header_.image_size + filled_, header_.reloc_count * 4u - filled_, now_us);
        break;
      case OtaFetchStage::Image:
        source.start(kHeaderBytes + received, header_.image_size - received, now_us);
        break;
      default:
        break;
    }
  }

  void add_header_bytes(std::span<const std::uint8_t> data) noexcept {
    for (const auto byte : data) {
      file_header_[filled_] = byte;
      ++filled_;
    }
  }

  void add_reloc_bytes(std::span<const std::uint8_t> data) noexcept {
    for (const auto byte : data) {
      auto& offset = relocs_[filled_ / 4u];
      offset = (filled_ % 4u == 0u ? 0u : offset) | static_cast<std::uint32_t>(byte) << (filled_ % 4u * 8u);
      ++filled_;
    }
  }

  // What the header that has arrived says. `total`: the size of the file, if known.
  [[nodiscard]] std::expected<SignedHeader, OtaStatus> read_header(std::optional<std::uint32_t> total) const noexcept {
    const auto header = parse_signed_header(prefix());
    // The updater looks closer. This is so that the numbers can be used until then.
    if (!header || header->image_size > hal::kFlashSizeBytes) {
      return std::unexpected(OtaStatus::BadHeader);
    }
    if (header->reloc_count > relocs_.size()) {
      return std::unexpected(OtaStatus::BadRelocs);
    }
    if (total && *total != file_size(*header)) {
      return std::unexpected(OtaStatus::BadHeader);
    }
    return *header;
  }

  // The relocation offsets are next.
  void accept(const SignedHeader& header) noexcept {
    header_ = header;
    filled_ = 0u;
  }

  // Whether the file on the server is not the one that the accepted header is from.
  [[nodiscard]] bool has_changed(std::optional<std::uint32_t> total) const noexcept {
    return total && *total != file_size(header_);
  }

 private:
  static constexpr std::uint32_t kHeaderBytes = 160u;
  static constexpr std::size_t kSignatureAt = 96u;

  // The three parts of the file. The numbers of the header have to be sane.
  [[nodiscard]] static std::uint32_t file_size(const SignedHeader& header) noexcept {
    return kHeaderBytes + header.image_size + header.reloc_count * 4u;
  }

  SignedHeader header_{};
  std::array<std::uint8_t, kHeaderBytes> file_header_{};
  std::uint32_t filled_ = 0u;  // bytes of the header or the relocation offsets
  std::array<std::uint32_t, MaxRelocs> relocs_{};
};

}  // namespace rp2040::boot::detail

#endif
