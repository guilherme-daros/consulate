// net::TcpSocket, TcpListener and UdpSocket on lwIP's raw API.

#include "net/Sockets.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"

namespace net {

namespace {

[[nodiscard]] ip_addr_t to_lwip(const Ipv4Address& address) noexcept {
  auto out = ip_addr_t{};
  std::memcpy(&ip_2_ip4(&out)->addr, address.octets.data(), address.octets.size());
  return out;
}

[[nodiscard]] NetError to_error(err_t error) noexcept {
  switch (error) {
    case ERR_MEM:
    case ERR_BUF:
      return NetError::NoMemory;
    case ERR_USE:
      return NetError::Busy;
    case ERR_RTE:
    case ERR_IF:
      return NetError::NotReady;
    default:
      return NetError::InvalidArg;
  }
}

}  // namespace

// --- TCP ---

struct TcpSocket::Callbacks {
  static err_t connected(void* self, tcp_pcb*, err_t) noexcept {
    static_cast<TcpSocket*>(self)->state_ = State::Connected;
    return ERR_OK;
  }

  static err_t received(void* self, tcp_pcb*, pbuf* data, err_t) noexcept {
    auto& socket = *static_cast<TcpSocket*>(self);
    if (data == nullptr) {
      socket.peer_closed_ = true;
    } else if (socket.received_ == nullptr) {
      socket.received_ = data;
    } else {
      pbuf_cat(socket.received_, data);  // at most TCP_WND: only read() lets the server send more
    }
    return ERR_OK;
  }

  // lwIP has freed the connection already.
  static void failed(void* self, err_t error) noexcept {
    auto& socket = *static_cast<TcpSocket*>(self);
    const auto was_connected = socket.state_ == State::Connected;
    socket.pcb_ = nullptr;
    socket.state_ = State::Closed;
    if (was_connected) {
      socket.error_ = NetError::Lost;
    } else {
      socket.error_ = error == ERR_RST ? NetError::Refused : NetError::NoAnswer;
    }
  }
};

std::expected<void, NetError> TcpSocket::connect(Ipv4Address address, std::uint16_t port) noexcept {
  if (port == 0u) {
    return std::unexpected(NetError::InvalidArg);
  }
  if (pcb_ != nullptr) {
    return std::unexpected(NetError::Busy);
  }
  if (!Net::config()) {
    return std::unexpected(NetError::NotReady);
  }
  close();  // drops what an earlier connection left unread
  error_.reset();
  pcb_ = tcp_new();
  if (pcb_ == nullptr) {
    return std::unexpected(NetError::NoMemory);
  }
  tcp_arg(pcb_, this);
  tcp_recv(pcb_, Callbacks::received);
  tcp_err(pcb_, Callbacks::failed);
  const auto target = to_lwip(address);
  if (const auto error = tcp_connect(pcb_, &target, port, Callbacks::connected); error != ERR_OK) {
    close();
    return std::unexpected(to_error(error));
  }
  state_ = State::Connecting;
  return {};
}

std::size_t TcpSocket::write(std::span<const std::byte> data) noexcept {
  if (state_ != State::Connected) {
    return 0u;
  }
  auto size = std::min<std::size_t>(data.size(), room());
  // lwIP takes all or nothing, and may lack the memory for this much.
  while (size > 0u && tcp_write(pcb_, data.data(), static_cast<std::uint16_t>(size), TCP_WRITE_FLAG_COPY) != ERR_OK) {
    size /= 2u;
  }
  return size;
}

std::size_t TcpSocket::room() const noexcept { return state_ == State::Connected ? tcp_sndbuf(pcb_) : 0u; }

void TcpSocket::flush() noexcept {
  if (state_ == State::Connected) {
    tcp_output(pcb_);
  }
}

std::size_t TcpSocket::read(std::span<std::byte> out) noexcept {
  if (received_ == nullptr || out.empty()) {
    return 0u;
  }
  const auto size = static_cast<std::uint16_t>(std::min<std::size_t>(out.size(), received_->tot_len));
  pbuf_copy_partial(received_, out.data(), size, 0u);
  received_ = pbuf_free_header(received_, size);
  if (pcb_ != nullptr) {
    tcp_recved(pcb_, size);
  }
  return size;
}

std::optional<std::uint8_t> TcpSocket::read_byte() noexcept {
  auto byte = std::byte{};
  if (read({&byte, 1u}) == 0u) {
    return std::nullopt;
  }
  return std::to_integer<std::uint8_t>(byte);
}

void TcpSocket::adopt(tcp_pcb* pcb) noexcept {
  pcb_ = pcb;
  tcp_arg(pcb, this);
  tcp_recv(pcb, Callbacks::received);
  tcp_err(pcb, Callbacks::failed);
  state_ = State::Connected;
  error_.reset();
}

void TcpSocket::take_over(TcpSocket& other) noexcept {
  close();  // drops what an earlier connection left unread
  adopt(std::exchange(other.pcb_, nullptr));
  received_ = std::exchange(other.received_, nullptr);
  peer_closed_ = other.peer_closed_;
  other.close();
}

void TcpSocket::close() noexcept { end(/*at_once=*/false); }
void TcpSocket::abort() noexcept { end(/*at_once=*/true); }

void TcpSocket::end(bool at_once) noexcept {
  if (received_ != nullptr) {
    pbuf_free(received_);
    received_ = nullptr;
  }
  if (pcb_ != nullptr) {
    tcp_arg(pcb_, nullptr);
    tcp_recv(pcb_, nullptr);
    tcp_err(pcb_, nullptr);
    if (at_once || tcp_close(pcb_) != ERR_OK) {
      tcp_abort(pcb_);
    }
    pcb_ = nullptr;
  }
  state_ = State::Closed;
  peer_closed_ = false;
}

struct TcpListener::Callbacks {
  static err_t accepted(void* self, tcp_pcb* pcb, err_t error) noexcept {
    if (self == nullptr || pcb == nullptr || error != ERR_OK) {
      return ERR_VAL;
    }
    for (auto& socket : static_cast<TcpListener*>(self)->waiting_) {
      if (!socket.connected()) {
        socket.close();  // one may have been lost while it waited, with data left
        socket.adopt(pcb);
        return ERR_OK;
      }
    }
    return ERR_MEM;  // lwIP aborts the connection
  }
};

std::expected<void, NetError> TcpListener::listen(std::uint16_t port) noexcept {
  if (port == 0u) {
    return std::unexpected(NetError::InvalidArg);
  }
  if (pcb_ != nullptr) {
    return std::unexpected(NetError::Busy);
  }
  if (!Net::config()) {
    return std::unexpected(NetError::NotReady);
  }
  auto* const pcb = tcp_new();
  if (pcb == nullptr) {
    return std::unexpected(NetError::NoMemory);
  }
  ip_set_option(pcb, SOF_REUSEADDR);
  if (const auto error = tcp_bind(pcb, IP4_ADDR_ANY, port); error != ERR_OK) {
    tcp_abort(pcb);
    return std::unexpected(to_error(error));
  }
  auto error = err_t{ERR_OK};
  pcb_ = tcp_listen_with_backlog_and_err(pcb, TCP_DEFAULT_LISTEN_BACKLOG, &error);  // a smaller one in its place
  if (pcb_ == nullptr) {
    tcp_abort(pcb);
    return std::unexpected(to_error(error));
  }
  tcp_arg(pcb_, this);
  tcp_accept(pcb_, Callbacks::accepted);
  return {};
}

bool TcpListener::accept(TcpSocket& socket) noexcept {
  if (socket.pcb_ != nullptr) {
    return false;
  }
  for (auto& waiting : waiting_) {
    if (waiting.connected()) {
      socket.take_over(waiting);
      return true;
    }
  }
  return false;
}

void TcpListener::close() noexcept {
  if (pcb_ != nullptr) {
    tcp_close(pcb_);  // cannot fail for a listener
    pcb_ = nullptr;
  }
  for (auto& waiting : waiting_) {
    waiting.abort();
  }
}

// --- UDP ---

struct UdpSocket::Callbacks {
  static void received(void* self, udp_pcb*, pbuf* data, const ip_addr_t* address, u16_t port) noexcept {
    auto waiting = detail::WaitingDatagram{.data = data, .address = {}, .port = port};
    std::memcpy(waiting.address.octets.data(), &ip_2_ip4(address)->addr, waiting.address.octets.size());
    if (!static_cast<UdpSocket*>(self)->waiting_.try_push(waiting)) {
      pbuf_free(data);
    }
  }
};

std::expected<void, NetError> UdpSocket::open(std::uint16_t port) noexcept {
  if (pcb_ != nullptr) {
    return std::unexpected(NetError::Busy);
  }
  if (!Net::config()) {
    return std::unexpected(NetError::NotReady);
  }
  pcb_ = udp_new();
  if (pcb_ == nullptr) {
    return std::unexpected(NetError::NoMemory);
  }
  if (const auto error = udp_bind(pcb_, IP4_ADDR_ANY, port); error != ERR_OK) {
    close();
    return std::unexpected(to_error(error));
  }
  udp_recv(pcb_, Callbacks::received, this);
  return {};
}

std::expected<void, NetError> UdpSocket::send(Ipv4Address address, std::uint16_t port,
                                              std::span<const std::byte> data) noexcept {
  if (data.size() > kMaxSize || port == 0u) {
    return std::unexpected(NetError::InvalidArg);
  }
  if (pcb_ == nullptr) {
    return std::unexpected(NetError::NotReady);
  }
  const auto size = static_cast<std::uint16_t>(data.size());
  auto* const packet = pbuf_alloc(PBUF_TRANSPORT, size, PBUF_RAM);
  if (packet == nullptr) {
    return std::unexpected(NetError::NoMemory);
  }
  pbuf_take(packet, data.data(), size);
  const auto target = to_lwip(address);
  const auto error = udp_sendto(pcb_, packet, &target, port);
  pbuf_free(packet);
  if (error != ERR_OK) {
    return std::unexpected(to_error(error));
  }
  return {};
}

std::optional<Datagram> UdpSocket::receive(std::span<std::byte> out) noexcept {
  const auto next = waiting_.try_pop();
  if (!next) {
    return std::nullopt;
  }
  const auto datagram = Datagram{.address = next->address, .port = next->port, .size = next->data->tot_len};
  pbuf_copy_partial(next->data, out.data(), static_cast<std::uint16_t>(std::min(out.size(), datagram.size)), 0u);
  pbuf_free(next->data);
  return datagram;
}

void UdpSocket::close() noexcept {
  if (pcb_ != nullptr) {
    udp_remove(pcb_);
    pcb_ = nullptr;
  }
  while (const auto next = waiting_.try_pop()) {
    pbuf_free(next->data);
  }
}

}  // namespace net
