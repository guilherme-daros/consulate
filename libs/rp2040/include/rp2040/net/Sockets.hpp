#ifndef CONSULATE_RP2040_NET_SOCKETS_HPP
#define CONSULATE_RP2040_NET_SOCKETS_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "consulate/sync/RingBuffer.hpp"
#include "rp2040/net/Net.hpp"

struct pbuf;
struct tcp_pcb;
struct udp_pcb;

// TCP connections to a server, and UDP, on lwIP. Nothing here waits: things happen while Net::poll() is called, from
// the same loop.
//
//   auto socket = TcpSocket{};
//   socket.connect(address, 80);
//   ... once socket.state() == TcpSocket::State::Connected:
//   socket.write(request);
//   ... until socket.finished():
//   const auto count = socket.read(buffer);

namespace rp2040::net {

class TcpSocket {
 public:
  enum class State : std::uint8_t { Closed, Connecting, Connected };

  TcpSocket() noexcept = default;
  ~TcpSocket() noexcept { close(); }
  TcpSocket(const TcpSocket&) = delete;  // lwIP keeps its address
  TcpSocket& operator=(const TcpSocket&) = delete;

  [[nodiscard]] std::expected<void, NetError> connect(Ipv4Address address, std::uint16_t port) noexcept;

  [[nodiscard]] State state() const noexcept { return state_; }
  [[nodiscard]] bool connected() const noexcept { return state_ == State::Connected; }
  // Why the connection ended or never came to be, until the next connect(). lwIP takes about a minute to give up on a
  // server that does not answer, and longer on one that stops to, so keep a time limit of your own.
  [[nodiscard]] std::optional<NetError> error() const noexcept { return error_; }

  // Queues as much as there is room for and returns how much that was. Sent by flush(), or when it fills a packet.
  std::size_t write(std::span<const std::byte> data) noexcept;
  void flush() noexcept;

  // Returns 0 if nothing has arrived. Data that came before the connection ended can still be read.
  std::size_t read(std::span<std::byte> out) noexcept;
  [[nodiscard]] std::optional<std::uint8_t> read_byte() noexcept;
  // Nothing more will come, and everything has been read.
  [[nodiscard]] bool finished() const noexcept {
    return received_ == nullptr && (peer_closed_ || state_ == State::Closed);
  }

  // Ends the connection once what is queued has been sent. If something has not been read, it ends at once instead.
  // lwIP keeps one of its five connections busy until the server has agreed, for minutes if that is gone: use abort()
  // when giving up on it.
  void close() noexcept;
  // Ends the connection at once and drops what is queued.
  void abort() noexcept;

 private:
  struct Callbacks;

  void end(bool at_once) noexcept;

  tcp_pcb* pcb_{nullptr};
  pbuf* received_{nullptr};
  State state_{State::Closed};
  bool peer_closed_{false};
  std::optional<NetError> error_{};
};

struct Datagram {
  Ipv4Address address{};
  std::uint16_t port{0u};
  std::size_t size{0u};  // larger than the buffer if it did not fit; the rest is lost
};

namespace detail {
struct WaitingDatagram {
  pbuf* data{nullptr};
  Ipv4Address address{};
  std::uint16_t port{0u};
};
}  // namespace detail

class UdpSocket {
 public:
  static constexpr std::size_t kMaxSize = 1472u;  // in one packet

  UdpSocket() noexcept = default;
  ~UdpSocket() noexcept { close(); }
  UdpSocket(const UdpSocket&) = delete;  // lwIP keeps its address
  UdpSocket& operator=(const UdpSocket&) = delete;

  // Port 0 picks a free one, for a client.
  [[nodiscard]] std::expected<void, NetError> open(std::uint16_t port = 0u) noexcept;
  [[nodiscard]] std::expected<void, NetError> send(Ipv4Address address, std::uint16_t port,
                                                   std::span<const std::byte> data) noexcept;
  // The oldest datagram. Four wait at most; more are dropped.
  [[nodiscard]] std::optional<Datagram> receive(std::span<std::byte> out) noexcept;
  void close() noexcept;

 private:
  struct Callbacks;
  udp_pcb* pcb_{nullptr};
  consulate::sync::RingBuffer<detail::WaitingDatagram, 4> waiting_{};
};

}  // namespace rp2040::net

#endif
