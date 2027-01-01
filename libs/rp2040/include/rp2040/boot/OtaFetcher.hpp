#ifndef CONSULATE_RP2040_BOOT_OTA_FETCHER_HPP
#define CONSULATE_RP2040_BOOT_OTA_FETCHER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "rp2040/boot/OtaUpdate.hpp"

// Updates that the board fetches by itself: looks now and then whether there is another image than the one that runs,
// and installs it. What fetches the bytes is the Source: a part of the .rpimg file at a time (net::HttpGet is one).
//
//   void start(std::uint32_t first, std::uint32_t count, std::uint64_t now_us);  // ends what runs
//   void update(std::uint64_t now_us);
//   std::size_t read(std::span<std::byte> out, std::uint64_t now_us);
//   bool finished();  // all of it has been read
//   std::optional<...> error();
//   std::optional<std::uint32_t> total();  // the size of the file, if known
//   void stop();
//
// A connection that fails is tried again after 5 seconds, then after twice as long each time, up to 5 minutes. The
// image goes on where it stopped. After eight tries in a row that brought less than a sixteenth of it, the next look is
// an hour later. If the size of the file on the server changes in the middle, it starts over, once.
//
// The server decides what runs: any image that is signed, and is another one by its build id, is installed. It
// does not take one that failed its trial here, for as long as the slot table remembers that, nor one of an older
// version than the updater allows.

namespace rp2040::boot {

enum class FetchEvent : std::uint8_t {
  None,
  UpToDate,      // the server has what runs
  FailedBefore,  // the server has what failed its trial here
  Changed,       // the file on the server is another one now: starting over in a moment
  ChangedAgain,  // so it is again: the next look is an hour later
  Retrying,      // a try failed: the source has the reason, and retry_us() the time
  GaveUp,        // so did the last one: the next look is an hour later
  Refused,       // the updater did not take it: status() has the reason. The next look is an hour later
  Overtaken,     // somebody else uses the updater. The next look is an hour later
  Installed,     // restart, to try it out
};

template <typename Updater, typename Source, std::size_t MaxRelocs>
class OtaFetcher {
 public:
  static constexpr std::uint64_t kPeriodUs = 3'600'000'000u;
  static constexpr std::uint64_t kFirstDelayUs = 5'000'000u;
  static constexpr std::uint64_t kLongestDelayUs = 300'000'000u;
  static constexpr std::uint32_t kMaxTries = 8u;

  OtaFetcher(Updater& updater, Source& source) noexcept : updater_{updater}, source_{source} {}
  OtaFetcher(const OtaFetcher&) = delete;
  OtaFetcher& operator=(const OtaFetcher&) = delete;

  // Looks for an update now, unless it is about one already.
  void check(std::uint64_t now_us) noexcept {
    if (stage_ == Stage::Idle) {
      wait_until(now_us);
    } else {
      due_us_ = now_us;  // of a wait, if there is one
    }
  }

  // Gives up what runs, until check().
  void stop() noexcept {
    source_.stop();
    if (owns_update()) {
      updater_.abort();
    }
    stage_ = Stage::Idle;
    waiting_ = false;
  }

  // Call it from the main loop while there is a network. It blocks for seconds when an update begins, to erase the
  // slot, and for about three seconds at its end. The first call looks for an update.
  FetchEvent update(std::uint64_t now_us) noexcept {
    if (stage_ == Stage::Image && !owns_update()) {
      return end(FetchEvent::Overtaken, now_us);
    }
    if (waiting_) {
      if (now_us >= due_us_) {
        go_on(now_us);
      }
      return FetchEvent::None;
    }
    if (stage_ == Stage::Idle) {
      return FetchEvent::None;
    }
    source_.update(now_us);
    if (file_has_changed()) {
      return start_over(now_us);
    }
    if (const auto status = take_arrived(now_us); status != OtaStatus::Ok) {
      return refuse(status, now_us);
    }
    if (source_.finished()) {
      return next_stage(now_us);
    }
    if (source_.error()) {
      return retry(now_us);
    }
    return FetchEvent::None;
  }

  // Something is being asked for right now.
  [[nodiscard]] bool looking() const noexcept { return stage_ != Stage::Idle && !waiting_; }
  // An image is on its way into the slot, or waits for the rest of it.
  [[nodiscard]] bool receiving() const noexcept { return stage_ == Stage::Image; }
  [[nodiscard]] OtaStatus status() const noexcept { return status_; }
  // How long after a failure the next try is.
  [[nodiscard]] std::uint64_t retry_us() const noexcept { return delay_us_; }

 private:
  enum class Stage : std::uint8_t { Idle, Header, Relocs, Image };

  static constexpr std::uint32_t kHeaderBytes = 160u;
  static constexpr std::size_t kSignatureAt = 96u;

  [[nodiscard]] bool owns_update() const noexcept {
    return stage_ == Stage::Image && updater_.busy() && updater_.session() == session_;
  }

  // The three parts of the file. The numbers of the header have to be sane.
  [[nodiscard]] static std::uint32_t file_size(const SignedHeader& header) noexcept {
    return kHeaderBytes + header.image_size + header.reloc_count * 4u;
  }

  void wait_until(std::uint64_t due_us) noexcept {
    due_us_ = due_us;
    waiting_ = true;
  }

  // After a wait: with a new look, or with the rest of this one.
  void go_on(std::uint64_t now_us) noexcept {
    waiting_ = false;
    if (stage_ == Stage::Idle) {
      stage_ = Stage::Header;
      tries_ = 0u;
      started_over_ = false;
    }
    ask(now_us);
  }

  [[nodiscard]] bool file_has_changed() const noexcept {
    return stage_ != Stage::Header && source_.total() && *source_.total() != file_size(header_);
  }

  // For what is missing of this stage's part of the file.
  void ask(std::uint64_t now_us) noexcept {
    switch (stage_) {
      case Stage::Header:
        filled_ = 0u;
        source_.start(0u, kHeaderBytes, now_us);
        break;
      case Stage::Relocs:
        source_.start(kHeaderBytes + header_.image_size + filled_, header_.reloc_count * 4u - filled_, now_us);
        break;
      case Stage::Image:
        source_.start(kHeaderBytes + updater_.received(), header_.image_size - updater_.received(), now_us);
        break;
      default:
        break;
    }
    brought_ = 0u;
  }

  [[nodiscard]] OtaStatus take_arrived(std::uint64_t now_us) noexcept {
    auto chunk = std::array<std::byte, 512>{};
    const auto size = source_.read(chunk, now_us);
    return size == 0u ? OtaStatus::Ok : take({reinterpret_cast<const std::uint8_t*>(chunk.data()), size});
  }

  [[nodiscard]] OtaStatus take(std::span<const std::uint8_t> data) noexcept {
    if (stage_ == Stage::Image) {
      brought_ += static_cast<std::uint32_t>(data.size());
      if (brought_ >= header_.image_size / 16u) {
        tries_ = 0u;  // it gets on
      }
      return updater_.write(data);
    }
    for (const auto byte : data) {
      if (stage_ == Stage::Header) {
        file_header_[filled_] = byte;
      } else {
        auto& offset = relocs_[filled_ / 4u];
        offset = (filled_ % 4u == 0u ? 0u : offset) | static_cast<std::uint32_t>(byte) << (filled_ % 4u * 8u);
      }
      ++filled_;
    }
    return OtaStatus::Ok;
  }

  [[nodiscard]] std::span<const std::uint8_t, kSignedPrefixBytes> prefix() const noexcept {
    return std::span{file_header_}.template first<kSignedPrefixBytes>();
  }

  // All of this stage's part of the file is here.
  FetchEvent next_stage(std::uint64_t now_us) noexcept {
    switch (stage_) {
      case Stage::Header:
        return take_header(now_us);
      case Stage::Relocs:
        return begin_image(now_us);
      default:
        return finish_image(now_us);
    }
  }

  FetchEvent take_header(std::uint64_t now_us) noexcept {
    const auto header = parse_signed_header(prefix());
    // The updater looks closer. This is so that the numbers can be used until then.
    if (!header || header->image_size > hal::kFlashSizeBytes) {
      return refuse(OtaStatus::BadHeader, now_us);
    }
    if (header->reloc_count > relocs_.size()) {
      return refuse(OtaStatus::BadRelocs, now_us);
    }
    if (source_.total() && *source_.total() != file_size(*header)) {
      return refuse(OtaStatus::BadHeader, now_us);
    }
    switch (updater_.known(*header)) {
      case Known::Running:
        return end(FetchEvent::UpToDate, now_us);
      case Known::Failed:
        return end(FetchEvent::FailedBefore, now_us);
      case Known::No:
        break;
    }
    header_ = *header;
    filled_ = 0u;
    stage_ = Stage::Relocs;
    if (header_.reloc_count == 0u) {
      return begin_image(now_us);
    }
    ask(now_us);
    return FetchEvent::None;
  }

  FetchEvent begin_image(std::uint64_t now_us) noexcept {
    if (updater_.busy()) {
      return end(FetchEvent::Overtaken, now_us);
    }
    source_.stop();
    if (const auto status = updater_.begin(prefix(), std::span{relocs_}.first(header_.reloc_count));
        status != OtaStatus::Ok) {
      return refuse(status, now_us);
    }
    session_ = updater_.session();
    stage_ = Stage::Image;
    wait_until(now_us);  // with the time of the next call, as this one took long
    return FetchEvent::None;
  }

  FetchEvent finish_image(std::uint64_t now_us) noexcept {
    const auto signature = std::span{file_header_}.template subspan<kSignatureAt, ed25519::kSignatureBytes>();
    if (const auto status = updater_.finish(signature); status != OtaStatus::Ok) {
      return refuse(status, now_us);
    }
    stage_ = Stage::Idle;  // for good: check() after this would find the slot busy
    return FetchEvent::Installed;
  }

  FetchEvent retry(std::uint64_t now_us) noexcept {
    if (++tries_ >= kMaxTries) {
      return end(FetchEvent::GaveUp, now_us);
    }
    delay_us_ = std::min(kFirstDelayUs << (tries_ - 1u), kLongestDelayUs);
    wait_until(now_us + delay_us_);
    return FetchEvent::Retrying;
  }

  // Once in each look: every time costs the slot an erase, and whoever is in between could do this without end.
  FetchEvent start_over(std::uint64_t now_us) noexcept {
    if (started_over_) {
      return end(FetchEvent::ChangedAgain, now_us);
    }
    started_over_ = true;
    source_.stop();
    if (owns_update()) {
      updater_.abort();
    }
    stage_ = Stage::Header;
    wait_until(now_us + kFirstDelayUs);
    return FetchEvent::Changed;
  }

  FetchEvent refuse(OtaStatus status, std::uint64_t now_us) noexcept {
    status_ = status;
    return end(FetchEvent::Refused, now_us);
  }

  // Leaves the source's error for whoever asks why.
  FetchEvent end(FetchEvent event, std::uint64_t now_us) noexcept {
    if (!source_.error()) {
      source_.stop();
    }
    if (owns_update()) {
      updater_.abort();
    }
    stage_ = Stage::Idle;
    wait_until(now_us + kPeriodUs);
    return event;
  }

  Updater& updater_;
  Source& source_;
  Stage stage_{Stage::Idle};
  bool waiting_{true};
  std::uint64_t due_us_{0u};
  std::uint64_t delay_us_{0u};
  std::uint32_t tries_{0u};
  std::uint32_t brought_{0u};  // of the image, by this try
  bool started_over_{false};
  std::uint32_t session_{0u};
  OtaStatus status_{OtaStatus::Ok};
  SignedHeader header_{};
  std::array<std::uint8_t, kHeaderBytes> file_header_{};
  std::uint32_t filled_{0u};  // bytes of the header or the relocation offsets
  std::array<std::uint32_t, MaxRelocs> relocs_{};
};

}  // namespace rp2040::boot

#endif
