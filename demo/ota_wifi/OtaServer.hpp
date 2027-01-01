#ifndef CONSULATE_DEMO_OTA_WIFI_OTA_SERVER_HPP
#define CONSULATE_DEMO_OTA_WIFI_OTA_SERVER_HPP

// Puts an rp2040::boot::OtaReceiver on a TCP port: one connection at a time, with the frames and replies that go over
// USB in demo/ota. `scripts/flash --host` is the other end. An update ends with its connection.
//
// Anyone on the network can connect. The signature decides what is installed, but not who may send it, and what comes
// before the signature can already erase the other slot. So every frame waits for the reply to the one before it: who
// sends more at once is thrown out, or one packet could have the slot erased a hundred times in a row.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "net/Sockets.hpp"

namespace demo {

template <typename Receiver, typename Listener = net::TcpListener, typename Socket = net::TcpSocket>
class OtaServer {
 public:
  static constexpr std::uint16_t kPort = 4243u;
  static constexpr std::uint64_t kSilenceUs = 10'000'000u;  // without a whole frame; then the next one gets its turn

  explicit OtaServer(Receiver& receiver) noexcept : receiver_{receiver} {}

  [[nodiscard]] auto start(std::uint16_t port = kPort) noexcept { return listener_.listen(port); }
  [[nodiscard]] bool started() const noexcept { return listener_.listening(); }
  // After an update is installed this ends once the other side has the reply and has closed the connection.
  [[nodiscard]] bool serving() const noexcept { return serving_; }

  // Takes what has arrived. Erasing the slot and checking the signature happen in here, and take seconds.
  void update(std::uint64_t now_us) noexcept {
    if (!serving_) {
      if (receiver_.installed() || !listener_.accept(socket_)) {
        return;
      }
      serving_ = true;
      heard_us_ = now_us;
    }
    if (was_busy_) {  // the time that took is not the other side's silence
      was_busy_ = false;
      heard_us_ = now_us;
    }
    if (!take_arrived()) {
      drop();
      return;
    }
    if (socket_.finished()) {
      socket_.close();
      end();
    } else if (!was_busy_ && now_us - heard_us_ > kSilenceUs) {
      drop();
    }
  }

 private:
  // Until a reply is due or nothing is left, as the main loop sleeps after this: a frame is longer than the buffer.
  // False if it makes no sense.
  [[nodiscard]] bool take_arrived() noexcept {
    auto bytes = std::array<std::byte, 512>{};
    while (!receiver_.installed() && !was_busy_) {
      const auto arrived = std::span{bytes}.first(socket_.read(bytes));
      if (arrived.empty()) {
        break;
      }
      if (!feed(arrived)) {
        return false;
      }
    }
    return true;
  }

  // Answers a frame that is complete. False if there is more behind it: the other side did not wait for the reply.
  [[nodiscard]] bool feed(std::span<const std::byte> arrived) noexcept {
    for (auto i = std::size_t{0u}; i < arrived.size(); ++i) {
      const auto reply = receiver_.feed(std::to_integer<std::uint8_t>(arrived[i]));
      if (!reply) {
        continue;
      }
      if (i + 1u != arrived.size()) {
        return false;
      }
      const auto data = std::array{static_cast<std::byte>(*reply)};
      socket_.write(data);
      socket_.flush();
      was_busy_ = true;
    }
    return true;
  }

  void drop() noexcept {
    socket_.abort();
    end();
  }

  void end() noexcept {
    receiver_.abort();
    serving_ = false;
  }

  Receiver& receiver_;
  Listener listener_{};
  Socket socket_{};
  bool serving_{false};
  bool was_busy_{false};
  std::uint64_t heard_us_{0u};
};

}  // namespace demo

#endif
