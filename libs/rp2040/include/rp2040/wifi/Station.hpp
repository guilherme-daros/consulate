#ifndef CONSULATE_RP2040_WIFI_STATION_HPP
#define CONSULATE_RP2040_WIFI_STATION_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include "rp2040/wifi/Radio.hpp"

// Joins a network and stays on it: tries again when joining fails, and joins again when the network is lost.
//
//   auto station = Station<Cyw43>{};
//   station.connect("name", "password", timer.now_us());
//   while (true) {
//     station.update(timer.now_us());
//     Cyw43::poll();  // or Net::poll(), which calls it once Net::start() has worked
//   }

namespace rp2040::wifi {

template <StationRadio Radio>
class Station {
 public:
  enum class State : std::uint8_t {
    Off,
    Waiting,  // until the next try
    Joining,
    Joined,
  };

  static constexpr std::uint64_t kJoinTimeoutUs = 20'000'000u;
  static constexpr std::uint64_t kRetryDelayUs = 5'000'000u;
  // For the radio to finish leaving: a late report of that would look like the next join failing.
  static constexpr std::uint64_t kLeaveDelayUs = 500'000u;

  // An empty password is for an open network. Both are copied, as they are needed to join again. InvalidArg if either
  // has a length that cannot be; the station then goes on as it was.
  [[nodiscard]] std::expected<void, Error> connect(std::string_view ssid, std::string_view password,
                                                   std::uint64_t now_us) noexcept {
    if (ssid.empty() || ssid.size() > ssid_.size() ||
        (!password.empty() && (password.size() < kMinPasswordLength || password.size() > password_.size()))) {
      return std::unexpected(Error::InvalidArg);
    }
    const auto was_off = state_ == State::Off;
    if (!was_off) {
      Radio::leave();
    }
    std::ranges::copy(ssid, ssid_.begin());
    ssid_length_ = ssid.size();
    std::ranges::copy(password, password_.begin());
    password_length_ = password.size();
    failure_ = JoinStatus::Idle;
    wait(was_off ? 0u : kLeaveDelayUs, now_us);
    return {};
  }

  // Leaves, and forgets the password.
  void disconnect() noexcept {
    if (state_ != State::Off) {
      Radio::leave();
    }
    state_ = State::Off;
    password_.fill('\0');
    password_length_ = 0u;
    failure_ = JoinStatus::Idle;
  }

  void update(std::uint64_t now_us) noexcept {
    switch (state_) {
      case State::Off:
        break;
      case State::Waiting:
        if (now_us >= deadline_us_) {
          state_ = State::Joining;
          deadline_us_ = now_us + kJoinTimeoutUs;
          ask(now_us);
        }
        break;
      case State::Joining: {
        const auto status = Radio::join_status();
        if (status == JoinStatus::Joined) {
          state_ = State::Joined;
          failure_ = JoinStatus::Idle;
        } else if (status == JoinStatus::NetworkNotFound && now_us < deadline_us_) {
          // A radio can miss a network that is there (the CYW43439 often does): one such answer says little, so ask
          // again.
          ask(now_us);
        } else if (status != JoinStatus::Joining) {
          give_up(status == JoinStatus::Idle ? JoinStatus::Failed : status, now_us);
        } else if (now_us >= deadline_us_) {
          give_up(JoinStatus::Failed, now_us);
        }
        break;
      }
      case State::Joined:
        if (Radio::join_status() != JoinStatus::Joined) {
          Radio::leave();
          wait(kLeaveDelayUs, now_us);
        }
        break;
    }
  }

  [[nodiscard]] State state() const noexcept { return state_; }
  // Why the last try failed, until one succeeds. Idle if none has.
  [[nodiscard]] JoinStatus failure() const noexcept { return failure_; }
  [[nodiscard]] std::string_view ssid() const noexcept { return {ssid_.data(), ssid_length_}; }

 private:
  void ask(std::uint64_t now_us) noexcept {
    if (!Radio::join(ssid(), {password_.data(), password_length_})) {
      give_up(JoinStatus::Failed, now_us);
    }
  }

  void give_up(JoinStatus why, std::uint64_t now_us) noexcept {
    failure_ = why;
    Radio::leave();
    wait(kRetryDelayUs, now_us);
  }

  void wait(std::uint64_t delay_us, std::uint64_t now_us) noexcept {
    state_ = State::Waiting;
    deadline_us_ = now_us + delay_us;
  }

  std::array<char, kMaxSsidLength> ssid_{};
  std::array<char, kMaxPasswordLength> password_{};
  std::size_t ssid_length_{0u};
  std::size_t password_length_{0u};
  std::uint64_t deadline_us_{0u};
  State state_{State::Off};
  JoinStatus failure_{JoinStatus::Idle};
};

}  // namespace rp2040::wifi

#endif
