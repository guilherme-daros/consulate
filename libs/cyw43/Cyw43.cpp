// cyw43::Cyw43 and cyw43::Bluetooth, on the upstream cyw43-driver. The processor that the chip is wired to provides the
// bus (cyw43_internal.h, cyw43_spi.h), the pins and the clock (cyw43_configport.h).

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>

#include "cyw43/Cyw43.hpp"
#if CYW43_ENABLE_BLUETOOTH  // the library with Bluetooth
#include "cyw43/Bluetooth.hpp"
#include "cyw43/BtBus.hpp"
#endif

extern "C" {
#include "cyw43.h"
#include "cyw43_country.h"
#include "cyw43_internal.h"
#if CYW43_ENABLE_BLUETOOTH
#include "cyw43_btbus.h"
#include "cyw43_btfw_43439.h"
#endif
}

namespace {

static_assert(CYW43_NUM_GPIOS == cyw43::Cyw43::kGpioCount);

bool g_started = false;
bool g_joined = false;
bool g_no_answer = false;    // to the last join
bool g_wants_wpa3 = false;   // the last join
bool g_poll_wanted = false;  // there is work that no report of the chip will bring
std::uint32_t g_scan_started_us = 0u;
cyw43::Cyw43::FrameReceiver g_receiver = nullptr;
cyw43::Cyw43::FrameReceiver g_access_point_receiver = nullptr;

constexpr auto kScanTimeoutUs = std::uint32_t{10'000'000u};

const std::uint8_t* bytes_of(std::string_view text) noexcept {
  return reinterpret_cast<const std::uint8_t*>(text.data());
}

// Whether a network can have this name and this password; none if it is empty.
bool is_network(std::string_view ssid, std::string_view password) noexcept {
  return !ssid.empty() && ssid.size() <= wifi::kMaxSsidLength &&
         (password.empty() ||
          (password.size() >= wifi::kMinPasswordLength && password.size() <= wifi::kMaxPasswordLength));
}

bool is_country(wifi::Country country) noexcept {
  const auto is_capital = [](char ch) {
    return ch >= 'A' && ch <= 'Z';
  };
  return is_capital(country.first) && is_capital(country.second);
}
std::uint32_t driver_country(wifi::Country country) noexcept {
  return static_cast<std::uint32_t>(CYW43_COUNTRY(country.first, country.second, 0));
}

// The elements of the beacon, which are behind the part of the chip's report that the driver describes in its header.
// The offsets are those of cyw43_scan_result_internal_t in cyw43_ll.c. The limit is what keeps this inside the driver's
// buffer of 2048 bytes, where the network starts at byte 104: the driver compares both only with what the report says
// of itself. Beacons are shorter.
std::span<const std::uint8_t> elements_of(const cyw43_ev_scan_result_t& found) noexcept {
  constexpr auto kNetworkAt = std::size_t{12u};  // in the report: before it is what the reports have in common
  constexpr auto kOffsetAt = std::size_t{116u};  // in the network, as is what they are given relative to
  constexpr auto kSizeAt = std::size_t{120u};
  constexpr auto kLongest = std::uint32_t{1500u};
  static_assert(offsetof(cyw43_ev_scan_result_t, bssid) == kNetworkAt + 8u);
  const auto* const network = reinterpret_cast<const std::uint8_t*>(&found) + kNetworkAt;
  auto offset = std::uint16_t{0u};
  auto size = std::uint32_t{0u};
  std::memcpy(&offset, network + kOffsetAt, sizeof(offset));
  std::memcpy(&size, network + kSizeAt, sizeof(size));
  return offset <= kLongest && size <= kLongest - offset ? std::span{network + offset, size}
                                                         : std::span<const std::uint8_t>{};
}

// Runs inside poll() or any request, so it must not make a request itself.
int on_scan_result(void* env, const cyw43_ev_scan_result_t* found) noexcept {
  auto network = wifi::Network{};
  network.ssid_length = static_cast<std::uint8_t>(std::min<std::size_t>(found->ssid_len, wifi::kMaxSsidLength));
  std::memcpy(network.ssid_chars.data(), found->ssid, network.ssid_length);
  std::memcpy(network.bssid.data(), found->bssid, network.bssid.size());
  network.channel = static_cast<std::uint8_t>(found->channel);
  network.rssi = found->rssi;
  network.security = cyw43::security_of(found->auth_mode, elements_of(*found));
  static_cast<wifi::ScanResults*>(env)->add(network);
  return 0;
}

[[nodiscard]] constexpr wifi::Error to_error(int code) noexcept {
  switch (-code) {
    case CYW43_ETIMEDOUT:
      return wifi::Error::Timeout;
    case CYW43_EINVAL:
      return wifi::Error::InvalidArg;
    default:
      return wifi::Error::NoResponse;
  }
}

#if CYW43_ENABLE_BLUETOOTH
// The chip's address space for BtBus, over the driver's backplane access.
struct Backplane {
  cyw43_ll_t* ll = nullptr;

  std::uint32_t read_reg(std::uint32_t address) noexcept { return cyw43_ll_read_backplane_reg(ll, address); }
  void write_reg(std::uint32_t address, std::uint32_t value) noexcept {
    cyw43_ll_write_backplane_reg(ll, address, value);
  }
  void read(std::uint32_t address, std::span<std::uint8_t> data) noexcept {
    static_cast<void>(cyw43_ll_read_backplane_mem(ll, address, data.size(), data.data()));
  }
  void write(std::uint32_t address, std::span<const std::uint8_t> data) noexcept {
    static_cast<void>(cyw43_ll_write_backplane_mem(ll, address, data.size(), data.data()));
  }
  void delay_ms(std::uint32_t ms) noexcept { cyw43_delay_ms(ms); }
};

using BtRings = cyw43::BtBus<Backplane>;
static_assert(BtRings::kBlockSize == CYW43_BUS_MAX_BLOCK_SIZE);

Backplane g_backplane;
BtRings g_bt{g_backplane};

[[nodiscard]] constexpr int to_cyw43(cyw43::BtBusError error) noexcept {
  switch (error) {
    case cyw43::BtBusError::Timeout:
      return -CYW43_ETIMEDOUT;
    case cyw43::BtBusError::TooLong:
      return -CYW43_EINVAL;
    case cyw43::BtBusError::QueueFull:
      return -CYW43_EPERM;
    default:
      return -CYW43_EIO;
  }
}

// What cyw43_btbus_write() and cyw43_btbus_read() below have returned, through the driver.
[[nodiscard]] constexpr ble::HciError to_hci_error(int code) noexcept {
  switch (-code) {
    case CYW43_EPERM:
      return ble::HciError::Busy;
    case CYW43_EINVAL:
      return ble::HciError::TooLong;
    default:
      return ble::HciError::Failed;
  }
}
#endif

}  // namespace

extern "C" {

#if CYW43_ENABLE_BLUETOOTH
// --- Bluetooth: cyw43_btbus.h. Buffers have 4 bytes in front of the packet, the last of them its type. ---

int cyw43_btbus_init(cyw43_ll_t* self) {
  g_backplane.ll = self;
  const auto result = g_bt.init({cyw43_btfw_43439, cyw43_btfw_43439_len});
  return result ? 0 : to_cyw43(result.error());
}

int cyw43_btbus_write(std::uint8_t* buf, std::uint32_t size) {
  const auto result = g_bt.send(buf[3], {buf + BtRings::kHeaderSize, size - BtRings::kHeaderSize});
  return result ? 0 : to_cyw43(result.error());
}

int cyw43_btbus_read(std::uint8_t* buf, std::uint32_t max_size, std::uint32_t* size) {
  *size = 0u;
  const auto result = g_bt.receive({buf + BtRings::kHeaderSize, max_size - BtRings::kHeaderSize});
  if (!result) {
    return to_cyw43(result.error());
  }
  if (result->length != 0u) {
    buf[3] = result->type;
    *size = static_cast<std::uint32_t>(result->length + BtRings::kHeaderSize);
  }
  return 0;
}

// Called by cyw43_poll() when the chip reports something. Bluetooth::receive() asks by itself.
void cyw43_bluetooth_hci_process(void) {}
#endif

// --- Host: the part of cyw43_configport.h that needs nothing of the processor ---

void cyw43_hal_get_mac(int, std::uint8_t buf[6]) { std::memcpy(buf, cyw43_state.mac, 6u); }

// Nothing runs in the background: the work waits for Cyw43::poll(), and Cyw43::wait() does not make it wait longer.
void cyw43_schedule_internal_poll_dispatch(void (*)(void)) { g_poll_wanted = true; }

// --- The driver's events on their way to it (--wrap, see README.md), as it does not keep them ---

void __real_cyw43_cb_process_async_event(void* cb_data, const cyw43_async_event_t* event);

void __wrap_cyw43_cb_process_async_event(void* cb_data, const cyw43_async_event_t* event) {
  g_poll_wanted = true;  // it may come during a request, after the loop has looked at what this changes
  // The driver takes those of the access point for the joined network's: a phone that leaves could end that. All it
  // needs of them is whether there is a link.
  if (event->interface == CYW43_ITF_AP && event->event_type != CYW43_EV_LINK) {
    return;
  }
  // An access point of that name has another protection. The driver would ask for the oldest one now. Without that, the
  // chip finds another access point or the join fails.
  if (g_wants_wpa3 && event->event_type == CYW43_EV_PRUNE) {
    return;
  }
  if (event->event_type == CYW43_EV_AUTH) {
    g_no_answer = event->status == CYW43_STATUS_NO_ACK || event->status == CYW43_STATUS_TIMEOUT;
  }
  __real_cyw43_cb_process_async_event(cb_data, event);
}

// --- What the driver tells the TCP/IP stack. net/Net.cpp asks for the link instead, and takes the frames. ---

void cyw43_cb_tcpip_init(cyw43_t*, int) {}
void cyw43_cb_tcpip_deinit(cyw43_t*, int) {}

void cyw43_cb_tcpip_set_link_up(cyw43_t*, int itf) {
  if (itf == CYW43_ITF_STA) {
    g_joined = true;
  }
}

void cyw43_cb_tcpip_set_link_down(cyw43_t*, int itf) {
  if (itf == CYW43_ITF_STA) {
    g_joined = false;
  }
}

void cyw43_cb_process_ethernet(void*, int itf, std::size_t len, const std::uint8_t* buf) {
  g_poll_wanted = true;  // the same
  const auto receiver = itf == CYW43_ITF_AP ? g_access_point_receiver : itf == CYW43_ITF_STA ? g_receiver : nullptr;
  if (receiver != nullptr) {
    receiver({buf, len});
  }
}

}  // extern "C"

namespace cyw43 {

std::expected<void, wifi::Error> Cyw43::start() noexcept {
  if (g_started) {
    return {};
  }
  cyw43_init(&cyw43_state);
  // The driver powers the chip up on the first request, so make one that changes nothing.
  auto level = false;
  if (const auto result = cyw43_gpio_get(&cyw43_state, 0, &level); result != 0) {
    cyw43_deinit(&cyw43_state);
    cyw43_hal_pin_low(CYW43_PIN_WL_REG_ON);
    return std::unexpected(to_error(result));
  }
  g_started = true;
  return {};
}

bool Cyw43::started() noexcept { return g_started; }

void Cyw43::stop() noexcept {
  if (!g_started) {
    return;
  }
  g_started = false;
  g_joined = false;
  cyw43_deinit(&cyw43_state);
  cyw43_hal_pin_low(CYW43_PIN_WL_REG_ON);
}

std::expected<void, wifi::Error> Cyw43::write_gpio(unsigned gpio, bool high) noexcept {
  if (gpio >= kGpioCount) {
    return std::unexpected(wifi::Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  if (const auto result = cyw43_gpio_set(&cyw43_state, static_cast<int>(gpio), high); result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

std::expected<bool, wifi::Error> Cyw43::read_gpio(unsigned gpio) noexcept {
  if (gpio >= kGpioCount) {
    return std::unexpected(wifi::Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  auto level = false;
  if (const auto result = cyw43_gpio_get(&cyw43_state, static_cast<int>(gpio), &level); result != 0) {
    return std::unexpected(to_error(result));
  }
  return level;
}

void Cyw43::poll() noexcept {
  if (g_started && cyw43_poll != nullptr) {
    g_poll_wanted = false;
    cyw43_poll();
  }
}

void Cyw43::wait(std::uint32_t max_us) noexcept {
  if (g_started && !g_poll_wanted) {
    cyw43_hal_wait_host_wake(max_us);
  }
}

std::expected<void, wifi::Error> Cyw43::enable_station(wifi::Country country) noexcept {
  if (!is_country(country)) {
    return std::unexpected(wifi::Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  cyw43_wifi_set_up(&cyw43_state, CYW43_ITF_STA, true, driver_country(country));
  if ((cyw43_state.itf_state & (1u << CYW43_ITF_STA)) == 0u) {
    return std::unexpected(wifi::Error::NoResponse);
  }
  return {};
}

std::expected<void, wifi::Error> Cyw43::start_scan(wifi::ScanResults& results) noexcept {
  if (!g_started || cyw43_state.itf_state == 0u) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  if (cyw43_wifi_scan_active(&cyw43_state)) {
    return std::unexpected(wifi::Error::Busy);
  }
  results.clear();
  g_scan_started_us = cyw43_hal_ticks_us();
  auto options = cyw43_wifi_scan_options_t{};  // every network, active scan
  if (const auto result = cyw43_wifi_scan(&cyw43_state, &options, &results, on_scan_result); result != 0) {
    cyw43_state.wifi_scan_state = 0u;
    return std::unexpected(to_error(result));
  }
  return {};
}

std::expected<bool, wifi::Error> Cyw43::scan_finished() noexcept {
  if (!cyw43_wifi_scan_active(&cyw43_state)) {
    return true;
  }
  if (cyw43_hal_ticks_us() - g_scan_started_us < kScanTimeoutUs) {
    return false;
  }
  cyw43_state.wifi_scan_state = 0u;  // late results are ignored, so the list may go
  return std::unexpected(wifi::Error::Timeout);
}

std::expected<void, wifi::Error> Cyw43::join(std::string_view ssid, std::string_view password,
                                             wifi::Protection protection) noexcept {
  if (!is_network(ssid, password)) {
    return std::unexpected(wifi::Error::InvalidArg);
  }
  if (!g_started || (cyw43_state.itf_state & (1u << CYW43_ITF_STA)) == 0u) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  g_joined = false;
  g_no_answer = false;
  cyw43_state.pend_rejoin = false;  // for an earlier join, which it would do with the new name
  cyw43_state.pend_rejoin_wpa = false;
  g_wants_wpa3 = !password.empty() && protection == wifi::Protection::Wpa3;
  const auto secured = g_wants_wpa3 ? CYW43_AUTH_WPA3_SAE_AES_PSK : CYW43_AUTH_WPA2_MIXED_PSK;
  if (const auto result =
          cyw43_wifi_join(&cyw43_state, ssid.size(), bytes_of(ssid), password.size(), bytes_of(password),
                          password.empty() ? CYW43_AUTH_OPEN : secured, nullptr, CYW43_CHANNEL_NONE);
      result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

std::expected<void, wifi::Error> Cyw43::set_power_save(bool enabled) noexcept {
  if (!g_started) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  if (const auto result = cyw43_wifi_pm(&cyw43_state, enabled ? CYW43_DEFAULT_PM : CYW43_NONE_PM); result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

void Cyw43::leave() noexcept {
  if (g_started) {
    g_joined = false;
    static_cast<void>(cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA));
  }
}

wifi::JoinStatus Cyw43::join_status() noexcept {
  if (g_joined) {
    return wifi::JoinStatus::Joined;
  }
  switch (cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA)) {
    case CYW43_LINK_JOIN:
      return wifi::JoinStatus::Joining;
    case CYW43_LINK_NONET:
      return wifi::JoinStatus::NetworkNotFound;
    case CYW43_LINK_BADAUTH:
      return g_no_answer ? wifi::JoinStatus::NoAnswer : wifi::JoinStatus::WrongPassword;
    case CYW43_LINK_FAIL:
      return g_no_answer ? wifi::JoinStatus::NoAnswer : wifi::JoinStatus::Failed;
    default:
      return wifi::JoinStatus::Idle;
  }
}

void Cyw43::set_receiver(FrameReceiver receiver) noexcept { g_receiver = receiver; }

namespace {

std::expected<void, wifi::Error> send(int itf, std::span<const std::uint8_t> frame) noexcept {
  if (!g_started) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  if (const auto result = cyw43_send_ethernet(&cyw43_state, itf, frame.size(), frame.data(), false); result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

// One of the chip's settings for the access point: the driver has no function for them, and reports no failure to set
// one.
std::optional<std::uint32_t> access_point_setting(std::string_view name) noexcept {
  auto buffer = std::array<std::uint8_t, 32>{};
  std::ranges::copy(name, buffer.begin());
  buffer[name.size() + 1u] = CYW43_ITF_AP;  // behind the name and its zero, in four bytes
  if (cyw43_ioctl(&cyw43_state, CYW43_IOCTL_GET_VAR, name.size() + 5u, buffer.data(), CYW43_ITF_STA) != 0) {
    return std::nullopt;
  }
  auto value = std::uint32_t{0u};
  std::memcpy(&value, buffer.data(), sizeof(value));
  return value;
}

// How frames are encrypted, with AES, and how a device proves that it knows the password, for WPA and for WPA2. The
// values matter: the driver does not tell if the chip refuses to answer.
[[nodiscard]] bool access_point_is_right(bool is_open) noexcept {
  constexpr auto kAes = std::uint32_t{4u};
  constexpr auto kWpaOrWpa2 = std::uint32_t{0x84u};
  return access_point_setting("bss") == 1u && access_point_setting("bsscfg:wsec") == (is_open ? 0u : kAes) &&
         access_point_setting("bsscfg:wpa_auth") == (is_open ? 0u : kWpaOrWpa2);
}

// The driver leaves this as it was when it makes an open network after a protected one.
void forget_access_point_protection() noexcept {
  constexpr auto kName = std::string_view{"bsscfg:wpa_auth"};
  auto buffer = std::array<std::uint8_t, kName.size() + 1u + 8u>{};
  std::ranges::copy(kName, buffer.begin());
  buffer[kName.size() + 1u] = CYW43_ITF_AP;
  static_cast<void>(cyw43_ioctl(&cyw43_state, CYW43_IOCTL_SET_VAR, buffer.size(), buffer.data(), CYW43_ITF_STA));
}

}  // namespace

std::expected<void, wifi::Error> Cyw43::send_frame(std::span<const std::uint8_t> frame) noexcept {
  return send(CYW43_ITF_STA, frame);
}

void Cyw43::set_access_point_receiver(FrameReceiver receiver) noexcept { g_access_point_receiver = receiver; }
std::expected<void, wifi::Error> Cyw43::send_access_point_frame(std::span<const std::uint8_t> frame) noexcept {
  return send(CYW43_ITF_AP, frame);
}

std::expected<void, wifi::Error> Cyw43::start_access_point(std::string_view ssid, std::string_view password,
                                                           std::uint8_t channel, wifi::Country country) noexcept {
  if (!is_network(ssid, password) || channel == 0u || channel > kLastChannel || !is_country(country)) {
    return std::unexpected(wifi::Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  if (access_point_runs()) {
    return std::unexpected(wifi::Error::Busy);
  }
  cyw43_wifi_ap_set_ssid(&cyw43_state, ssid.size(), bytes_of(ssid));
  cyw43_wifi_ap_set_password(&cyw43_state, password.size(), bytes_of(password));
  cyw43_wifi_ap_set_auth(&cyw43_state, password.empty() ? CYW43_AUTH_OPEN : CYW43_AUTH_WPA2_AES_PSK);
  cyw43_wifi_ap_set_channel(&cyw43_state, channel);
  cyw43_wifi_set_up(&cyw43_state, CYW43_ITF_AP, true, driver_country(country));
  std::ranges::fill(cyw43_state.ap_key, std::uint8_t{0u});
  if (!access_point_runs()) {
    return std::unexpected(wifi::Error::NoResponse);
  }
  if (!access_point_is_right(password.empty())) {
    stop_access_point();
    return std::unexpected(wifi::Error::NoResponse);
  }
  return {};
}

void Cyw43::stop_access_point() noexcept {
  if (access_point_runs()) {
    cyw43_wifi_set_up(&cyw43_state, CYW43_ITF_AP, false, 0u);
    forget_access_point_protection();
  }
}

bool Cyw43::access_point_runs() noexcept { return g_started && (cyw43_state.itf_state & (1u << CYW43_ITF_AP)) != 0u; }

std::expected<std::size_t, wifi::Error> Cyw43::access_point_clients() noexcept {
  if (!access_point_runs()) {
    return std::unexpected(wifi::Error::NotStarted);
  }
  // Not by the driver's function, which asks for the most that can join first, and reports a failure as nobody.
  constexpr auto kGetDevices = std::uint32_t{159u << 1u};  // WLC_GET_ASSOCLIST
  constexpr auto kMost = std::uint32_t{8u};
  auto buffer = std::array<std::uint8_t, 4u + 6u * kMost>{kMost};
  if (const auto result = cyw43_ioctl(&cyw43_state, kGetDevices, buffer.size(), buffer.data(), CYW43_ITF_AP);
      result != 0) {
    return std::unexpected(to_error(result));
  }
  auto count = std::uint32_t{0u};
  std::memcpy(&count, buffer.data(), sizeof(count));
  count = std::min(count, kMost);
  // The chip's refusal is not reported either. Then this is the question again: eight devices without addresses.
  for (auto i = std::uint32_t{0u}; i < count; ++i) {
    const auto address = std::span{buffer}.subspan(4u + 6u * i, 6u);
    if (std::ranges::all_of(address, [](std::uint8_t byte) {
          return byte == 0u;
        })) {
      return std::unexpected(wifi::Error::NoResponse);
    }
  }
  return count;
}

std::array<std::uint8_t, 6> Cyw43::mac_address() noexcept {
  auto mac = std::array<std::uint8_t, 6>{};
  if (g_started) {  // the driver keeps it after stop()
    std::memcpy(mac.data(), cyw43_state.mac, mac.size());
  }
  return mac;
}

#if CYW43_ENABLE_BLUETOOTH
std::expected<void, wifi::Error> Bluetooth::start() noexcept {
  const auto was_running = Cyw43::started();
  if (const auto started = Cyw43::start(); !started) {
    return started;
  }
  if (const auto result = cyw43_bluetooth_hci_init(); result != 0) {
    if (!was_running) {
      Cyw43::stop();  // so that the next try starts from a chip that is off
    }
    return std::unexpected(to_error(result));
  }
  return {};
}

std::expected<void, ble::HciError> Bluetooth::send(ble::HciPacket type, std::span<const std::uint8_t> packet) noexcept {
  if (!g_started || !cyw43_state.bt_loaded) {
    return std::unexpected(ble::HciError::Failed);
  }
  auto buffer = std::array<std::uint8_t, BtRings::kHeaderSize + Bluetooth::kMaxSendLength>{};
  if (packet.size() > buffer.size() - BtRings::kHeaderSize) {
    return std::unexpected(ble::HciError::TooLong);
  }
  buffer[3] = static_cast<std::uint8_t>(type);
  std::ranges::copy(packet, buffer.begin() + BtRings::kHeaderSize);
  const auto result = cyw43_bluetooth_hci_write(buffer.data(), BtRings::kHeaderSize + packet.size());
  if (result != 0) {
    return std::unexpected(to_hci_error(result));
  }
  return {};
}

// Through the driver, which wakes the chip's bus first.
std::expected<ble::HciReceived, ble::HciError> Bluetooth::receive(std::span<std::uint8_t> buffer) noexcept {
  if (!g_started || !cyw43_state.bt_loaded) {
    return std::unexpected(ble::HciError::Failed);
  }
  // The longest ACL packet the chip sends, and the driver's header. Static, to spare the stack.
  static auto packet = std::array<std::uint8_t, BtRings::kHeaderSize + 1028u>{};
  auto size = std::uint32_t{0u};
  if (const auto result = cyw43_bluetooth_hci_read(packet.data(), packet.size(), &size); result != 0) {
    return std::unexpected(to_hci_error(result));
  }
  if (size <= BtRings::kHeaderSize) {
    return ble::HciReceived{};
  }
  const auto length = size - BtRings::kHeaderSize;
  if (length > buffer.size()) {
    return std::unexpected(ble::HciError::TooLong);
  }
  std::copy_n(packet.begin() + BtRings::kHeaderSize, length, buffer.begin());
  return ble::HciReceived{static_cast<ble::HciPacket>(packet[3]), length};
}

ble::Address Bluetooth::address() noexcept {
  auto address = Cyw43::mac_address();
  ++address[5];
  return address;
}
#endif

}  // namespace cyw43
