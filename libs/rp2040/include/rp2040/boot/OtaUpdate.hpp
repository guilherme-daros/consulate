#ifndef CONSULATE_RP2040_BOOT_OTA_UPDATE_HPP
#define CONSULATE_RP2040_BOOT_OTA_UPDATE_HPP

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/OtaImageWriter.hpp"
#include "rp2040/boot/OtaSlots.hpp"
#include "rp2040/boot/OtaStatus.hpp"
#include "rp2040/boot/Signing.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/hal/Flash.hpp"

// Installing a new signed application from inside the running one (an over-the-air update): the same checks the
// bootloader makes for a signed UART install, done by the application, which owns the network connection.
//
// There is no radio here: whatever fetches the bytes (Wi-Fi, a UART bridge, a test) feeds them in. The sequence is
//
//   auto update = OtaUpdater{flash, public_key, running_image_address()};
//   update.begin(header_prefix, relocs);          // the first 64 bytes of the .rpimg and its relocation offsets
//   while (more) { update.write(chunk); }         // the image, any chunk size
//   update.finish(signature, /*trial=*/true);     // verify, mark the slot Written, make it the one to boot
//   // reboot: the bootloader starts the new image as a trial; it must call confirm() or it is rolled back
//
// An .rpimg file is header, image, relocation offsets. The offsets sit at the end of the file but are needed before the
// first page is programmed (each page is relocated as it is written), so they are fetched first: the server tells the
// client where they are (file offset 160 + image size, 4 bytes each), or serves the three parts separately. `relocs`
// must stay alive until finish() or abort(): the updater keeps a span, not a copy.
//
// What it guarantees, like the bootloader: pages are programmed in order and read back, and the relocation offsets are
// hashed as they are applied (so flash holds exactly the relocated bytes that were signed, even if the caller's list
// changes); the target slot is Empty in the table from before the first erase until a good signature has been checked.
// An update that dies half way (power cut, lost connection) leaves the running image and the active slot untouched; the
// target slot stays Empty (whatever older image it held is gone, and so is its role as a way back). It writes only to a
// slot that is not running and not protected.
//
// Cost: about 0.7 KB of state in the object, and about 3 KB of stack inside finish() for the signature check.
//
// Flash writes go through hal::Flash: interrupts are masked for an erase / program (a few milliseconds each) and the
// second core must not be executing from flash then: hold it with hal::CoreLockout first, as for confirm(). An erase
// of the whole slot is done at begin(), so begin() is the call that stalls the longest (about 45 ms per 4 KB sector on
// a Pico: a 512 KB image is seconds), and a held core stands still for all of it. Signature verification in finish()
// takes 2.7 s at 125 MHz and does not yield.

namespace rp2040::boot {

namespace detail {

// Word aligned, in order without repeats, and inside the image.
[[nodiscard]] constexpr bool ota_relocs_are_valid(std::span<const std::uint32_t> relocs,
                                                  std::uint32_t image_size) noexcept {
  auto minimum = std::uint64_t{0u};
  for (const auto offset : relocs) {
    if ((offset & 3u) != 0u || offset < minimum || static_cast<std::uint64_t>(offset) + 4u > image_size) {
      return false;
    }
    minimum = static_cast<std::uint64_t>(offset) + 1u;
  }
  return true;
}

// What can be said about an image without the slot table.
[[nodiscard]] constexpr OtaStatus check_ota_header(const SignedHeader& header, std::span<const std::uint32_t> relocs,
                                                   std::uint32_t key_id) noexcept {
  if (header.key_id != key_id) {
    return OtaStatus::WrongKey;
  }
  if (header.reloc_count != relocs.size() || header.image_size == 0u || header.reloc_count > header.image_size / 4u ||
      (header.link_base % hal::kFlashSectorSize) != 0u) {
    return OtaStatus::BadHeader;
  }
  // An early look; OtaRelocs checks and hashes each offset again as it is applied, because the caller owns the list.
  return ota_relocs_are_valid(relocs, header.image_size) ? OtaStatus::Ok : OtaStatus::BadRelocs;
}

}  // namespace detail

template <typename FlashBackend>
class OtaUpdater {
 public:
  // `running_address`: any flash address inside the running image (running_image_address() on the device).
  OtaUpdater(FlashBackend& flash, std::span<const std::uint8_t, ed25519::kPublicKeyBytes> public_key,
             std::uint32_t running_address) noexcept
      : slots_{flash, running_address}, writer_{flash}, key_id_{boot::key_id_of(public_key)} {
    std::copy(public_key.begin(), public_key.end(), key_.begin());
  }

  OtaUpdater(const OtaUpdater&) = delete;
  OtaUpdater& operator=(const OtaUpdater&) = delete;

  // The slot an update would go to: the first one that is not running and can be rewritten (else the first one that is
  // not running, which begin() will then refuse as busy), or nothing.
  [[nodiscard]] static std::optional<std::uint8_t> inactive_slot(const TableRecord& rec,
                                                                 std::uint32_t address) noexcept {
    return detail::find_inactive_slot(rec, address);
  }

  [[nodiscard]] bool busy() const noexcept { return state_ == State::Receiving; }
  // Another number for every update that has begun, for those who share the updater.
  [[nodiscard]] std::uint32_t session() const noexcept { return session_; }

  // Whether this image runs already, or failed its trial. The header is not proven by anything yet.
  [[nodiscard]] Known known(const SignedHeader& header) noexcept { return slots_.known(header); }
  // The slot being written (valid while busy()).
  [[nodiscard]] std::uint8_t slot() const noexcept { return slot_; }
  // Image bytes accepted so far, and the total the header announced.
  [[nodiscard]] std::uint32_t received() const noexcept { return received_; }
  [[nodiscard]] std::uint32_t total() const noexcept { return header_.image_size; }

  // Checks the header and the relocation offsets, empties the target slot in the table, and erases it.
  [[nodiscard]] OtaStatus begin(std::span<const std::uint8_t, kSignedPrefixBytes> prefix,
                                std::span<const std::uint32_t> relocs) noexcept {
    const auto header = parse_signed_header(prefix);
    if (!header.has_value()) {
      return OtaStatus::BadHeader;
    }
    if (const auto status = detail::check_ota_header(*header, relocs, key_id_); status != OtaStatus::Ok) {
      return status;
    }
    const auto target = slots_.find_target(*header);
    if (!target.has_value()) {
      return target.error();
    }
    abort();  // not before: what is refused does not end another one
    const auto slot_offset = slots_.offset_of(*target);
    if (const auto status = slots_.clear(*target, slot_offset, header->image_size); status != OtaStatus::Ok) {
      return status;
    }

    header_ = *header;
    std::copy(prefix.begin(), prefix.end(), prefix_.begin());
    writer_.begin(slot_offset, *header, relocs);
    slot_ = *target;
    received_ = 0u;
    ++session_;
    state_ = State::Receiving;
    return OtaStatus::Ok;
  }

  // The next bytes of the image, in order, in chunks of any size. Any error ends the update.
  [[nodiscard]] OtaStatus write(std::span<const std::uint8_t> data) noexcept {
    if (state_ != State::Receiving) {
      return OtaStatus::BadState;
    }
    if (data.size() > header_.image_size - received_) {
      abort();
      return OtaStatus::TooMuchData;
    }
    received_ += static_cast<std::uint32_t>(data.size());
    const auto status = writer_.write(data);
    if (status != OtaStatus::Ok) {
      abort();
    }
    return status;
  }

  // The whole image has been written: checks the signature, and only then lets the table call the slot Written and
  // make it the one to boot (`trial`: it must confirm itself, see confirm()). Any failure leaves the slot Empty.
  [[nodiscard]] OtaStatus finish(std::span<const std::uint8_t, ed25519::kSignatureBytes> signature,
                                 bool trial = true) noexcept {
    if (state_ != State::Receiving) {
      return OtaStatus::BadState;
    }
    if (received_ != header_.image_size) {
      return OtaStatus::Incomplete;  // the update stays open: more data may follow
    }
    const auto status = complete(signature, trial);
    abort();  // back to idle, whatever the outcome
    return status;
  }

  // Gives the update up (also called by every failure). The slot stays Empty.
  void abort() noexcept { state_ = State::Idle; }

 private:
  enum class State : std::uint8_t { Idle, Receiving };

  // Nothing but a good signature leads to the slot being installed.
  [[nodiscard]] OtaStatus complete(std::span<const std::uint8_t, ed25519::kSignatureBytes> signature,
                                   bool trial) noexcept {
    if (const auto status = writer_.finish(); status != OtaStatus::Ok) {
      return status;
    }
    if (!ed25519::verify(key_, writer_.signed_digest(prefix_), signature)) {
      return OtaStatus::BadSignature;
    }
    return slots_.install(slot_, writer_.slot_offset(), header_, trial);
  }

  detail::OtaSlots<FlashBackend> slots_;
  detail::OtaImageWriter<FlashBackend> writer_;
  std::uint32_t key_id_;
  std::array<std::uint8_t, ed25519::kPublicKeyBytes> key_{};
  State state_ = State::Idle;
  std::uint32_t session_ = 0u;

  SignedHeader header_{};
  std::array<std::uint8_t, kSignedPrefixBytes> prefix_{};
  std::uint8_t slot_ = 0u;
  std::uint32_t received_ = 0u;
};

}  // namespace rp2040::boot

#endif
