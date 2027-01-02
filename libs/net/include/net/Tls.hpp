#ifndef CONSULATE_NET_TLS_HPP
#define CONSULATE_NET_TLS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include "net/Net.hpp"
#include "net/Sockets.hpp"

// An encrypted connection to a server whose name is checked: TLS 1.2, as a client, on a TcpSocket.
//
//   auto socket = TlsSocket{};
//   socket.connect(address, 443, {.host = "example.com", .roots = kRoots});
//   ... from the main loop, along with Net::poll():
//   socket.update();
//   ... once socket.connected():
//   socket.write(request);
//   ... until socket.finished():
//   const auto count = socket.read(buffer);

namespace net {

enum class TlsError : std::uint8_t {
  Network,      // network_error() says what
  NoMemory,     // the server's certificates are too large. It may look like another error too
  NoRandom,     // the source of random numbers does not work
  BadRoots,     // `roots` has something that is not a certificate, or nothing
  Untrusted,    // none of `roots` vouches for the server, or its certificate is not for servers
  WrongName,    // the server is someone else
  WrongTime,    // a certificate is not valid yet, or not any more
  NoAgreement,  // the server refused, or wants something that is not supported, such as TLS 1.3 only
  Cut,          // the connection ended too early: something may be missing
  Broken,       // what arrived is not what the server sent, or not TLS; or the server says that of what it got
};

namespace detail {
// In the order of TlsError. A test has the switch that a new error breaks.
inline constexpr auto kTlsErrorNames = std::array{
    "network error",
    "out of memory",
    "no random numbers",
    "no valid root certificate given",
    "the server's certificate is not trusted",
    "the server's certificate is for another name",
    "the server's certificate is not valid at this time",
    "no agreement with the server on how to encrypt",
    "the connection was cut",
    "invalid data",
};
static_assert(kTlsErrorNames.size() == static_cast<std::size_t>(TlsError::Broken) + 1u);
}  // namespace detail

[[nodiscard]] constexpr const char* name(TlsError error) noexcept {
  const auto index = static_cast<std::size_t>(error);
  return index < detail::kTlsErrorNames.size() ? detail::kTlsErrorNames[index] : "unknown";
}

using Certificate = std::span<const std::uint8_t>;  // in DER

// Whom to trust. Everything must stay as it is until the connection has ended, except `host`.
struct TlsPeer {
  std::string_view host{};               // the server's name, or its address as text: see the README
  std::span<const Certificate> roots{};  // of those who may vouch for the server
  // Seconds since 1970. Without it, a certificate that has run out is accepted.
  std::optional<std::uint64_t> time{};
};

// One at a time can be in use, as its 48 KB of memory are there once.
class TlsSocket {
 public:
  using State = TcpSocket::State;

  TlsSocket() noexcept = default;
  ~TlsSocket() noexcept { close(); }
  TlsSocket(const TlsSocket&) = delete;  // the connection keeps its address
  TlsSocket& operator=(const TlsSocket&) = delete;

  // Busy if another TlsSocket is in use.
  [[nodiscard]] std::expected<void, NetError> connect(Ipv4Address address, std::uint16_t port,
                                                      const TlsPeer& peer) noexcept;

  // Agrees with the server on the keys, and sends what is left. One call calculates for a part of a second at most if
  // all certificates are signed with elliptic curves, and longer for each RSA signature: see the README of the chip's
  // library.
  void update() noexcept;

  // Connected once the server has shown who it is. Keep a time limit of your own, as with TcpSocket.
  [[nodiscard]] State state() const noexcept { return state_; }
  [[nodiscard]] bool connected() const noexcept { return state_ == State::Connected; }
  // Why the connection ended or never came to be, until the next connect(). None if the server ended it properly.
  [[nodiscard]] std::optional<TlsError> error() const noexcept { return error_; }
  [[nodiscard]] std::optional<NetError> network_error() const noexcept { return tcp_.error(); }

  // Queues as much as there is room for and returns how much that was.
  std::size_t write(std::span<const std::byte> data) noexcept;
  void flush() noexcept { tcp_.flush(); }

  // Returns 0 if nothing has arrived, or at the end. All it returns is from the server and complete so far.
  std::size_t read(std::span<std::byte> out) noexcept;
  // Nothing more will come, and everything has been read. Only read() finds that out.
  [[nodiscard]] bool finished() const noexcept { return state_ == State::Closed; }

  // Sends what write() took, says goodbye and ends the connection; see TcpSocket::close() and abort(). Read the answer
  // first: if more arrives after this, the rest may be lost. Afterwards error() is Cut if lwIP had no memory left for
  // all of it.
  void close() noexcept;
  void abort() noexcept;

 private:
  struct Io;

  void fail(int code) noexcept;
  void end() noexcept;
  void release() noexcept;

  TcpSocket tcp_{};
  State state_{State::Closed};
  std::optional<TlsError> error_{};
};

}  // namespace net

#endif
