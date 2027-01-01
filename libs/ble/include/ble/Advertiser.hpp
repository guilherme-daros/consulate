#ifndef CONSULATE_BLE_ADVERTISER_HPP
#define CONSULATE_BLE_ADVERTISER_HPP

#include <algorithm>
#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include "ble/Controller.hpp"

// Bluetooth LE advertising over HCI: a beacon that others can find and read, and that accepts no connections.
//
//   auto advertiser = Advertiser{controller};  // of the chip's library, once the chip runs
//   advertiser.start(data.bytes());
//   while (true) {
//     advertiser.update(timer.now_us());
//   }
//
// It takes the controller for itself: every event is its to read.

namespace ble {

// What is in one advertisement: up to 31 bytes of fields (Core Specification Supplement, part A).
class AdvertisingData {
 public:
  static constexpr std::size_t kCapacity = 31u;
  static constexpr std::uint8_t kFlags = 0x01u;
  static constexpr std::uint8_t kCompleteName = 0x09u;
  static constexpr std::uint8_t kManufacturerData = 0xffu;
  // No company has this one: it is for tests.
  static constexpr std::uint16_t kTestCompany = 0xffffu;

  // Flags: always discoverable, no classic Bluetooth.
  [[nodiscard]] constexpr bool add_flags() noexcept { return add(kFlags, std::array{std::uint8_t{0x06u}}); }
  [[nodiscard]] constexpr bool add_name(std::string_view name) noexcept {
    auto bytes = std::array<std::uint8_t, kCapacity>{};
    if (name.size() > bytes.size()) {
      return false;
    }
    std::ranges::copy(name, bytes.begin());
    return add(kCompleteName, std::span{bytes}.first(name.size()));
  }
  [[nodiscard]] constexpr bool add_manufacturer_data(std::uint16_t company,
                                                     std::span<const std::uint8_t> data) noexcept {
    auto bytes = std::array<std::uint8_t, kCapacity>{static_cast<std::uint8_t>(company),
                                                     static_cast<std::uint8_t>(company >> 8u)};
    if (data.size() > bytes.size() - 2u) {
      return false;
    }
    std::ranges::copy(data, bytes.begin() + 2);
    return add(kManufacturerData, std::span{bytes}.first(data.size() + 2u));
  }

  // False, and nothing changes, if the field does not fit.
  [[nodiscard]] constexpr bool add(std::uint8_t type, std::span<const std::uint8_t> value) noexcept {
    if (value.size() + 2u > kCapacity - size_) {
      return false;
    }
    bytes_[size_++] = static_cast<std::uint8_t>(value.size() + 1u);
    bytes_[size_++] = type;
    for (const auto byte : value) {
      bytes_[size_++] = byte;
    }
    return true;
  }

  [[nodiscard]] constexpr std::span<const std::uint8_t> bytes() const noexcept { return {bytes_.data(), size_}; }

 private:
  std::array<std::uint8_t, kCapacity> bytes_{};
  std::size_t size_{0u};
};

enum class AdvertiserError : std::uint8_t {
  Transport,  // HCI packets could not be sent or received
  NoAnswer,   // the controller did not answer a command
  Refused,    // it answered with an error
};

[[nodiscard]] constexpr const char* name(AdvertiserError error) noexcept {
  switch (error) {
    case AdvertiserError::Transport:
      return "cannot talk to the controller";
    case AdvertiserError::NoAnswer:
      return "the controller does not answer";
    case AdvertiserError::Refused:
      return "the controller refused";
  }
  return "unknown";
}

namespace detail {

// The commands of an advertiser and what they send. One at a time is on its way: `free` until then.
class AdvertiserCommands {
 public:
  static constexpr std::uint16_t kReset = 0x0c03u;
  static constexpr std::uint16_t kSetParameters = 0x2006u;
  static constexpr std::uint16_t kSetData = 0x2008u;
  static constexpr std::uint16_t kSetEnable = 0x200au;
  static constexpr std::uint64_t kAnswerTimeoutUs = 1'000'000u;
  static constexpr std::uint16_t kInterval = 800u;  // of 0.625 ms: twice a second

  explicit AdvertiserCommands(const Controller& controller) noexcept : controller_{&controller} {}

  void restart() noexcept {
    data_changed_ = false;
    waiting_ = 0u;
    busy_ = false;
    failure_.reset();
  }

  void store(std::span<const std::uint8_t> data) noexcept {
    size_ = std::min(data.size(), data_.size());
    std::ranges::copy(data.first(size_), data_.begin());
    data_changed_ = true;
  }

  [[nodiscard]] bool sets_address() const noexcept { return controller_->set_address_command != 0u; }
  [[nodiscard]] bool data_changed() const noexcept { return data_changed_; }
  [[nodiscard]] bool free() const noexcept { return waiting_ == 0u; }
  // What ended the advertising, for the machine to be told.
  [[nodiscard]] const std::optional<AdvertiserError>& failure() const noexcept { return failure_; }

  void check_answer_time(std::uint64_t now_us) noexcept {
    if (now_us >= deadline_us_) {
      failure_ = AdvertiserError::NoAnswer;
    }
  }

  void reset(std::uint64_t now_us) noexcept { static_cast<void>(send(kReset, {}, now_us)); }

  void set_address(std::uint64_t now_us) noexcept {
    auto reversed = controller_->address();
    std::ranges::reverse(reversed);
    static_cast<void>(send(controller_->set_address_command, reversed, now_us));
  }

  void set_parameters(std::uint64_t now_us) noexcept {
    // Interval (shortest, longest), not connectable, public address, no peer, all three channels, no filter.
    const auto low = static_cast<std::uint8_t>(kInterval);
    const auto high = static_cast<std::uint8_t>(kInterval >> 8u);
    const auto parameters = std::array<std::uint8_t, 15>{low, high, low, high, 0x03u, 0, 0, 0, 0, 0, 0, 0, 0, 0x07u, 0};
    static_cast<void>(send(kSetParameters, parameters, now_us));
  }

  void set_data(std::uint64_t now_us) noexcept {
    auto parameters = std::array<std::uint8_t, 1u + AdvertisingData::kCapacity>{};
    parameters[0] = static_cast<std::uint8_t>(size_);
    std::ranges::copy(std::span{data_}.first(size_), parameters.begin() + 1);  // the rest stays zero
    data_changed_ = !send(kSetData, parameters, now_us);
  }

  void enable(std::uint64_t now_us) noexcept {
    static_cast<void>(send(kSetEnable, std::array{std::uint8_t{1u}}, now_us));
  }

  enum class Received : std::uint8_t { Nothing, Other, Answer };  // Answer: the one waited for, and it says yes

  [[nodiscard]] Received receive() noexcept {
    auto buffer = std::array<std::uint8_t, 2u + 255u>{};
    const auto received = controller_->receive(buffer);
    if (!received) {
      failure_ = AdvertiserError::Transport;
      return Received::Nothing;
    }
    if (received->length == 0u) {
      return Received::Nothing;
    }
    const auto answers = received->type == HciPacket::Event && is_answer(std::span{buffer}.first(received->length));
    return answers ? Received::Answer : Received::Other;
  }

  void poll() noexcept { controller_->poll(); }

 private:
  // False if the controller has not taken what was sent before: the next update() then tries again, for as long as it
  // would wait for an answer.
  bool send(std::uint16_t opcode, std::span<const std::uint8_t> parameters, std::uint64_t now_us) noexcept {
    auto packet = std::array<std::uint8_t, 3u + 1u + AdvertisingData::kCapacity>{
        static_cast<std::uint8_t>(opcode), static_cast<std::uint8_t>(opcode >> 8u),
        static_cast<std::uint8_t>(parameters.size())};
    std::ranges::copy(parameters, packet.begin() + 3);
    if (const auto sent = controller_->send(HciPacket::Command, std::span{packet}.first(3u + parameters.size()));
        !sent) {
      if (sent.error() != HciError::Busy) {
        failure_ = AdvertiserError::Transport;
        return true;
      }
      if (!busy_) {
        busy_ = true;
        deadline_us_ = now_us + kAnswerTimeoutUs;
      } else if (now_us >= deadline_us_) {
        failure_ = AdvertiserError::Transport;
      }
      return false;
    }
    busy_ = false;
    waiting_ = opcode;
    deadline_us_ = now_us + kAnswerTimeoutUs;
    return true;
  }

  // Command Complete: code, length, free commands, opcode, status. Command Status: code, length, status, free, opcode.
  [[nodiscard]] bool is_answer(std::span<const std::uint8_t> event) noexcept {
    constexpr auto kCommandComplete = std::uint8_t{0x0eu};
    constexpr auto kCommandStatus = std::uint8_t{0x0fu};
    if (event.size() < 6u || (event[0] != kCommandComplete && event[0] != kCommandStatus)) {
      return false;
    }
    const auto complete = event[0] == kCommandComplete;
    const auto at = complete ? 3u : 4u;
    const auto opcode = static_cast<std::uint16_t>(event[at] | (event[at + 1u] << 8u));
    const auto status = complete ? event[5] : event[2];
    if (opcode != waiting_ || waiting_ == 0u) {
      return false;
    }
    waiting_ = 0u;
    if (status != 0u) {
      failure_ = AdvertiserError::Refused;
    }
    return status == 0u;
  }

  const Controller* controller_;
  std::array<std::uint8_t, AdvertisingData::kCapacity> data_{};
  std::size_t size_{0u};
  std::uint64_t deadline_us_{0u};
  std::uint16_t waiting_{0u};  // the command that has no answer yet
  bool data_changed_{false};
  bool busy_{false};  // a command waits to be sent
  std::optional<AdvertiserError> failure_{};
};

// The order of the commands. Each state of the setup is a command that has to be sent and answered.
struct AdvertiserTransitionTable {
  struct Off {};
  struct Resetting {};
  struct SettingAddress {};
  struct SettingParameters {};
  struct SettingData {};
  struct Enabling {};
  struct Advertising {};
  struct Failed {};

  struct Start {};
  // They bring the commands along: a machine that kept a reference to them could not be copied with them.
  struct MaySend {
    AdvertiserCommands& commands;
    std::uint64_t now_us;
  };
  struct Answered {
    const AdvertiserCommands& commands;
  };
  struct Failure {};

  constexpr auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto any = state<_>;
    constexpr auto off = state<Off>;
    constexpr auto resetting = state<Resetting>;
    constexpr auto setting_address = state<SettingAddress>;
    constexpr auto setting_parameters = state<SettingParameters>;
    constexpr auto setting_data = state<SettingData>;
    constexpr auto enabling = state<Enabling>;
    constexpr auto advertising = state<Advertising>;
    constexpr auto failed = state<Failed>;

    constexpr auto sets_address = [](const Answered& ev) noexcept {
      return ev.commands.sets_address();
    };
    constexpr auto has_address = [](const Answered& ev) noexcept {
      return !ev.commands.sets_address();
    };
    constexpr auto data_changed = [](const MaySend& ev) noexcept {
      return ev.commands.data_changed();
    };

    constexpr auto send_reset = [](const MaySend& ev) noexcept {
      ev.commands.reset(ev.now_us);
    };
    constexpr auto send_address = [](const MaySend& ev) noexcept {
      ev.commands.set_address(ev.now_us);
    };
    constexpr auto send_parameters = [](const MaySend& ev) noexcept {
      ev.commands.set_parameters(ev.now_us);
    };
    constexpr auto send_data = [](const MaySend& ev) noexcept {
      ev.commands.set_data(ev.now_us);
    };
    constexpr auto send_enable = [](const MaySend& ev) noexcept {
      ev.commands.enable(ev.now_us);
    };

    // clang-format off
    return make_transition_table(
        *off                + event<Start>                                      = resetting,

         resetting          + event<MaySend>                 / send_reset,
         resetting          + event<Answered> [sets_address]                    = setting_address,
         resetting          + event<Answered> [has_address]                     = setting_parameters,
         setting_address    + event<MaySend>                 / send_address,
         setting_address    + event<Answered>                                   = setting_parameters,
         setting_parameters + event<MaySend>                 / send_parameters,
         setting_parameters + event<Answered>                                   = setting_data,
         setting_data       + event<MaySend>                 / send_data,
         setting_data       + event<Answered>                                   = enabling,
         enabling           + event<MaySend>                 / send_enable,
         enabling           + event<Answered>                                   = advertising,

         advertising        + event<MaySend>  [data_changed] / send_data,

         any                + event<Start>                                      = resetting,
         any                + event<Failure>                                    = failed
    );
    // clang-format on
  }
};

}  // namespace detail

class Advertiser {
  using Table = detail::AdvertiserTransitionTable;

 public:
  enum class State : std::uint8_t { Off, Starting, Advertising, Failed };

  static constexpr auto kReset = detail::AdvertiserCommands::kReset;
  static constexpr auto kSetParameters = detail::AdvertiserCommands::kSetParameters;
  static constexpr auto kSetData = detail::AdvertiserCommands::kSetData;
  static constexpr auto kSetEnable = detail::AdvertiserCommands::kSetEnable;
  static constexpr auto kAnswerTimeoutUs = detail::AdvertiserCommands::kAnswerTimeoutUs;
  static constexpr auto kInterval = detail::AdvertiserCommands::kInterval;

  // The controller must run by start(), and live as long as this.
  explicit Advertiser(const Controller& controller) noexcept : commands_{controller} {}

  // Sets the controller up and advertises `data`; update() does the work.
  void start(std::span<const std::uint8_t> data) noexcept {
    commands_.store(data);
    commands_.restart();
    machine_.process_event(Table::Start{});
  }

  // Replaces what is advertised. It takes effect in a moment, without a gap in the advertising.
  void set_data(std::span<const std::uint8_t> data) noexcept { commands_.store(data); }

  void update(std::uint64_t now_us) noexcept {
    if (is_over()) {
      return;
    }
    commands_.poll();
    read_answers();
    if (is_over()) {
      return;
    }
    if (commands_.free()) {
      machine_.process_event(Table::MaySend{commands_, now_us});
    } else {
      commands_.check_answer_time(now_us);
    }
    tell_failure();
  }

  [[nodiscard]] State state() const noexcept {
    using boost::sml::state;
    if (machine_.is(state<Table::Off>)) {
      return State::Off;
    }
    if (machine_.is(state<Table::Advertising>)) {
      return State::Advertising;
    }
    return machine_.is(state<Table::Failed>) ? State::Failed : State::Starting;
  }
  // Why it is Failed.
  [[nodiscard]] AdvertiserError error() const noexcept { return error_; }

 private:
  [[nodiscard]] bool is_over() const noexcept {
    return machine_.is(boost::sml::state<Table::Off>) || machine_.is(boost::sml::state<Table::Failed>);
  }

  void read_answers() noexcept {
    // Not without end, if the controller keeps talking.
    for (auto count = 0; count < 8 && !is_over(); ++count) {
      const auto received = commands_.receive();
      if (received == detail::AdvertiserCommands::Received::Answer) {
        machine_.process_event(Table::Answered{commands_});
      }
      tell_failure();
      if (received == detail::AdvertiserCommands::Received::Nothing) {
        return;
      }
    }
  }

  // Not from inside a transition: the one that sends is over by now.
  void tell_failure() noexcept {
    if (const auto& failure = commands_.failure()) {
      error_ = *failure;
      machine_.process_event(Table::Failure{});
    }
  }

  detail::AdvertiserCommands commands_;
  boost::sml::sm<Table> machine_{};
  AdvertiserError error_{AdvertiserError::Transport};
};

}  // namespace ble

#endif
