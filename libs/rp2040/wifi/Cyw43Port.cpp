// The RP2040 side of the upstream cyw43-driver: its bus (cyw43_internal.h, cyw43_spi.h) over hal::Gspi, its pins and
// clock (cyw43_configport.h), and rp2040::wifi::Cyw43 on top. Takes the place of the driver's own cyw43_spi.c, which
// expects a full-duplex SPI and does not wait for room in the WLAN FIFO.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Gspi.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/wifi/Cyw43.hpp"
#if CYW43_ENABLE_BLUETOOTH  // rp2040_cyw43_bt
#include "rp2040/wifi/Bluetooth.hpp"
#include "rp2040/wifi/BtBus.hpp"
#endif

extern "C" {
#include "cyw43.h"
#include "cyw43_country.h"
#include "cyw43_internal.h"
#include "cyw43_spi.h"
#if CYW43_ENABLE_BLUETOOTH
#include "cyw43_btbus.h"
#include "cyw43_btfw_43439.h"
#endif
}

namespace {

using rp2040::hal::gspi_command;
using rp2040::hal::gspi_swap16;
using rp2040::wifi::Error;

static_assert(CYW43_NUM_GPIOS == rp2040::wifi::Cyw43::kGpioCount);

// The board says what the chip is wired to, and which blocks of the RP2040 it may have.
using Wiring = rp2040::board::pico_w::Radio;
using Bus = rp2040::hal::Gspi<Wiring::kPio, Wiring::kStateMachine, Wiring::kDataPin, Wiring::kClockPin, Wiring::kCsPin,
                              Wiring::kDmaChannel>;
using PowerPin = rp2040::hal::GpioPin<Wiring::kPowerPin>;
constexpr auto kPioReset = Wiring::kPio == 0u ? rp2040::hal::ResetBlock::Pio0 : rp2040::hal::ResetBlock::Pio1;

struct Port {
  Bus bus{};
  PowerPin power{};
};

// Made on first use, so the pins are not claimed in a program that never starts the chip.
Port& port() noexcept {
  static auto instance = Port{};
  return instance;
}

bool g_started = false;
bool g_joined = false;
bool g_no_answer = false;  // to the last join
std::uint32_t g_scan_started_us = 0u;
rp2040::wifi::Cyw43::FrameReceiver g_receiver = nullptr;

constexpr auto kScanTimeoutUs = std::uint32_t{10'000'000u};

// Runs inside poll() or any request, so it must not make a request itself.
int on_scan_result(void* env, const cyw43_ev_scan_result_t* found) noexcept {
  auto network = rp2040::wifi::Network{};
  network.ssid_length = static_cast<std::uint8_t>(std::min<std::size_t>(found->ssid_len, rp2040::wifi::kMaxSsidLength));
  std::memcpy(network.ssid_chars.data(), found->ssid, network.ssid_length);
  std::memcpy(network.bssid.data(), found->bssid, network.bssid.size());
  network.channel = static_cast<std::uint8_t>(found->channel);
  network.rssi = found->rssi;
  network.security = rp2040::wifi::security_from_flags(found->auth_mode);
  static_cast<rp2040::wifi::ScanResults*>(env)->add(network);
  return 0;
}

constexpr auto kPadWords = std::size_t{CYW43_BACKPLANE_READ_PAD_LEN_BYTES / 4};
constexpr auto kMaxBytes = std::size_t{2047u};  // the size field of a command

// spid_buf must follow the header directly: a transfer runs from one into the other.
static_assert(offsetof(cyw43_int_t, spid_buf) == offsetof(cyw43_int_t, spi_header) + (kPadWords + 1u) * 4u);

[[nodiscard]] constexpr std::size_t words_for(std::size_t bytes) noexcept { return (bytes + 3u) / 4u; }

// The backplane needs time to fetch the data, which the chip fills with padding.
[[nodiscard]] constexpr std::size_t padding_for(std::uint32_t fn) noexcept {
  return fn == BACKPLANE_FUNCTION ? kPadWords : 0u;
}

[[nodiscard]] std::uint32_t read_reg(std::uint32_t fn, std::uint32_t reg, std::uint32_t size) noexcept {
  auto response = std::array<std::uint32_t, kPadWords + 1u>{};
  const auto padding = padding_for(fn);
  port().bus.read(gspi_command({.function = fn, .address = reg, .size = size}),
                  std::span{response}.first(padding + 1u));
  return response[padding];
}

int write_reg(std::uint32_t fn, std::uint32_t reg, std::uint32_t value, std::uint32_t size) noexcept {
  const auto words = std::array{gspi_command({.write = true, .function = fn, .address = reg, .size = size}), value};
  port().bus.write(words);
  return 0;
}

[[nodiscard]] bool wait_for_wlan_fifo() noexcept {
  for (auto attempt = 0; attempt < 1000; ++attempt) {
    if ((read_reg(BUS_FUNCTION, SPI_STATUS_REGISTER, 4u) & STATUS_F2_RX_READY) != 0u) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] constexpr Error to_error(int code) noexcept {
  switch (-code) {
    case CYW43_ETIMEDOUT:
      return Error::Timeout;
    case CYW43_EINVAL:
      return Error::InvalidArg;
    default:
      return Error::NoResponse;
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

using BtRings = rp2040::wifi::BtBus<Backplane>;
static_assert(BtRings::kBlockSize == CYW43_BUS_MAX_BLOCK_SIZE);

Backplane g_backplane;
BtRings g_bt{g_backplane};

[[nodiscard]] constexpr int to_cyw43(rp2040::wifi::BtBusError error) noexcept {
  switch (error) {
    case rp2040::wifi::BtBusError::Timeout:
      return -CYW43_ETIMEDOUT;
    case rp2040::wifi::BtBusError::TooLong:
      return -CYW43_EINVAL;
    case rp2040::wifi::BtBusError::QueueFull:
      return -CYW43_EPERM;
    default:
      return -CYW43_EIO;
  }
}

// What cyw43_btbus_write() and cyw43_btbus_read() below have returned, through the driver.
[[nodiscard]] constexpr rp2040::ble::HciError to_hci_error(int code) noexcept {
  switch (-code) {
    case CYW43_EPERM:
      return rp2040::ble::HciError::Busy;
    case CYW43_EINVAL:
      return rp2040::ble::HciError::TooLong;
    default:
      return rp2040::ble::HciError::Failed;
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

// --- Bus: cyw43_spi.h ---

int cyw43_spi_init(cyw43_int_t* self) {
  self->bus_data = &port();
  return port().bus.init().has_value() ? 0 : -CYW43_EIO;
}

void cyw43_spi_deinit(cyw43_int_t* self) { self->bus_data = nullptr; }

void cyw43_spi_gpio_setup(void) { port().bus.hold_data_low(); }

void cyw43_spi_reset(void) {
  port().power.set_low();
  cyw43_delay_ms(20);
  port().power.set_high();
  cyw43_delay_ms(250);
  port().bus.release_data();
}

std::uint32_t read_reg_u32_swap(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) {
  auto response = std::array<std::uint32_t, 1>{};
  port().bus.read(gspi_swap16(gspi_command({.function = fn, .address = reg, .size = 4u})), response);
  return gspi_swap16(response[0]);
}

int write_reg_u32_swap(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint32_t val) {
  const auto words = std::array{gspi_swap16(gspi_command({.write = true, .function = fn, .address = reg, .size = 4u})),
                                gspi_swap16(val)};
  port().bus.write(words);
  return 0;
}

// --- Bus: cyw43_internal.h ---

int cyw43_read_reg_u8(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) {
  return static_cast<int>(read_reg(fn, reg, 1u) & 0xffu);
}
int cyw43_read_reg_u16(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) {
  return static_cast<int>(read_reg(fn, reg, 2u) & 0xffffu);
}
std::uint32_t cyw43_read_reg_u32(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) { return read_reg(fn, reg, 4u); }

int cyw43_write_reg_u8(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint32_t val) {
  return write_reg(fn, reg, val, 1u);
}
int cyw43_write_reg_u16(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint16_t val) {
  return write_reg(fn, reg, val, 2u);
}
int cyw43_write_reg_u32(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint32_t val) {
  return write_reg(fn, reg, val, 4u);
}

int cyw43_read_bytes(cyw43_int_t* self, std::uint32_t fn, std::uint32_t addr, std::size_t len, std::uint8_t* buf) {
  if (len == 0u || len > kMaxBytes) {
    return -CYW43_EINVAL;
  }
  // The padding goes into the header, so the data always starts at spid_buf.
  const auto padding = padding_for(fn);
  auto* first = &self->spi_header[0] + (kPadWords + 1u - padding);
  port().bus.read(gspi_command({.function = fn, .address = addr, .size = static_cast<std::uint32_t>(len)}),
                  std::span{first, padding + words_for(len)});
  if (buf != self->spid_buf) {
    std::memmove(buf, self->spid_buf, len);
  }
  return 0;
}

int cyw43_write_bytes(cyw43_int_t* self, std::uint32_t fn, std::uint32_t addr, std::size_t len,
                      const std::uint8_t* src) {
  if (len == 0u || len > kMaxBytes) {
    return -CYW43_EINVAL;
  }
  if (fn == WLAN_FUNCTION && !wait_for_wlan_fifo()) {
    return -CYW43_EIO;
  }
  if (src != self->spid_buf) {
    std::memmove(self->spid_buf, src, len);
  }
  auto* command = &self->spi_header[0] + kPadWords;  // the word before spid_buf
  *command = gspi_command({.write = true, .function = fn, .address = addr, .size = static_cast<std::uint32_t>(len)});
  port().bus.write(std::span<const std::uint32_t>{command, 1u + words_for(len)});
  return 0;
}

// --- Host: cyw43_configport.h ---

void cyw43_hal_pin_config(cyw43_hal_pin_obj_t pin, std::uint32_t, std::uint32_t, std::uint32_t) {
  if (pin == CYW43_PIN_WL_REG_ON) {
    port().power.init_output(false);
  } else {
    port().bus.release_data();
  }
}

int cyw43_hal_pin_read(cyw43_hal_pin_obj_t) { return port().bus.irq_line() ? 1 : 0; }
void cyw43_hal_pin_low(cyw43_hal_pin_obj_t) { port().power.set_low(); }
void cyw43_hal_pin_high(cyw43_hal_pin_obj_t) { port().power.set_high(); }

std::uint32_t cyw43_hal_ticks_us(void) { return rp2040::hal::Timer{}.now_us_32(); }
std::uint32_t cyw43_hal_ticks_ms(void) { return static_cast<std::uint32_t>(rp2040::hal::Timer{}.now_us() / 1000u); }
void cyw43_delay_us(std::uint32_t us) { rp2040::hal::Timer{}.busy_wait_us(us); }
void cyw43_delay_ms(std::uint32_t ms) { rp2040::hal::Timer{}.busy_wait_us(std::uint64_t{ms} * 1000u); }

void cyw43_hal_get_mac(int, std::uint8_t buf[6]) { std::memcpy(buf, cyw43_state.mac, 6u); }

// For a chip without an address of its own: a locally administered one from the board's flash ID.
void cyw43_hal_generate_laa_mac(int, std::uint8_t buf[6]) {
  const auto id = rp2040::hal::Flash{}.read_unique_id().value_or(rp2040::hal::FlashUniqueId{});
  std::memcpy(buf, id.data() + 2u, 6u);
  buf[0] = static_cast<std::uint8_t>((buf[0] & ~0x01u) | 0x02u);
}

// Nothing runs in the background: the work waits for Cyw43::poll().
void cyw43_schedule_internal_poll_dispatch(void (*)(void)) {}

// --- The driver's events on their way to it (--wrap in cmake/backend_baremetal.cmake), as it does not keep this one
// ---

void __real_cyw43_cb_process_async_event(void* cb_data, const cyw43_async_event_t* event);

void __wrap_cyw43_cb_process_async_event(void* cb_data, const cyw43_async_event_t* event) {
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
  if (itf == CYW43_ITF_STA && g_receiver != nullptr) {
    g_receiver({buf, len});
  }
}

}  // extern "C"

namespace rp2040::wifi {

std::expected<void, Error> Cyw43::start() noexcept {
  if (g_started) {
    return {};
  }
  hal::Resets{}.unreset_block_blocking<kPioReset, hal::ResetBlock::Dma>();
  cyw43_init(&cyw43_state);
  // The driver powers the chip up on the first request, so make one that changes nothing.
  auto level = false;
  if (const auto result = cyw43_gpio_get(&cyw43_state, 0, &level); result != 0) {
    cyw43_deinit(&cyw43_state);
    port().power.set_low();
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
  port().power.set_low();
}

std::expected<void, Error> Cyw43::write_gpio(unsigned gpio, bool high) noexcept {
  if (gpio >= kGpioCount) {
    return std::unexpected(Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(Error::NotStarted);
  }
  if (const auto result = cyw43_gpio_set(&cyw43_state, static_cast<int>(gpio), high); result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

std::expected<bool, Error> Cyw43::read_gpio(unsigned gpio) noexcept {
  if (gpio >= kGpioCount) {
    return std::unexpected(Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(Error::NotStarted);
  }
  auto level = false;
  if (const auto result = cyw43_gpio_get(&cyw43_state, static_cast<int>(gpio), &level); result != 0) {
    return std::unexpected(to_error(result));
  }
  return level;
}

void Cyw43::poll() noexcept {
  if (g_started && cyw43_poll != nullptr) {
    cyw43_poll();
  }
}

std::expected<void, Error> Cyw43::enable_station(Country country) noexcept {
  const auto is_capital = [](char ch) { return ch >= 'A' && ch <= 'Z'; };
  if (!is_capital(country.first) || !is_capital(country.second)) {
    return std::unexpected(Error::InvalidArg);
  }
  if (!g_started) {
    return std::unexpected(Error::NotStarted);
  }
  cyw43_wifi_set_up(&cyw43_state, CYW43_ITF_STA, true,
                    static_cast<std::uint32_t>(CYW43_COUNTRY(country.first, country.second, 0)));
  if ((cyw43_state.itf_state & (1u << CYW43_ITF_STA)) == 0u) {
    return std::unexpected(Error::NoResponse);
  }
  return {};
}

std::expected<void, Error> Cyw43::start_scan(ScanResults& results) noexcept {
  if (!g_started || cyw43_state.itf_state == 0u) {
    return std::unexpected(Error::NotStarted);
  }
  if (cyw43_wifi_scan_active(&cyw43_state)) {
    return std::unexpected(Error::Busy);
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

std::expected<bool, Error> Cyw43::scan_finished() noexcept {
  if (!cyw43_wifi_scan_active(&cyw43_state)) {
    return true;
  }
  if (cyw43_hal_ticks_us() - g_scan_started_us < kScanTimeoutUs) {
    return false;
  }
  cyw43_state.wifi_scan_state = 0u;  // late results are ignored, so the list may go
  return std::unexpected(Error::Timeout);
}

std::expected<void, Error> Cyw43::join(std::string_view ssid, std::string_view password) noexcept {
  if (ssid.empty() || ssid.size() > kMaxSsidLength ||
      (!password.empty() && (password.size() < kMinPasswordLength || password.size() > kMaxPasswordLength))) {
    return std::unexpected(Error::InvalidArg);
  }
  if (!g_started || (cyw43_state.itf_state & (1u << CYW43_ITF_STA)) == 0u) {
    return std::unexpected(Error::NotStarted);
  }
  g_joined = false;
  g_no_answer = false;
  const auto bytes = [](std::string_view text) { return reinterpret_cast<const std::uint8_t*>(text.data()); };
  if (const auto result =
          cyw43_wifi_join(&cyw43_state, ssid.size(), bytes(ssid), password.size(), bytes(password),
                          password.empty() ? CYW43_AUTH_OPEN : CYW43_AUTH_WPA2_MIXED_PSK, nullptr, CYW43_CHANNEL_NONE);
      result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

std::expected<void, Error> Cyw43::set_power_save(bool enabled) noexcept {
  if (!g_started) {
    return std::unexpected(Error::NotStarted);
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

JoinStatus Cyw43::join_status() noexcept {
  if (g_joined) {
    return JoinStatus::Joined;
  }
  switch (cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA)) {
    case CYW43_LINK_JOIN:
      return JoinStatus::Joining;
    case CYW43_LINK_NONET:
      return JoinStatus::NetworkNotFound;
    case CYW43_LINK_BADAUTH:
      return g_no_answer ? JoinStatus::NoAnswer : JoinStatus::WrongPassword;
    case CYW43_LINK_FAIL:
      return g_no_answer ? JoinStatus::NoAnswer : JoinStatus::Failed;
    default:
      return JoinStatus::Idle;
  }
}

void Cyw43::set_receiver(FrameReceiver receiver) noexcept { g_receiver = receiver; }

std::expected<void, Error> Cyw43::send_frame(std::span<const std::uint8_t> frame) noexcept {
  if (!g_started) {
    return std::unexpected(Error::NotStarted);
  }
  if (const auto result = cyw43_send_ethernet(&cyw43_state, CYW43_ITF_STA, frame.size(), frame.data(), false);
      result != 0) {
    return std::unexpected(to_error(result));
  }
  return {};
}

std::array<std::uint8_t, 6> Cyw43::mac_address() noexcept {
  auto mac = std::array<std::uint8_t, 6>{};
  if (g_started) {  // the driver keeps it after stop()
    std::memcpy(mac.data(), cyw43_state.mac, mac.size());
  }
  return mac;
}

#if CYW43_ENABLE_BLUETOOTH
std::expected<void, Error> Bluetooth::start() noexcept {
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

}  // namespace rp2040::wifi
