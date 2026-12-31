// rp2040::ble::Central on BTstack's GAP and GATT client; Stack.cpp has its port.

#include "rp2040/ble/Central.hpp"

#include <algorithm>
#include <array>

#include "Stack.hpp"

extern "C" {
#include "ad_parser.h"
#include "ble/att_db_util.h"
#include "ble/att_server.h"
#include "ble/gatt_client.h"
#include "ble/sm.h"
#include "bluetooth_data_types.h"
#include "bluetooth_gatt.h"
#include "btstack_event.h"
#include "gap.h"
#include "hci.h"
}

namespace rp2040::ble {
namespace {

using State = Central::State;

constexpr auto kConnectTimeoutMs = std::uint32_t{10'000u};

enum class Request : std::uint8_t { None, Services, Characteristics, Read, Write, Subscribe };

State g_state = State::Off;
Pairing g_pairing = Pairing::Refused;
Central::ValueHandler g_on_value = nullptr;
bool g_initialised = false;

std::array<Central::Device, Central::kMaxDevices> g_devices{};
std::size_t g_device_count = 0u;

hci_con_handle_t g_connection = HCI_CON_HANDLE_INVALID;
std::array<gatt_client_service_t, Central::kMaxServices> g_services{};
std::size_t g_service_count = 0u;
std::size_t g_service = 0u;  // whose characteristics are being asked for
std::array<Central::Characteristic, Central::kMaxCharacteristics> g_characteristics{};
std::array<gatt_client_characteristic_t, Central::kMaxCharacteristics> g_handles{};
std::size_t g_characteristic_count = 0u;
bool g_truncated = false;

Request g_request = Request::None;
std::size_t g_target = 0u;  // the characteristic of the last read
std::uint8_t g_error = 0u;
std::array<std::uint8_t, Central::kMaxWriteLength> g_written{};  // BTstack keeps the pointer
gatt_client_notification_t g_notifications{};
bool g_listening = false;

bool g_pairing_running = false;
bool g_passkey_wanted = false;
btstack_timer_source_t g_connect_timer{};
btstack_packet_callback_registration_t g_hci_events{};
btstack_packet_callback_registration_t g_sm_events{};

void on_gatt(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t);

void forget_connection() noexcept {
  if (g_listening) {
    gatt_client_stop_listening_for_characteristic_value_updates(&g_notifications);
    g_listening = false;
  }
  g_connection = HCI_CON_HANDLE_INVALID;
  g_service_count = 0u;
  g_characteristic_count = 0u;
  g_truncated = false;
  g_request = Request::None;
  g_pairing_running = false;
  g_passkey_wanted = false;
}

// Ends the connection; the state follows when the controller says that it has ended.
void give_up() noexcept { static_cast<void>(gap_disconnect(g_connection)); }

// The next service's characteristics, or done.
void discover_next() noexcept {
  if (g_service < g_service_count) {
    g_request = Request::Characteristics;
    if (gatt_client_discover_characteristics_for_service(on_gatt, g_connection, &g_services[g_service]) !=
        ERROR_CODE_SUCCESS) {
      give_up();
    }
    return;
  }
  g_request = Request::None;
  g_state = State::Connected;
  // Every notification of this connection, whichever characteristic it is from.
  gatt_client_listen_for_characteristic_value_updates(&g_notifications, on_gatt, g_connection, nullptr);
  g_listening = true;
}

void deliver(std::uint16_t handle, const std::uint8_t* value, std::uint16_t length) noexcept {
  for (auto i = std::size_t{0u}; i < g_characteristic_count; ++i) {
    if (g_handles[i].value_handle == handle) {
      if (g_on_value != nullptr) {
        g_on_value(i, {value, length});
      }
      return;
    }
  }
}

void on_complete(std::uint8_t status) noexcept {
  const auto done = g_request;
  g_request = Request::None;
  const auto discovering = done == Request::Services || done == Request::Characteristics;
  if (!discovering) {
    g_error = status;
  }
  // After a request that nobody answered, ATT allows no other on this connection.
  if (status == ATT_ERROR_TIMEOUT || (discovering && status != ATT_ERROR_SUCCESS)) {
    give_up();
  } else if (discovering) {
    g_service = done == Request::Services ? 0u : g_service + 1u;
    discover_next();
  }
}

void on_gatt(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type != HCI_EVENT_PACKET || stack::failed() || g_connection == HCI_CON_HANDLE_INVALID) {
    return;
  }
  switch (hci_event_packet_get_type(packet)) {
    case GATT_EVENT_SERVICE_QUERY_RESULT:
      if (g_service_count < g_services.size()) {
        gatt_event_service_query_result_get_service(packet, &g_services[g_service_count++]);
      } else {
        g_truncated = true;
      }
      break;
    case GATT_EVENT_CHARACTERISTIC_QUERY_RESULT:
      if (g_characteristic_count < g_characteristics.size()) {
        auto& handle = g_handles[g_characteristic_count];
        gatt_event_characteristic_query_result_get_characteristic(packet, &handle);
        auto& found = g_characteristics[g_characteristic_count++];
        found.service = g_services[g_service].uuid16;
        found.uuid = handle.uuid16;
        std::ranges::copy(handle.uuid128, found.uuid128.begin());
        found.read = (handle.properties & ATT_PROPERTY_READ) != 0u;
        found.write = (handle.properties & (ATT_PROPERTY_WRITE | ATT_PROPERTY_WRITE_WITHOUT_RESPONSE)) != 0u;
        found.notify = (handle.properties & (ATT_PROPERTY_NOTIFY | ATT_PROPERTY_INDICATE)) != 0u;
      } else {
        g_truncated = true;
      }
      break;
    case GATT_EVENT_CHARACTERISTIC_VALUE_QUERY_RESULT:
      if (g_on_value != nullptr) {
        g_on_value(g_target, {gatt_event_characteristic_value_query_result_get_value(packet),
                              gatt_event_characteristic_value_query_result_get_value_length(packet)});
      }
      break;
    case GATT_EVENT_NOTIFICATION:
      deliver(gatt_event_notification_get_value_handle(packet), gatt_event_notification_get_value(packet),
              gatt_event_notification_get_value_length(packet));
      break;
    case GATT_EVENT_INDICATION:
      deliver(gatt_event_indication_get_value_handle(packet), gatt_event_indication_get_value(packet),
              gatt_event_indication_get_value_length(packet));
      break;
    case GATT_EVENT_QUERY_COMPLETE:
      on_complete(gatt_event_query_complete_get_att_status(packet));
      break;
    default:
      break;
  }
}

void on_advertisement(const std::uint8_t* packet) noexcept {
  auto address = std::array<std::uint8_t, 6>{};
  gap_event_advertising_report_get_address(packet, address.data());
  const auto random = gap_event_advertising_report_get_address_type(packet) != 0u;
  auto* device = static_cast<Central::Device*>(nullptr);
  for (auto& known : std::span{g_devices}.first(g_device_count)) {
    if (known.address == address && known.random_address == random) {
      device = &known;
    }
  }
  if (device == nullptr) {
    if (g_device_count == g_devices.size()) {
      return;
    }
    device = &g_devices[g_device_count++];
    *device = {};
    device->address = address;
    device->random_address = random;
  }
  device->rssi = gap_event_advertising_report_get_rssi(packet);

  // The advertisement and the answer to the scan each add what they have.
  auto context = ad_context_t{};
  for (ad_iterator_init(&context, gap_event_advertising_report_get_data_length(packet),
                        gap_event_advertising_report_get_data(packet));
       ad_iterator_has_more(&context); ad_iterator_next(&context)) {
    const auto kind = ad_iterator_get_data_type(&context);
    const auto data = std::span{ad_iterator_get_data(&context), ad_iterator_get_data_len(&context)};
    if (kind == BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME ||
        (kind == BLUETOOTH_DATA_TYPE_SHORTENED_LOCAL_NAME && device->name_length == 0u)) {
      const auto length = std::min(data.size(), device->name_chars.size());
      std::copy_n(data.begin(), length, device->name_chars.begin());
      device->name_length = static_cast<std::uint8_t>(length);
    } else if (kind == BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS ||
               kind == BLUETOOTH_DATA_TYPE_INCOMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS) {
      for (auto i = std::size_t{0u}; i + 1u < data.size(); i += 2u) {
        const auto service = static_cast<std::uint16_t>(data[i] | (data[i + 1u] << 8u));
        if (!device->offers(service) && device->service_count < device->services.size()) {
          device->services[device->service_count++] = service;
        }
      }
    }
  }
}

void on_connect_timeout(btstack_timer_source_t*) {
  if (g_state == State::Connecting) {
    static_cast<void>(gap_connect_cancel());
  }
}

void on_event(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type != HCI_EVENT_PACKET || stack::failed()) {
    return;
  }
  switch (hci_event_packet_get_type(packet)) {
    case BTSTACK_EVENT_STATE:
      if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
        g_state = State::Idle;
      }
      break;
    case GAP_EVENT_ADVERTISING_REPORT:
      if (g_state == State::Scanning) {
        on_advertisement(packet);
      }
      break;
    case HCI_EVENT_LE_META:
      if (hci_event_le_meta_get_subevent_code(packet) != HCI_SUBEVENT_LE_CONNECTION_COMPLETE ||
          g_state != State::Connecting) {
        break;
      }
      btstack_run_loop_remove_timer(&g_connect_timer);
      if (hci_subevent_le_connection_complete_get_status(packet) != ERROR_CODE_SUCCESS) {
        g_state = State::Idle;  // cancelled, or refused
        break;
      }
      g_connection = hci_subevent_le_connection_complete_get_connection_handle(packet);
      g_state = State::Discovering;
      g_request = Request::Services;
      if (gatt_client_discover_primary_services(on_gatt, g_connection) != ERROR_CODE_SUCCESS) {
        give_up();
      }
      break;
    case HCI_EVENT_DISCONNECTION_COMPLETE:
      if (hci_event_disconnection_complete_get_connection_handle(packet) == g_connection) {
        forget_connection();
        g_state = State::Idle;
      }
      break;
    case SM_EVENT_JUST_WORKS_REQUEST:
      if (g_pairing == Pairing::JustWorks && g_pairing_running) {
        sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
      } else {
        sm_bonding_decline(sm_event_just_works_request_get_handle(packet));
      }
      break;
    case SM_EVENT_PASSKEY_INPUT_NUMBER:
      g_passkey_wanted = true;
      break;
    case SM_EVENT_PAIRING_COMPLETE:
      if (sm_event_pairing_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
        stack::tidy_bonds(sm_event_pairing_complete_get_handle(packet));
      }
      if (sm_event_pairing_complete_get_status(packet) == ERROR_CODE_CONNECTION_TIMEOUT) {
        give_up();  // the security manager takes nothing more on this connection
      }
      [[fallthrough]];
    case SM_EVENT_REENCRYPTION_COMPLETE:
      g_pairing_running = false;
      g_passkey_wanted = false;
      break;
    default:
      break;
  }
}

[[nodiscard]] bool may_request(std::size_t n) noexcept {
  return !stack::failed() && g_state == State::Connected && g_request == Request::None && n < g_characteristic_count;
}

[[nodiscard]] bool asked(Request request, std::uint8_t status) noexcept {
  if (status != ERROR_CODE_SUCCESS) {
    return false;
  }
  g_request = request;
  g_error = 0u;
  return true;
}

}  // namespace

bool Central::Device::offers(std::uint16_t service) const noexcept {
  const auto listed = std::span{services}.first(service_count);
  return std::ranges::find(listed, service) != listed.end();
}

std::expected<void, wifi::Cyw43Error> Central::init(std::string_view name) noexcept {
  if (stack::initialised() || name.empty() || name.size() > kMaxNameLength) {
    return std::unexpected(wifi::Cyw43Error::InvalidArg);
  }
  if (const auto set_up = stack::init(); !set_up) {
    return set_up;
  }
  g_initialised = true;
  gatt_client_init();

  // A small server too: the other side may ask what connected to it, and waits for an answer.
  att_db_util_init();
  static_cast<void>(att_db_util_add_service_uuid16(ORG_BLUETOOTH_SERVICE_GENERIC_ACCESS));
  static auto device_name = std::array<std::uint8_t, kMaxNameLength>{};
  std::ranges::copy(name, device_name.begin());
  static_cast<void>(att_db_util_add_characteristic_uuid16(ORG_BLUETOOTH_CHARACTERISTIC_GAP_DEVICE_NAME,
                                                          ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
                                                          device_name.data(), static_cast<std::uint16_t>(name.size())));
  return {};
}

void Central::on_value(ValueHandler handler) noexcept { g_on_value = handler; }

bool Central::allow_pairing(Pairing pairing) noexcept {
  if (!g_initialised || stack::started()) {
    return false;
  }
  g_pairing = pairing;
  stack::set_pairing(pairing, false);
  return true;
}

bool Central::start() noexcept {
  if (!g_initialised || stack::started()) {
    return false;
  }
  g_state = State::Starting;
  att_server_init(att_db_util_get_address(), nullptr, nullptr);
  g_hci_events.callback = on_event;
  hci_add_event_handler(&g_hci_events);
  g_sm_events.callback = on_event;
  sm_add_event_handler(&g_sm_events);
  stack::start();
  return true;
}

void Central::poll(std::uint32_t now_ms) noexcept { stack::poll(now_ms); }

Central::State Central::state() noexcept { return g_state != State::Off && stack::failed() ? State::Failed : g_state; }

bool Central::scan() noexcept {
  if (state() != State::Idle) {
    return false;
  }
  g_device_count = 0u;
  // Active, to get names; listens half of the time, which leaves Wi-Fi some.
  gap_set_scan_parameters(1u, 96u, 48u);
  gap_start_scan();
  g_state = State::Scanning;
  return true;
}

void Central::stop_scan() noexcept {
  if (state() == State::Scanning) {
    gap_stop_scan();
    g_state = State::Idle;
  }
}

std::span<const Central::Device> Central::devices() noexcept { return std::span{g_devices}.first(g_device_count); }

bool Central::connect(const Device& device) noexcept {
  stop_scan();
  if (state() != State::Idle) {
    return false;
  }
  bd_addr_t address;
  std::ranges::copy(device.address, address);
  if (gap_connect(address, device.random_address ? BD_ADDR_TYPE_LE_RANDOM : BD_ADDR_TYPE_LE_PUBLIC) !=
      ERROR_CODE_SUCCESS) {
    return false;
  }
  g_state = State::Connecting;
  btstack_run_loop_set_timer_handler(&g_connect_timer, on_connect_timeout);
  btstack_run_loop_set_timer(&g_connect_timer, kConnectTimeoutMs);
  btstack_run_loop_add_timer(&g_connect_timer);
  return true;
}

void Central::disconnect() noexcept {
  if (stack::failed()) {
    return;
  }
  if (g_state == State::Connecting) {
    static_cast<void>(gap_connect_cancel());
  } else if (g_connection != HCI_CON_HANDLE_INVALID) {
    static_cast<void>(gap_disconnect(g_connection));
  }
}

std::span<const Central::Characteristic> Central::characteristics() noexcept {
  const auto complete = state() == State::Connected;
  return std::span{g_characteristics}.first(complete ? g_characteristic_count : 0u);
}

bool Central::truncated() noexcept { return state() == State::Connected && g_truncated; }

bool Central::read(std::size_t n) noexcept {
  if (!may_request(n) || !g_characteristics[n].read) {
    return false;
  }
  g_target = n;
  return asked(Request::Read, gatt_client_read_value_of_characteristic(on_gatt, g_connection, &g_handles[n]));
}

bool Central::write(std::size_t n, std::span<const std::uint8_t> value) noexcept {
  if (!may_request(n) || !g_characteristics[n].write || value.size() > g_written.size()) {
    return false;
  }
  std::ranges::copy(value, g_written.begin());
  const auto length = static_cast<std::uint16_t>(value.size());
  const auto handle = g_handles[n].value_handle;
  if ((g_handles[n].properties & ATT_PROPERTY_WRITE) != 0u) {
    return asked(Request::Write,
                 gatt_client_write_value_of_characteristic(on_gatt, g_connection, handle, length, g_written.data()));
  }
  // Without an answer there is nothing to wait for.
  g_error = 0u;
  return gatt_client_write_value_of_characteristic_without_response(g_connection, handle, length, g_written.data()) ==
         ERROR_CODE_SUCCESS;
}

bool Central::subscribe(std::size_t n) noexcept {
  if (!may_request(n) || !g_characteristics[n].notify) {
    return false;
  }
  const auto what = (g_handles[n].properties & ATT_PROPERTY_NOTIFY) != 0u
                        ? GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION
                        : GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_INDICATION;
  return asked(Request::Subscribe,
               gatt_client_write_client_characteristic_configuration(on_gatt, g_connection, &g_handles[n], what));
}

bool Central::busy() noexcept { return !stack::failed() && g_request != Request::None; }
std::uint8_t Central::error() noexcept { return g_error; }

bool Central::pair() noexcept {
  if (stack::failed() || g_pairing == Pairing::Refused || g_connection == HCI_CON_HANDLE_INVALID || g_pairing_running ||
      encrypted()) {
    return false;
  }
  g_pairing_running = true;
  sm_request_pairing(g_connection);
  return true;
}

bool Central::pairing() noexcept { return !stack::failed() && g_pairing_running; }
bool Central::passkey_wanted() noexcept { return !stack::failed() && g_passkey_wanted; }

bool Central::enter_passkey(std::uint32_t passkey) noexcept {
  if (!passkey_wanted() || passkey > 999'999u) {
    return false;
  }
  g_passkey_wanted = false;
  sm_passkey_input(g_connection, passkey);
  return true;
}

bool Central::encrypted() noexcept {
  return !stack::failed() && g_connection != HCI_CON_HANDLE_INVALID && gap_encryption_key_size(g_connection) != 0;
}

}  // namespace rp2040::ble
