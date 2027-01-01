#ifndef CONSULATE_RP2040_BOOT_OTA_FETCHER_HPP
#define CONSULATE_RP2040_BOOT_OTA_FETCHER_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/OtaFetchSchedule.hpp"
#include "rp2040/boot/OtaFileParts.hpp"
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

namespace detail {

// Why an image is not fetched, if it is not.
[[nodiscard]] constexpr FetchEvent reason_to_skip(Known known) noexcept {
  switch (known) {
    case Known::Running:
      return FetchEvent::UpToDate;
    case Known::Failed:
      return FetchEvent::FailedBefore;
    case Known::No:
      break;
  }
  return FetchEvent::None;
}

}  // namespace detail

template <typename Updater, typename Source, std::size_t MaxRelocs>
class OtaFetcher {
 public:
  static constexpr std::uint64_t kPeriodUs = detail::OtaFetchSchedule::kPeriodUs;
  static constexpr std::uint64_t kFirstDelayUs = detail::OtaFetchSchedule::kFirstDelayUs;
  static constexpr std::uint64_t kLongestDelayUs = detail::OtaFetchSchedule::kLongestDelayUs;
  static constexpr std::uint32_t kMaxTries = detail::OtaFetchSchedule::kMaxTries;

  OtaFetcher(Updater& updater, Source& source) noexcept : updater_{updater}, source_{source} {}
  OtaFetcher(const OtaFetcher&) = delete;
  OtaFetcher& operator=(const OtaFetcher&) = delete;

  // Looks for an update now, unless it is about one already.
  void check(std::uint64_t now_us) noexcept {
    if (stage_ == Stage::Idle) {
      schedule_.wait_until(now_us);
    } else {
      schedule_.set_due(now_us);
    }
  }

  // Gives up what runs, until check().
  void stop() noexcept {
    source_.stop();
    leave(Stage::Idle);
    schedule_.end_wait();
  }

  // Call it from the main loop while there is a network. It blocks for seconds when an update begins, to erase the
  // slot, and for about three seconds at its end. The first call looks for an update.
  FetchEvent update(std::uint64_t now_us) noexcept {
    if (stage_ == Stage::Image && !owns_update()) {
      return end(FetchEvent::Overtaken, now_us);
    }
    if (schedule_.is_waiting()) {
      if (schedule_.is_due(now_us)) {
        go_on(now_us);
      }
      return FetchEvent::None;
    }
    return stage_ == Stage::Idle ? FetchEvent::None : receive(now_us);
  }

  // Something is being asked for right now.
  [[nodiscard]] bool looking() const noexcept { return stage_ != Stage::Idle && !schedule_.is_waiting(); }
  // An image is on its way into the slot, or waits for the rest of it.
  [[nodiscard]] bool receiving() const noexcept { return stage_ == Stage::Image; }
  [[nodiscard]] OtaStatus status() const noexcept { return status_; }
  // How long after a failure the next try is.
  [[nodiscard]] std::uint64_t retry_us() const noexcept { return schedule_.delay_us(); }

 private:
  using Stage = detail::OtaFetchStage;

  [[nodiscard]] bool owns_update() const noexcept {
    return stage_ == Stage::Image && updater_.busy() && updater_.session() == session_;
  }

  // For another stage than the image, whose update ends with that.
  void leave(Stage next) noexcept {
    if (owns_update()) {
      updater_.abort();
    }
    stage_ = next;
  }

  // After a wait: with a new look, or with the rest of this one.
  void go_on(std::uint64_t now_us) noexcept {
    schedule_.end_wait();
    if (stage_ == Stage::Idle) {
      stage_ = Stage::Header;
      schedule_.begin_look();
    }
    ask(now_us);
  }

  // For what is missing of this stage's part of the file.
  void ask(std::uint64_t now_us) noexcept {
    file_.ask(source_, stage_, updater_.received(), now_us);
    schedule_.begin_try();
  }

  FetchEvent receive(std::uint64_t now_us) noexcept {
    source_.update(now_us);
    if (stage_ != Stage::Header && file_.has_changed(source_.total())) {
      return start_over(now_us);
    }
    if (const auto status = take_arrived(now_us); status != OtaStatus::Ok) {
      return refuse(status, now_us);
    }
    if (source_.finished()) {
      return next_stage(now_us);
    }
    return source_.error() ? retry(now_us) : FetchEvent::None;
  }

  [[nodiscard]] OtaStatus take_arrived(std::uint64_t now_us) noexcept {
    auto chunk = std::array<std::byte, 512>{};
    const auto size = source_.read(chunk, now_us);
    return size == 0u ? OtaStatus::Ok : take({reinterpret_cast<const std::uint8_t*>(chunk.data()), size});
  }

  [[nodiscard]] OtaStatus take(std::span<const std::uint8_t> data) noexcept {
    if (stage_ == Stage::Image) {
      schedule_.count(data.size(), file_.header().image_size);
      return updater_.write(data);
    }
    if (stage_ == Stage::Header) {
      file_.add_header_bytes(data);
    } else {
      file_.add_reloc_bytes(data);
    }
    return OtaStatus::Ok;
  }

  // All of this stage's part of the file is here.
  FetchEvent next_stage(std::uint64_t now_us) noexcept {
    if (stage_ == Stage::Header) {
      return take_header(now_us);
    }
    return stage_ == Stage::Relocs ? begin_image(now_us) : finish_image(now_us);
  }

  FetchEvent take_header(std::uint64_t now_us) noexcept {
    const auto header = file_.read_header(source_.total());
    if (!header) {
      return refuse(header.error(), now_us);
    }
    if (const auto reason = detail::reason_to_skip(updater_.known(*header)); reason != FetchEvent::None) {
      return end(reason, now_us);
    }
    file_.accept(*header);
    stage_ = Stage::Relocs;
    if (header->reloc_count == 0u) {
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
    if (const auto status = updater_.begin(file_.prefix(), file_.relocs()); status != OtaStatus::Ok) {
      return refuse(status, now_us);
    }
    session_ = updater_.session();
    stage_ = Stage::Image;
    schedule_.wait_until(now_us);  // with the time of the next call, as this one took long
    return FetchEvent::None;
  }

  FetchEvent finish_image(std::uint64_t now_us) noexcept {
    if (const auto status = updater_.finish(file_.signature()); status != OtaStatus::Ok) {
      return refuse(status, now_us);
    }
    stage_ = Stage::Idle;  // for good: check() after this would find the slot busy
    return FetchEvent::Installed;
  }

  FetchEvent retry(std::uint64_t now_us) noexcept {
    return schedule_.wait_for_retry(now_us) ? FetchEvent::Retrying : end(FetchEvent::GaveUp, now_us);
  }

  FetchEvent start_over(std::uint64_t now_us) noexcept {
    if (!schedule_.may_start_over()) {
      return end(FetchEvent::ChangedAgain, now_us);
    }
    source_.stop();
    leave(Stage::Header);
    schedule_.wait_until(now_us + kFirstDelayUs);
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
    leave(Stage::Idle);
    schedule_.wait_until(now_us + kPeriodUs);
    return event;
  }

  Updater& updater_;
  Source& source_;
  Stage stage_ = Stage::Idle;
  OtaStatus status_ = OtaStatus::Ok;
  std::uint32_t session_ = 0u;
  detail::OtaFetchSchedule schedule_;
  detail::OtaFileParts<MaxRelocs> file_;
};

}  // namespace rp2040::boot

#endif
