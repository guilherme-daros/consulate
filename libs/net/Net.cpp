// net::Net: an lwIP network interface on a net::Link.

#include "net/Net.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>

#include "consulate/sync/RingBuffer.hpp"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

namespace {

using net::Ipv4Address;

constexpr auto kMtu = std::uint16_t{1500u};
constexpr auto kMaxFrame = std::size_t{kMtu + SIZEOF_ETH_HDR};

const net::Link* g_link = nullptr;  // nothing before start()
netif g_netif{};
dhcp g_dhcp{};
bool g_serves = false;  // the address is the board's own choice
net::NetCounters g_counters{};

// Frames wait here for poll(). The link may hand one over while lwIP is sending, and lwIP must not be entered twice.
consulate::sync::RingBuffer<pbuf*, 16> g_received;
static_assert(decltype(g_received)::kCapacity >= PBUF_POOL_SIZE);

void on_frame(std::span<const std::uint8_t> frame) noexcept {
  auto* buffer =
      frame.size() <= kMaxFrame ? pbuf_alloc(PBUF_RAW, static_cast<std::uint16_t>(frame.size()), PBUF_POOL) : nullptr;
  if (buffer == nullptr) {
    ++g_counters.dropped;
    return;
  }
  pbuf_take(buffer, frame.data(), static_cast<std::uint16_t>(frame.size()));
  if (!g_received.try_push(buffer)) {
    pbuf_free(buffer);
    ++g_counters.dropped;
    return;
  }
  ++g_counters.received;
}

err_t send(netif*, pbuf* packet) noexcept {
  static auto whole = std::array<std::uint8_t, kMaxFrame>{};
  if (packet->tot_len > whole.size()) {
    return ERR_BUF;
  }
  auto frame = std::span{static_cast<const std::uint8_t*>(packet->payload), packet->len};
  if (packet->next != nullptr) {
    pbuf_copy_partial(packet, whole.data(), packet->tot_len, 0u);
    frame = std::span{whole}.first(packet->tot_len);
  }
  if (!g_link->send(frame)) {
    ++g_counters.dropped;
    return ERR_IF;
  }
  ++g_counters.sent;
  return ERR_OK;
}

err_t set_up_netif(netif* interface) noexcept {
  interface->name[0] = 'w';
  interface->name[1] = 'l';
  interface->output = etharp_output;
  interface->linkoutput = send;
  interface->mtu = kMtu;
  interface->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
  const auto mac = g_link->address();
  static_assert(mac.size() == NETIF_MAX_HWADDR_LEN);
  std::ranges::copy(mac, interface->hwaddr);
  interface->hwaddr_len = static_cast<std::uint8_t>(mac.size());
  return ERR_OK;
}

// A lookup cannot be cancelled in lwIP, so an answer comes with the number of its question.
std::uintptr_t g_lookup = 0u;
std::optional<std::expected<Ipv4Address, net::NetError>> g_lookup_result;

[[nodiscard]] Ipv4Address to_address(const ip4_addr_t& address) noexcept {
  auto out = Ipv4Address{};
  std::memcpy(out.octets.data(), &address.addr, out.octets.size());  // it is in network byte order
  return out;
}

void on_lookup(const char*, const ip_addr_t* address, void* lookup) noexcept {
  if (reinterpret_cast<std::uintptr_t>(lookup) != g_lookup) {
    return;
  }
  if (address != nullptr) {
    g_lookup_result = to_address(*ip_2_ip4(address));
  } else {
    g_lookup_result = std::unexpected(net::NetError::NotFound);
  }
}

}  // namespace

namespace net {

namespace {

std::expected<void, NetError> set_up(const Link& link, const char* hostname) noexcept {
  if (link.address() == std::array<std::uint8_t, 6>{}) {
    return std::unexpected(NetError::NoInterface);
  }
  g_link = &link;
  lwip_init();
  netif_add_noaddr(&g_netif, nullptr, set_up_netif, ethernet_input);
  netif_set_hostname(&g_netif, hostname);
  netif_set_default(&g_netif);
  netif_set_up(&g_netif);
  g_link->set_receiver(on_frame);
  return {};
}

}  // namespace

std::expected<void, NetError> Net::start(const Link& link, const char* hostname) noexcept {
  if (g_link != nullptr) {
    return g_serves ? std::expected<void, NetError>{std::unexpected(NetError::Busy)} : std::expected<void, NetError>{};
  }
  if (const auto ready = set_up(link, hostname); !ready) {
    return ready;
  }
  dhcp_set_struct(&g_netif, &g_dhcp);
  dhcp_start(&g_netif);  // asks for an address whenever the link comes up
  return {};
}

std::expected<void, NetError> Net::serve(const Link& link, const char* hostname, Ipv4Address address) noexcept {
  const auto first = address.octets[0];  // 127 is the device itself, and from 224 on they are for groups
  if (first == 0u || first == 127u || first >= 224u || address.octets[3] == 0u || address.octets[3] == 255u) {
    return std::unexpected(NetError::InvalidArg);
  }
  if (g_link != nullptr) {
    return g_serves ? std::expected<void, NetError>{} : std::expected<void, NetError>{std::unexpected(NetError::Busy)};
  }
  if (const auto ready = set_up(link, hostname); !ready) {
    return ready;
  }
  auto own = ip4_addr_t{};
  std::memcpy(&own.addr, address.octets.data(), address.octets.size());
  auto netmask = ip4_addr_t{};
  IP4_ADDR(&netmask, 255, 255, 255, 0);
  netif_set_addr(&g_netif, &own, &netmask, &own);
  g_serves = true;
  return {};
}

void Net::poll() noexcept {
  if (g_link == nullptr) {
    return;
  }
  g_link->poll();
  const auto up = g_link->up();
  if (up != (netif_is_link_up(&g_netif) != 0)) {
    if (up) {
      netif_set_link_up(&g_netif);
    } else {
      netif_set_link_down(&g_netif);
    }
  }
  // At most what is waiting now, so that a busy network cannot hold up the main loop.
  for (auto waiting = g_received.size(); waiting > 0u; --waiting) {
    auto* const buffer = *g_received.try_pop();
    if (!up || g_netif.input(buffer, &g_netif) != ERR_OK) {
      pbuf_free(buffer);
    }
  }
  sys_check_timeouts();
}

std::optional<Ipv4Config> Net::config() noexcept {
  if (g_link == nullptr || !netif_is_link_up(&g_netif) || (!g_serves && dhcp_supplied_address(&g_netif) == 0u)) {
    return std::nullopt;
  }
  return Ipv4Config{
      .address = to_address(*netif_ip4_addr(&g_netif)),
      .netmask = to_address(*netif_ip4_netmask(&g_netif)),
      .gateway = to_address(*netif_ip4_gw(&g_netif)),
      .dns = to_address(*ip_2_ip4(dns_getserver(0u))),
  };
}

std::expected<void, NetError> Net::start_lookup(std::string_view name) noexcept {
  auto text = std::array<char, DNS_MAX_NAME_LENGTH>{};  // zero at the end
  if (name.empty() || name.size() >= text.size()) {
    return std::unexpected(NetError::InvalidArg);
  }
  if (!config()) {
    return std::unexpected(NetError::NotReady);
  }
  std::ranges::copy(name, text.begin());
  ++g_lookup;
  g_lookup_result.reset();
  auto address = ip_addr_t{};
  switch (dns_gethostbyname(text.data(), &address, on_lookup, reinterpret_cast<void*>(g_lookup))) {
    case ERR_OK:  // known already
      g_lookup_result = to_address(*ip_2_ip4(&address));
      return {};
    case ERR_INPROGRESS:
      return {};
    case ERR_MEM:
      return std::unexpected(NetError::NoMemory);
    default:
      return std::unexpected(NetError::NotFound);
  }
}

std::optional<std::expected<Ipv4Address, NetError>> Net::lookup_result() noexcept { return g_lookup_result; }

NetCounters Net::counters() noexcept { return g_counters; }

}  // namespace net
