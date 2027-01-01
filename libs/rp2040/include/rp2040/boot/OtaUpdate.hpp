#ifndef CONSULATE_RP2040_BOOT_OTA_UPDATE_HPP
#define CONSULATE_RP2040_BOOT_OTA_UPDATE_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "rp2040/boot/AppSlot.hpp"
#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/Relocate.hpp"
#include "rp2040/boot/Sha256.hpp"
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

enum class OtaStatus : std::uint8_t {
  Ok = 0u,
  NoTable,       // the device has no valid slot table (it was not installed by the bootloader)
  NoSlot,        // there is no slot other than the running one
  SlotBusy,      // that slot is protected: it is the only way back from a trial
  BadHeader,     // not a signed .rpimg header, or its counts do not match what was supplied
  WrongKey,      // signed by a key this device does not trust
  TooLarge,      // the image does not fit the slot
  BadRelocs,     // the relocation offsets are not strictly ascending words inside the image
  BadState,      // called out of order, or the table changed under the update
  TooMuchData,   // more bytes than the header announced
  Incomplete,    // finish() before all of the image arrived
  FlashFailed,   // an erase or program failed, or a page did not read back as written
  TableFailed,   // the slot table could not be written
  BadSignature,  // the signature does not match the data
  BadImage,      // the image has no sane vector table
  TooOld,        // a newer version has been confirmed on this device
};

[[nodiscard]] constexpr const char* name(OtaStatus status) noexcept {
  switch (status) {
    case OtaStatus::Ok:
      return "ok";
    case OtaStatus::NoTable:
      return "not started by the bootloader";
    case OtaStatus::NoSlot:
      return "no other slot";
    case OtaStatus::SlotBusy:
      return "the other slot is the only way back";
    case OtaStatus::BadHeader:
      return "not a signed image";
    case OtaStatus::WrongKey:
      return "signed with another key";
    case OtaStatus::TooLarge:
      return "too large for the slot";
    case OtaStatus::BadRelocs:
      return "damaged relocation offsets, or too many";
    case OtaStatus::BadState:
      return "out of order";
    case OtaStatus::TooMuchData:
      return "more data than announced";
    case OtaStatus::Incomplete:
      return "not all of it came";
    case OtaStatus::FlashFailed:
      return "the flash did not take it";
    case OtaStatus::TableFailed:
      return "the slot table could not be written";
    case OtaStatus::BadSignature:
      return "wrong signature";
    case OtaStatus::BadImage:
      return "not a program";
    case OtaStatus::TooOld:
      return "older than what has been confirmed here";
  }
  return "unknown";
}

// What the slot table knows about an image, by its build id.
enum class Known : std::uint8_t { No, Running, Failed };

template <typename FlashBackend>
class OtaUpdater {
 public:
  // `running_address`: any flash address inside the running image (running_image_address() on the device).
  OtaUpdater(FlashBackend& flash, std::span<const std::uint8_t, ed25519::kPublicKeyBytes> public_key,
             std::uint32_t running_address) noexcept
      : flash_{flash}, store_{flash}, running_address_{running_address}, key_id_{boot::key_id_of(public_key)} {
    std::copy(public_key.begin(), public_key.end(), key_.begin());
  }

  OtaUpdater(const OtaUpdater&) = delete;
  OtaUpdater& operator=(const OtaUpdater&) = delete;

  // The slot an update would go to: the first one that is not running and can be rewritten (else the first one that is
  // not running, which begin() will then refuse as busy), or nothing.
  [[nodiscard]] static std::optional<std::uint8_t> inactive_slot(const TableRecord& rec,
                                                                 std::uint32_t address) noexcept {
    const auto running = slot_containing(rec, address);
    const auto avoid = running.has_value() ? *running : rec.active;
    auto first = std::optional<std::uint8_t>{};
    for (auto i = std::uint8_t{0u}; i < rec.slot_count; ++i) {
      if (i == avoid) {
        continue;
      }
      if (!is_protected(rec, i)) {
        return i;  // a slot that can be rewritten
      }
      if (!first.has_value()) {
        first = i;  // otherwise the first other one, so that begin() reports SlotBusy
      }
    }
    return first;
  }

  [[nodiscard]] bool busy() const noexcept { return state_ == State::Receiving; }
  // Another number for every update that has begun, for those who share the updater.
  [[nodiscard]] std::uint32_t session() const noexcept { return session_; }

  // Whether this image runs already, or failed its trial. The header is not proven by anything yet.
  [[nodiscard]] Known known(const SignedHeader& header) noexcept {
    if (!store_.load()) {
      return Known::No;
    }
    const auto& table = store_.record();
    const auto running = slot_containing(table, running_address_);
    if (running && table.slots[*running].build_id == header.build_id) {
      return Known::Running;
    }
    const auto slots = std::span{table.slots}.first(table.slot_count);
    const auto has_failed = std::ranges::any_of(
        slots, [&](const SlotEntry& slot) { return slot.state == SlotState::Bad && slot.build_id == header.build_id; });
    return has_failed ? Known::Failed : Known::No;
  }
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
    if (const auto status = check(*header, relocs); status != OtaStatus::Ok) {
      return status;
    }
    const auto target = find_target(*header);
    if (!target.has_value()) {
      return target.error();
    }
    abort();  // not before: what is refused does not end another one
    const auto slot_offset = store_.record().slots[*target].offset;
    if (const auto status = clear_slot(*target, slot_offset, header->image_size); status != OtaStatus::Ok) {
      return status;
    }

    header_ = *header;
    std::copy(prefix.begin(), prefix.end(), prefix_.begin());
    relocs_ = relocs;
    reloc_hash_ = Sha256{};
    next_min_ = 0u;
    image_hash_ = Sha256{};
    slot_ = *target;
    slot_offset_ = slot_offset;
    delta_ = static_cast<std::uint32_t>(hal::kFlashXipBase + slot_offset) - header->link_base;
    received_ = 0u;
    programmed_ = 0u;
    fill_ = 0u;
    next_reloc_ = 0u;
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
    image_hash_.update(data);
    received_ += static_cast<std::uint32_t>(data.size());
    while (!data.empty()) {
      const auto room = page_.size() - fill_;
      const auto take = std::min(room, data.size());
      std::copy_n(data.begin(), take, page_.begin() + static_cast<std::ptrdiff_t>(fill_));
      fill_ += take;
      data = data.subspan(take);
      if (fill_ == page_.size()) {
        if (const auto status = flush(); status != OtaStatus::Ok) {
          abort();
          return status;
        }
      }
    }
    return OtaStatus::Ok;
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
    if (fill_ > 0u) {
      if (const auto status = flush(); status != OtaStatus::Ok) {
        abort();
        return status;
      }
    }
    if (next_reloc_ != relocs_.size()) {
      abort();
      return OtaStatus::BadRelocs;  // offsets that never fell inside a page that was written
    }
    auto outer = Sha256{};
    outer.update(prefix_);
    outer.update(image_hash_.finish());
    outer.update(reloc_hash_.finish());  // the offsets as they were applied, not as they were announced
    if (!ed25519::verify(key_, outer.finish(), signature)) {
      abort();
      return OtaStatus::BadSignature;
    }
    const auto status = install(trial);
    abort();  // back to idle, whatever the outcome
    return status;
  }

  // Gives the update up (also called by every failure). The slot stays Empty.
  void abort() noexcept { state_ = State::Idle; }

 private:
  // Word aligned, in order without repeats, and inside the image.
  [[nodiscard]] static constexpr bool relocs_are_valid(std::span<const std::uint32_t> relocs,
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

  // What can be said without the slot table.
  [[nodiscard]] OtaStatus check(const SignedHeader& header, std::span<const std::uint32_t> relocs) const noexcept {
    if (header.key_id != key_id_) {
      return OtaStatus::WrongKey;
    }
    if (header.reloc_count != relocs.size() || header.image_size == 0u || header.reloc_count > header.image_size / 4u ||
        (header.link_base % hal::kFlashSectorSize) != 0u) {
      return OtaStatus::BadHeader;
    }
    // An early look; flush() checks and hashes each offset again as it is applied, because the caller owns the list.
    return relocs_are_valid(relocs, header.image_size) ? OtaStatus::Ok : OtaStatus::BadRelocs;
  }

  // The slot for the image, by the table as it is in the flash now.
  [[nodiscard]] std::expected<std::uint8_t, OtaStatus> find_target(const SignedHeader& header) noexcept {
    if (!store_.load()) {
      return std::unexpected(OtaStatus::NoTable);
    }
    if (!is_new_enough(store_.record(), header.app_version)) {
      return std::unexpected(OtaStatus::TooOld);
    }
    // Running a slot that is not the active one (the GP15 override) is not a state to update from.
    const auto running = slot_containing(store_.record(), running_address_);
    if (running.has_value() && *running != store_.record().active) {
      return std::unexpected(OtaStatus::BadState);
    }
    const auto target = inactive_slot(store_.record(), running_address_);
    if (!target.has_value()) {
      return std::unexpected(OtaStatus::NoSlot);
    }
    if (header.image_size > store_.record().slots[*target].size) {
      return std::unexpected(OtaStatus::TooLarge);
    }
    return *target;
  }

  // The table calls the slot Empty before its first sector is erased.
  [[nodiscard]] OtaStatus clear_slot(std::uint8_t slot, std::uint32_t slot_offset, std::uint32_t image_size) noexcept {
    auto next = store_.record();
    if (begin_rewrite(next, slot, false) != TableError::None) {
      return OtaStatus::SlotBusy;
    }
    if (!(next == store_.record()) && !store_.commit(next)) {
      return OtaStatus::TableFailed;
    }
    const auto sectors = (image_size + hal::kFlashSectorSize - 1u) / hal::kFlashSectorSize;
    return flash_.erase(slot_offset, sectors * hal::kFlashSectorSize) ? OtaStatus::Ok : OtaStatus::FlashFailed;
  }

  enum class State : std::uint8_t { Idle, Receiving };

  static constexpr std::uint32_t kSramBase = 0x20000000u;
  static constexpr std::uint32_t kSramEnd = 0x20042000u;

  // Takes the offsets that fall inside the buffered page off the list, and hashes them. Returns how many, or nothing if
  // it is not the list that begin() saw.
  [[nodiscard]] std::optional<std::size_t> take_page_relocs(std::span<std::uint16_t> in_page) noexcept {
    auto count = std::size_t{0u};
    while (next_reloc_ < relocs_.size()) {
      const auto offset = relocs_[next_reloc_];  // read once: the list is the caller's
      if (offset >= programmed_ + hal::kFlashPageSize) {
        break;
      }
      if (offset < next_min_ || offset < programmed_ || (offset & 3u) != 0u || count == in_page.size() ||
          static_cast<std::uint64_t>(offset) + 4u > header_.image_size) {
        return std::nullopt;
      }
      auto word = std::array<std::uint8_t, 4>{};
      write_u32_le(word.data(), offset);
      reloc_hash_.update(word);
      next_min_ = offset + 1u;
      in_page[count++] = static_cast<std::uint16_t>(offset - programmed_);
      ++next_reloc_;
    }
    return count;
  }

  // Programs the buffered page (fill_ bytes, padded with 0xFF), relocated, and reads it back.
  [[nodiscard]] OtaStatus flush() noexcept {
    auto page = std::array<std::uint8_t, hal::kFlashPageSize>{};
    page.fill(0xFFu);
    std::copy_n(page_.begin(), fill_, page.begin());
    auto in_page = std::array<std::uint16_t, kMaxPageRelocs>{};
    const auto count = take_page_relocs(in_page);
    if (!count) {
      return OtaStatus::BadRelocs;
    }
    if (!relocate_page(std::span{page}.first(fill_), {in_page.data(), *count}, delta_)) {
      return OtaStatus::BadRelocs;
    }
    if (!flash_.program(slot_offset_ + programmed_, page)) {
      return OtaStatus::FlashFailed;
    }
    const auto stored = flash_.read_view(slot_offset_ + programmed_, static_cast<std::uint32_t>(fill_));
    if (stored.size() != fill_ || !std::equal(stored.begin(), stored.end(), page.begin())) {
      return OtaStatus::FlashFailed;
    }
    programmed_ += static_cast<std::uint32_t>(fill_);
    fill_ = 0u;
    return OtaStatus::Ok;
  }

  // The image starts with a stack pointer in RAM, and the address of its first instruction, which is in the image.
  [[nodiscard]] bool has_sane_vectors() const noexcept {
    const auto vectors = flash_.read_view(slot_offset_, 8u);
    const auto sp = read_u32_le(&vectors[0]);
    const auto reset = read_u32_le(&vectors[4]);
    const auto entry = reset & ~std::uint32_t{1u};
    const auto base = static_cast<std::uint32_t>(hal::kFlashXipBase + slot_offset_);
    return sp >= kSramBase && sp <= kSramEnd && (sp & 7u) == 0u && (reset & 1u) != 0u && entry >= base &&
           entry < base + header_.image_size;
  }

  // The signature is good: checks the vector table, then Written + active in one table commit.
  [[nodiscard]] OtaStatus install(bool trial) noexcept {
    if (!has_sane_vectors()) {
      return OtaStatus::BadImage;
    }
    // The table may have moved on during a long download (the app confirmed itself, say): look again.
    if (!store_.load()) {
      return OtaStatus::NoTable;
    }
    auto next = store_.record();
    if (slot_ >= next.slot_count || next.slots[slot_].state != SlotState::Empty) {
      return OtaStatus::BadState;
    }
    if (!is_new_enough(next, header_.app_version)) {
      return OtaStatus::TooOld;
    }
    const auto crc = crc32(flash_.read_view(slot_offset_, header_.image_size));
    if (mark_written(next, slot_, header_.image_size, crc, header_.link_base, header_.build_id, header_.app_version) !=
            TableError::None ||
        activate(next, slot_, trial) != TableError::None) {
      return OtaStatus::BadState;
    }
    return store_.commit(next) ? OtaStatus::Ok : OtaStatus::TableFailed;
  }

  FlashBackend& flash_;
  SlotTableStore<FlashBackend> store_;
  std::uint32_t running_address_;
  std::uint32_t key_id_;
  std::array<std::uint8_t, ed25519::kPublicKeyBytes> key_{};
  State state_ = State::Idle;
  std::uint32_t session_ = 0u;

  SignedHeader header_{};
  std::array<std::uint8_t, kSignedPrefixBytes> prefix_{};
  std::span<const std::uint32_t> relocs_{};
  Sha256 reloc_hash_{};
  std::uint32_t next_min_ = 0u;
  Sha256 image_hash_{};
  std::uint8_t slot_ = 0u;
  std::uint32_t slot_offset_ = 0u;
  std::uint32_t delta_ = 0u;
  std::uint32_t received_ = 0u;
  std::uint32_t programmed_ = 0u;
  std::size_t next_reloc_ = 0u;
  std::array<std::uint8_t, hal::kFlashPageSize> page_{};
  std::size_t fill_ = 0u;
};

}  // namespace rp2040::boot

#endif
