#ifndef CONSULATE_WIFI_STATION_HPP
#define CONSULATE_WIFI_STATION_HPP

#include <algorithm>
#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include "wifi/Radio.hpp"

// Joins a network and stays on it: tries again when joining fails, and joins again when the network is lost.
//
//   auto station = Station<Radio>{};
//   station.connect("name", "password", timer.now_us());
//   while (true) {
//     station.update(timer.now_us());
//     Radio::poll();  // or Net::poll(), which calls it once Net::start() has worked
//   }

namespace wifi {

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

  // An empty password is for an open network, and there `protection` means nothing. Both texts are copied, as they are
  // needed to join again. InvalidArg if either has a length that cannot be; the station then goes on as it was. WPA3
  // would allow shorter and longer passwords than WPA2, but such a network cannot be joined.
  [[nodiscard]] std::expected<void, Error> connect(std::string_view ssid, std::string_view password,
                                                   std::uint64_t now_us,
                                                   Protection protection = Protection::Wpa2) noexcept {
    if (ssid.empty() || ssid.size() > ssid_.size() ||
        (!password.empty() && (password.size() < kMinPasswordLength || password.size() > password_.size()))) {
      return std::unexpected(Error::InvalidArg);
    }
    std::ranges::copy(ssid, ssid_.begin());
    ssid_length_ = ssid.size();
    std::ranges::copy(password, password_.begin());
    password_length_ = password.size();
    protection_ = protection;
    failure_ = JoinStatus::Idle;
    machine_.process_event(Connect{*this, now_us});
    return {};
  }

  // Leaves, and forgets the password.
  void disconnect() noexcept {
    machine_.process_event(Disconnect{});
    password_.fill('\0');
    password_length_ = 0u;
    failure_ = JoinStatus::Idle;
  }

  void update(std::uint64_t now_us) noexcept {
    machine_.process_event(Tick{*this, now_us, Radio::join_status()});
    if (refused_) {
      refused_ = false;
      machine_.process_event(Refused{*this, now_us});
    }
  }

  [[nodiscard]] State state() const noexcept {
    using boost::sml::state;
    if (machine_.is(state<Waiting>)) {
      return State::Waiting;
    }
    if (machine_.is(state<Joining>)) {
      return State::Joining;
    }
    if (machine_.is(state<Joined>)) {
      return State::Joined;
    }
    return State::Off;
  }
  // Why the last try failed, until one succeeds. Idle if none has.
  [[nodiscard]] JoinStatus failure() const noexcept { return failure_; }
  [[nodiscard]] std::string_view ssid() const noexcept { return {ssid_.data(), ssid_length_}; }

 private:
  struct Off {};
  struct Waiting {};
  struct Joining {};
  struct Joined {};

  // They bring the station along: a machine that kept a reference to it could not be copied with it.
  struct Connect {
    Station& station;
    std::uint64_t now_us;
  };
  struct Disconnect {};
  struct Tick {
    Station& station;
    std::uint64_t now_us;
    JoinStatus status;

    [[nodiscard]] bool late() const noexcept { return now_us >= station.deadline_us_; }
  };
  struct Refused {  // the radio did not take the request to join
    Station& station;
    std::uint64_t now_us;
  };

  struct TransitionTable {
    constexpr auto operator()() const noexcept {
      using namespace boost::sml;

      // With its namespace: state() is the station's.
      constexpr auto off = boost::sml::state<Off>;
      constexpr auto waiting = boost::sml::state<Waiting>;
      constexpr auto joining = boost::sml::state<Joining>;
      constexpr auto joined = boost::sml::state<Joined>;

      constexpr auto is_time = [](const Tick& ev) noexcept {
        return ev.late();
      };
      constexpr auto has_joined = [](const Tick& ev) noexcept {
        return ev.status == JoinStatus::Joined;
      };
      constexpr auto is_lost = [](const Tick& ev) noexcept {
        return ev.status != JoinStatus::Joined;
      };
      // A radio can miss a network that is there: one such answer says little, so ask again.
      constexpr auto may_be_missed = [](const Tick& ev) noexcept {
        return ev.status == JoinStatus::NetworkNotFound && !ev.late();
      };
      constexpr auto has_failed = [](const Tick& ev) noexcept {
        return ev.status != JoinStatus::Joined && ev.status != JoinStatus::Joining &&
               (ev.status != JoinStatus::NetworkNotFound || ev.late());
      };
      constexpr auto takes_too_long = [](const Tick& ev) noexcept {
        return ev.status == JoinStatus::Joining && ev.late();
      };

      constexpr auto start_now = [](const Connect& ev) noexcept {
        ev.station.deadline_us_ = ev.now_us;
      };
      constexpr auto leave_first = [](const Connect& ev) noexcept {
        Radio::leave();
        ev.station.deadline_us_ = ev.now_us + kLeaveDelayUs;
      };
      constexpr auto leave = []() noexcept {
        Radio::leave();
      };
      constexpr auto ask = [](const Tick& ev) noexcept {
        ev.station.deadline_us_ = ev.now_us + kJoinTimeoutUs;
        ev.station.missed_ = false;
        ev.station.ask();
      };
      constexpr auto ask_again = [](const Tick& ev) noexcept {
        ev.station.missed_ = true;
        ev.station.ask();
      };
      constexpr auto forget_failure = [](const Tick& ev) noexcept {
        ev.station.failure_ = JoinStatus::Idle;
      };
      constexpr auto give_up = [](const Tick& ev) noexcept {
        // The time may be over while it is asked once more. The radio may have found it by then, but does not say so.
        const auto is_missing = ev.status == JoinStatus::Joining && ev.station.missed_;
        const auto says_why = ev.status != JoinStatus::Idle && ev.status != JoinStatus::Joining;
        ev.station.give_up(is_missing ? JoinStatus::NetworkNotFound
                           : says_why ? ev.status
                                      : JoinStatus::Failed,
                           ev.now_us);
      };
      constexpr auto give_up_refused = [](const Refused& ev) noexcept {
        ev.station.give_up(JoinStatus::Failed, ev.now_us);
      };
      constexpr auto leave_lost = [](const Tick& ev) noexcept {
        Radio::leave();
        ev.station.deadline_us_ = ev.now_us + kLeaveDelayUs;
      };

      // clang-format off
      return make_transition_table(
          *off     + event<Connect>                     / start_now       = waiting,

           waiting + event<Tick>       [is_time]        / ask             = joining,
           waiting + event<Connect>                     / leave_first     = waiting,
           waiting + event<Disconnect>                  / leave           = off,

           joining + event<Tick>       [has_joined]     / forget_failure  = joined,
           joining + event<Tick>       [may_be_missed]  / ask_again,
           joining + event<Tick>       [has_failed]     / give_up         = waiting,
           joining + event<Tick>       [takes_too_long] / give_up         = waiting,
           joining + event<Refused>                     / give_up_refused = waiting,
           joining + event<Connect>                     / leave_first     = waiting,
           joining + event<Disconnect>                  / leave           = off,

           joined  + event<Tick>       [is_lost]        / leave_lost      = waiting,
           joined  + event<Connect>                     / leave_first     = waiting,
           joined  + event<Disconnect>                  / leave           = off
      );
      // clang-format on
    }
  };

  // The transition that asks is not over yet, so update() tells the machine of a refusal.
  void ask() noexcept { refused_ = !Radio::join(ssid(), {password_.data(), password_length_}, protection_); }

  void give_up(JoinStatus why, std::uint64_t now_us) noexcept {
    failure_ = why;
    Radio::leave();
    deadline_us_ = now_us + kRetryDelayUs;
  }

  std::array<char, kMaxSsidLength> ssid_{};
  std::array<char, kMaxPasswordLength> password_{};
  std::size_t ssid_length_{0u};
  std::size_t password_length_{0u};
  Protection protection_{Protection::Wpa2};
  std::uint64_t deadline_us_{0u};
  JoinStatus failure_{JoinStatus::Idle};
  bool refused_{false};
  bool missed_{false};  // the radio has not found the network, in this try
  boost::sml::sm<TransitionTable> machine_{};
};

}  // namespace wifi

#endif
