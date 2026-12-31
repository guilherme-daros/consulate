#ifndef CONSULATE_RP2040_BLE_ADVERTISER_HPP
#define CONSULATE_RP2040_BLE_ADVERTISER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "rp2040/ble/Controller.hpp"

// Bluetooth LE advertising over HCI: a beacon that others can find and read, and that accepts no connections.
//
//   auto advertiser = Advertiser{controller};  // wifi::kCyw43Controller, after Bluetooth::start()
//   advertiser.start(data.bytes());
//   while (true) {
//     advertiser.update(timer.now_us());
//   }
//
// It takes the controller for itself: every event is its to read.

namespace rp2040::ble {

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

class Advertiser {
 public:
  enum class State : std::uint8_t { Off, Starting, Advertising, Failed };

  static constexpr std::uint16_t kReset = 0x0c03u;
  static constexpr std::uint16_t kSetParameters = 0x2006u;
  static constexpr std::uint16_t kSetData = 0x2008u;
  static constexpr std::uint16_t kSetEnable = 0x200au;

  static constexpr std::uint64_t kAnswerTimeoutUs = 1'000'000u;
  static constexpr std::uint16_t kInterval = 800u;  // of 0.625 ms: twice a second

  // The controller must run by start(), and live as long as this.
  explicit Advertiser(const Controller& controller) noexcept : controller_{&controller} {}

  // Sets the controller up and advertises `data`; update() does the work.
  void start(std::span<const std::uint8_t> data) noexcept {
    store(data);
    state_ = State::Starting;
    step_ = 0u;
    data_changed_ = false;
    waiting_ = 0u;
    busy_ = false;
  }

  // Replaces what is advertised. It takes effect in a moment, without a gap in the advertising.
  void set_data(std::span<const std::uint8_t> data) noexcept {
    store(data);
    data_changed_ = true;
  }

  void update(std::uint64_t now_us) noexcept {
    if (state_ == State::Off || state_ == State::Failed) {
      return;
    }
    controller_->poll();
    read_events();
    if (state_ == State::Failed) {
      return;
    }
    if (waiting_ != 0u) {
      if (now_us >= deadline_us_) {
        fail(AdvertiserError::NoAnswer);
      }
      return;
    }
    if (state_ == State::Starting) {
      send_step(now_us);
    } else if (data_changed_) {
      data_changed_ = false;
      send_data(now_us);
    }
  }

  [[nodiscard]] State state() const noexcept { return state_; }
  // Why it is Failed.
  [[nodiscard]] AdvertiserError error() const noexcept { return error_; }

 private:
  void store(std::span<const std::uint8_t> data) noexcept {
    size_ = std::min(data.size(), data_.size());
    std::ranges::copy(data.first(size_), data_.begin());
  }

  void send_step(std::uint64_t now_us) noexcept {
    if (step_ == 1u && controller_->set_address_command == 0u) {
      ++step_;
    }
    switch (step_) {
      case 0u:
        static_cast<void>(command(kReset, {}, now_us));
        break;
      case 1u: {
        auto reversed = controller_->address();
        std::ranges::reverse(reversed);
        static_cast<void>(command(controller_->set_address_command, reversed, now_us));
        break;
      }
      case 2u: {
        // Interval (shortest, longest), not connectable, public address, no peer, all three channels, no filter.
        const auto low = static_cast<std::uint8_t>(kInterval);
        const auto high = static_cast<std::uint8_t>(kInterval >> 8u);
        const auto parameters =
            std::array<std::uint8_t, 15>{low, high, low, high, 0x03u, 0, 0, 0, 0, 0, 0, 0, 0, 0x07u, 0};
        static_cast<void>(command(kSetParameters, parameters, now_us));
        break;
      }
      case 3u:
        data_changed_ = false;
        send_data(now_us);
        break;
      default:
        static_cast<void>(command(kSetEnable, std::array{std::uint8_t{1u}}, now_us));
        break;
    }
  }

  void send_data(std::uint64_t now_us) noexcept {
    auto parameters = std::array<std::uint8_t, 1u + AdvertisingData::kCapacity>{};
    parameters[0] = static_cast<std::uint8_t>(size_);
    std::ranges::copy(std::span{data_}.first(size_), parameters.begin() + 1);  // the rest stays zero
    if (!command(kSetData, parameters, now_us)) {
      data_changed_ = true;
    }
  }

  // False if the controller has not taken what was sent before: update() then tries again, for as long as it would wait
  // for an answer.
  bool command(std::uint16_t opcode, std::span<const std::uint8_t> parameters, std::uint64_t now_us) noexcept {
    auto packet = std::array<std::uint8_t, 3u + 1u + AdvertisingData::kCapacity>{
        static_cast<std::uint8_t>(opcode), static_cast<std::uint8_t>(opcode >> 8u),
        static_cast<std::uint8_t>(parameters.size())};
    std::ranges::copy(parameters, packet.begin() + 3);
    if (const auto sent = controller_->send(HciPacket::Command, std::span{packet}.first(3u + parameters.size()));
        !sent) {
      if (sent.error() != HciError::Busy) {
        fail(AdvertiserError::Transport);
        return true;
      }
      if (!busy_) {
        busy_ = true;
        deadline_us_ = now_us + kAnswerTimeoutUs;
      } else if (now_us >= deadline_us_) {
        fail(AdvertiserError::Transport);
      }
      return false;
    }
    busy_ = false;
    waiting_ = opcode;
    deadline_us_ = now_us + kAnswerTimeoutUs;
    return true;
  }

  void read_events() noexcept {
    auto buffer = std::array<std::uint8_t, 2u + 255u>{};
    // Not without end, if the controller keeps talking.
    for (auto count = 0; count < 8 && state_ != State::Failed; ++count) {
      const auto received = controller_->receive(buffer);
      if (!received) {
        fail(AdvertiserError::Transport);
        return;
      }
      if (received->length == 0u) {
        return;
      }
      if (received->type == HciPacket::Event) {
        on_event(std::span{buffer}.first(received->length));
      }
    }
  }

  // Command Complete: code, length, free commands, opcode, status. Command Status: code, length, status, free, opcode.
  void on_event(std::span<const std::uint8_t> event) noexcept {
    constexpr auto kCommandComplete = std::uint8_t{0x0eu};
    constexpr auto kCommandStatus = std::uint8_t{0x0fu};
    if (event.size() < 6u || (event[0] != kCommandComplete && event[0] != kCommandStatus)) {
      return;
    }
    const auto complete = event[0] == kCommandComplete;
    const auto at = complete ? 3u : 4u;
    const auto opcode = static_cast<std::uint16_t>(event[at] | (event[at + 1u] << 8u));
    const auto status = complete ? event[5] : event[2];
    if (opcode != waiting_ || waiting_ == 0u) {
      return;
    }
    waiting_ = 0u;
    if (status != 0u) {
      fail(AdvertiserError::Refused);
    } else if (state_ == State::Starting && ++step_ == kSteps) {
      state_ = State::Advertising;
    }
  }

  void fail(AdvertiserError error) noexcept {
    state_ = State::Failed;
    error_ = error;
    waiting_ = 0u;
  }

  static constexpr unsigned kSteps = 5u;

  const Controller* controller_;
  std::array<std::uint8_t, AdvertisingData::kCapacity> data_{};
  std::size_t size_{0u};
  std::uint64_t deadline_us_{0u};
  std::uint16_t waiting_{0u};  // the command that has no answer yet
  unsigned step_{0u};
  bool data_changed_{false};
  bool busy_{false};  // a command waits to be sent
  State state_{State::Off};
  AdvertiserError error_{AdvertiserError::Transport};
};

}  // namespace rp2040::ble

#endif
