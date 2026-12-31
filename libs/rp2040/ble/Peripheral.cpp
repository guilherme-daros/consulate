// BTstack's port and rp2040::ble::Peripheral on it. The port is three things: the clock (from poll()), a run loop that
// only runs inside poll(), and the HCI transport over rp2040::wifi::Bluetooth.

#include "rp2040/ble/Peripheral.hpp"

#include <algorithm>
#include <array>

#include "rp2040/wifi/Bluetooth.hpp"

extern "C" {
#include "ble/att_db.h"
#include "ble/att_db_util.h"
#include "ble/att_server.h"
#include "ble/le_device_db.h"
#include "ble/sm.h"
#include "bluetooth_gatt.h"
#include "btstack_event.h"
#include "btstack_memory.h"
#include "btstack_run_loop_base.h"
#include "btstack_tlv.h"
#include "gap.h"
#include "hci.h"
#include "l2cap.h"
}

namespace rp2040::ble {
namespace {

static_assert(HCI_ACL_BUFFER_SIZE <= wifi::Bluetooth::kMaxSendLength, "BTstack must not send more than send() takes");

constexpr auto kStartTimeoutMs = std::uint32_t{5000u};

struct Value {
  std::array<std::uint8_t, Peripheral::kMaxValueLength> bytes{};
  std::uint16_t length{0u};
  std::uint16_t handle{0u};
  Peripheral::Access access{};
  Peripheral::WriteHandler on_write{nullptr};
  bool subscribed{false};
  bool pending{false};  // to be notified

  [[nodiscard]] std::span<const std::uint8_t> view() const noexcept { return {bytes.data(), length}; }
};

std::array<Value, Peripheral::kMaxCharacteristics> g_values{};
std::size_t g_count = 0u;
Peripheral::State g_state = Peripheral::State::Off;
bool g_initialised = false;
bool g_started = false;
bool g_has_service = false;
bool g_has_secure = false;
Peripheral::Pairing g_pairing = Peripheral::Pairing::Refused;
std::optional<std::uint32_t> g_passkey;
btstack_packet_callback_registration_t g_sm_events{};
bool g_powered = false;
std::uint32_t g_powered_at_ms = 0u;
std::uint32_t g_now_ms = 0u;
hci_con_handle_t g_connection = HCI_CON_HANDLE_INVALID;
std::array<std::uint8_t, 31> g_advertisement{};
btstack_context_callback_registration_t g_can_send{};
btstack_packet_callback_registration_t g_hci_events{};

// --- The run loop: BTstack's own lists, run by poll() ---

void loop_set_timer(btstack_timer_source_t* timer, std::uint32_t timeout_ms) { timer->timeout = g_now_ms + timeout_ms; }
void loop_nothing() {}
std::uint32_t loop_time_ms() { return g_now_ms; }

const btstack_run_loop_t kRunLoop = {
    .init = btstack_run_loop_base_init,
    .add_data_source = btstack_run_loop_base_add_data_source,
    .remove_data_source = btstack_run_loop_base_remove_data_source,
    .enable_data_source_callbacks = btstack_run_loop_base_enable_data_source_callbacks,
    .disable_data_source_callbacks = btstack_run_loop_base_disable_data_source_callbacks,
    .set_timer = loop_set_timer,
    .add_timer = btstack_run_loop_base_add_timer,
    .remove_timer = btstack_run_loop_base_remove_timer,
    .execute = loop_nothing,
    .dump_timer = loop_nothing,
    .get_time_ms = loop_time_ms,
    .poll_data_sources_from_irq = loop_nothing,
    .execute_on_main_thread = btstack_run_loop_base_add_callback,
    .trigger_exit = loop_nothing,
};

// --- The HCI transport ---

void (*g_packet_handler)(std::uint8_t type, std::uint8_t* packet, std::uint16_t size) = nullptr;
btstack_data_source_t g_source{};

// BTstack wants room in front of a packet it is given.
constexpr auto kPreBuffer = std::size_t{(HCI_INCOMING_PRE_BUFFER_SIZE + 3u) & ~3u};
alignas(4) std::array<std::uint8_t, kPreBuffer + HCI_INCOMING_PACKET_BUFFER_SIZE> g_incoming{};

void receive(btstack_data_source_t*, btstack_data_source_callback_type_t) {
  const auto room = std::span{g_incoming}.subspan(kPreBuffer);
  // Not without end, if the controller keeps talking.
  for (auto count = 0; count < 8 && g_packet_handler != nullptr && g_state != Peripheral::State::Failed; ++count) {
    const auto received = wifi::Bluetooth::receive(room);
    if (!received) {
      if (received.error() != wifi::Cyw43Error::InvalidArg) {  // a packet too long is dropped, and no more
        g_state = Peripheral::State::Failed;
      }
      return;
    }
    if (received->length == 0u) {
      return;
    }
    g_packet_handler(static_cast<std::uint8_t>(received->type), room.data(),
                     static_cast<std::uint16_t>(received->length));
  }
}

void transport_init(const void*) {}
int transport_open() {
  btstack_run_loop_set_data_source_handler(&g_source, receive);
  btstack_run_loop_enable_data_source_callbacks(&g_source, DATA_SOURCE_CALLBACK_POLL);
  btstack_run_loop_add_data_source(&g_source);
  return 0;
}
int transport_close() {
  btstack_run_loop_remove_data_source(&g_source);
  return 0;
}
void transport_register(void (*handler)(std::uint8_t, std::uint8_t*, std::uint16_t)) { g_packet_handler = handler; }

// Without can_send_packet_now, BTstack takes a packet as sent when this returns.
int transport_send(std::uint8_t type, std::uint8_t* packet, int size) {
  if (g_state == Peripheral::State::Failed) {
    return -1;  // each try could stall
  }
  const auto bytes = std::span<const std::uint8_t>{packet, static_cast<std::size_t>(size)};
  for (auto attempt = 0; attempt < 1000; ++attempt) {
    const auto sent = wifi::Bluetooth::send(static_cast<wifi::HciPacket>(type), bytes);
    if (sent) {
      return 0;
    }
    if (sent.error() != wifi::Cyw43Error::Busy) {
      break;
    }
  }
  g_state = Peripheral::State::Failed;
  return -1;
}

const hci_transport_t kTransport = {
    .name = "CYW43",
    .init = transport_init,
    .open = transport_open,
    .close = transport_close,
    .register_packet_handler = transport_register,
    .can_send_packet_now = nullptr,
    .send_packet = transport_send,
    .set_baudrate = nullptr,
    .reset_link = nullptr,
    .set_sco_config = nullptr,
};

// The vendor command that gives the chip its address.
void set_address_command(bd_addr_t address, std::uint8_t* command) {
  command[0] = 0x01u;
  command[1] = 0xfcu;
  command[2] = 6u;
  reverse_bd_addr(address, command + 3);
}
const btstack_chipset_t kChipset = {
    .name = "CYW43",
    .init = nullptr,
    .next_command = nullptr,
    .set_baudrate_command = nullptr,
    .set_bd_addr_command = set_address_command,
};

// --- Keys and bonds ---

// BTstack derives keys of its own from two root keys, ER and IR. It makes random ones at each start if it has a store
// to ask for them; without one it uses constants that anyone can read in its source, from which a stranger can work out
// a key that encrypts a link without pairing. This store keeps nothing: the bonds do not outlast a reset either.
int no_tag(void*, std::uint32_t, std::uint8_t*, std::uint32_t) { return 0; }
int keep_nothing(void*, std::uint32_t, const std::uint8_t*, std::uint32_t) { return 0; }
void delete_nothing(void*, std::uint32_t) {}
const btstack_tlv_t kNoStore = {.get_tag = no_tag, .store_tag = keep_nothing, .delete_tag = delete_nothing};

std::array<std::uint32_t, MAX_NR_LE_DEVICE_DB_ENTRIES> g_bonded_at{};  // the order in which the bonds were made
std::uint32_t g_bonds_made = 0u;

// After a pairing: at most one bond for an address, and a place free for the next one, as BTstack drops it otherwise.
void tidy_bonds(hci_con_handle_t connection) noexcept {
  const auto latest = sm_le_device_index(connection);
  if (latest < 0) {
    return;
  }
  auto type = int{};
  bd_addr_t address;
  le_device_db_info(latest, &type, address, nullptr);
  g_bonded_at[static_cast<std::size_t>(latest)] = ++g_bonds_made;

  auto oldest = -1;
  for (auto i = 0; i < le_device_db_max_count(); ++i) {
    auto other_type = int{};
    bd_addr_t other;
    le_device_db_info(i, &other_type, other, nullptr);
    if (i == latest || other_type == BD_ADDR_TYPE_UNKNOWN) {
      continue;
    }
    if (other_type == type && std::ranges::equal(other, address)) {
      le_device_db_remove(i);
    } else if (oldest < 0 || g_bonded_at[static_cast<std::size_t>(i)] < g_bonded_at[static_cast<std::size_t>(oldest)]) {
      oldest = i;
    }
  }
  if (le_device_db_count() == le_device_db_max_count() && oldest >= 0) {
    le_device_db_remove(oldest);
  }
}

// --- GATT ---

[[nodiscard]] Value* find(std::uint16_t handle) noexcept {
  for (auto& value : std::span{g_values}.first(g_count)) {
    if (value.handle == handle) {
      return &value;
    }
  }
  return nullptr;
}

// Sends one waiting notification each time the connection has room for one.
void send_pending(void*) {
  if (g_state == Peripheral::State::Failed) {
    return;
  }
  auto more = false;
  auto sent = false;
  for (auto& value : std::span{g_values}.first(g_count)) {
    if (!value.pending) {
      continue;
    }
    if (sent) {
      more = true;
      break;
    }
    value.pending = false;
    sent = true;
    static_cast<void>(att_server_notify(g_connection, value.handle, value.bytes.data(), value.length));
  }
  if (more) {
    static_cast<void>(att_server_request_to_send_notification(&g_can_send, g_connection));
  }
}

std::uint16_t on_read(hci_con_handle_t, std::uint16_t handle, std::uint16_t offset, std::uint8_t* buffer,
                      std::uint16_t size) {
  if (const auto* value = find(handle)) {
    return att_read_callback_handle_blob(value->bytes.data(), value->length, offset, buffer, size);
  }
  // The handle after a value is where the other side subscribes to it.
  if (const auto* value = find(static_cast<std::uint16_t>(handle - 1u))) {
    const auto setting = value->subscribed ? GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION : 0u;
    return att_read_callback_handle_little_endian_16(static_cast<std::uint16_t>(setting), offset, buffer, size);
  }
  return 0u;
}

int on_write(hci_con_handle_t, std::uint16_t handle, std::uint16_t mode, std::uint16_t offset, std::uint8_t* buffer,
             std::uint16_t size) {
  // Long and reliable writes are not offered: no value is longer than one packet. Refused when they are prepared; the
  // other steps of one have nothing to do.
  if (mode != ATT_TRANSACTION_MODE_NONE) {
    return mode == ATT_TRANSACTION_MODE_ACTIVE ? ATT_ERROR_REQUEST_NOT_SUPPORTED : 0;
  }
  if (auto* value = find(handle)) {
    if (offset != 0u) {
      return ATT_ERROR_INVALID_OFFSET;
    }
    if (size > value->bytes.size()) {
      return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    }
    std::copy_n(buffer, size, value->bytes.begin());
    value->length = size;
    if (value->on_write != nullptr) {
      value->on_write(value->view());
    }
    return 0;
  }
  if (auto* value = find(static_cast<std::uint16_t>(handle - 1u)); value != nullptr && value->access.notify) {
    if (size != 2u) {
      return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    }
    const auto setting = little_endian_read_16(buffer, 0);
    if (setting != 0u && setting != GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION) {
      return ATT_ERROR_VALUE_NOT_ALLOWED;  // indications are not offered
    }
    value->subscribed = setting != 0u;
    value->pending = value->pending && value->subscribed;
  }
  return 0;
}

void forget_connection() noexcept {
  g_connection = HCI_CON_HANDLE_INVALID;
  g_passkey.reset();
  for (auto& value : g_values) {
    value.subscribed = false;
    value.pending = false;
  }
}

void on_hardware_error(std::uint8_t) { g_state = Peripheral::State::Failed; }

void on_event(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type != HCI_EVENT_PACKET || g_state == Peripheral::State::Failed) {
    return;
  }
  switch (hci_event_packet_get_type(packet)) {
    case BTSTACK_EVENT_STATE:
      if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
        g_state = Peripheral::State::Advertising;
      }
      break;
    case ATT_EVENT_CONNECTED:
      g_connection = att_event_connected_get_handle(packet);
      g_state = Peripheral::State::Connected;
      break;
    case ATT_EVENT_DISCONNECTED:
      forget_connection();
      g_state = Peripheral::State::Advertising;  // BTstack starts it again by itself
      break;
    case SM_EVENT_JUST_WORKS_REQUEST:
      if (g_pairing == Peripheral::Pairing::JustWorks) {
        sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
      } else {
        sm_bonding_decline(sm_event_just_works_request_get_handle(packet));
      }
      break;
    case SM_EVENT_PASSKEY_DISPLAY_NUMBER:
      g_passkey = sm_event_passkey_display_number_get_passkey(packet);
      break;
    case SM_EVENT_PAIRING_COMPLETE:
      g_passkey.reset();
      if (sm_event_pairing_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
        tidy_bonds(sm_event_pairing_complete_get_handle(packet));
      }
      break;
    default:
      break;
  }
}

}  // namespace

std::expected<void, wifi::Cyw43Error> Peripheral::init(std::string_view name) noexcept {
  if (g_initialised || name.empty() || name.size() > kMaxNameLength) {
    return std::unexpected(wifi::Cyw43Error::InvalidArg);
  }
  if (const auto started = wifi::Bluetooth::start(); !started) {
    return started;
  }
  g_initialised = true;

  btstack_memory_init();
  btstack_run_loop_init(&kRunLoop);
  hci_init(&kTransport, nullptr);
  // The chip's Wi-Fi address plus one, as the pico-sdk has it.
  auto address = wifi::Cyw43::mac_address();
  ++address[5];
  hci_set_chipset(&kChipset);
  hci_set_bd_addr(address.data());
  l2cap_init();
  sm_init();
  // No pairing until allow_pairing(): a request is refused at once.
  sm_set_accepted_stk_generation_methods(0u);
  sm_set_secure_connections_only_mode(true);
  // Only a key from the bond table is answered with, not one rebuilt from what the other side sends.
  sm_allow_ltk_reconstruction_without_le_device_db_entry(0);
  btstack_tlv_set_instance(&kNoStore, nullptr);

  att_db_util_init();
  static_cast<void>(att_db_util_add_service_uuid16(ORG_BLUETOOTH_SERVICE_GENERIC_ACCESS));
  static auto device_name = std::array<std::uint8_t, kMaxNameLength>{};
  std::ranges::copy(name, device_name.begin());
  static_cast<void>(att_db_util_add_characteristic_uuid16(ORG_BLUETOOTH_CHARACTERISTIC_GAP_DEVICE_NAME,
                                                          ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
                                                          device_name.data(), static_cast<std::uint16_t>(name.size())));
  static auto appearance = std::array<std::uint8_t, 2>{};  // unknown
  static_cast<void>(att_db_util_add_characteristic_uuid16(ORG_BLUETOOTH_CHARACTERISTIC_GAP_APPEARANCE,
                                                          ATT_PROPERTY_READ, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
                                                          appearance.data(), appearance.size()));
  return {};
}

bool Peripheral::allow_pairing(Pairing pairing) noexcept {
  if (!g_initialised || g_started || g_has_secure) {
    return false;
  }
  g_pairing = pairing;
  const auto protect = pairing == Pairing::Passkey ? SM_AUTHREQ_MITM_PROTECTION : 0;
  sm_set_io_capabilities(pairing == Pairing::Passkey ? IO_CAPABILITY_DISPLAY_ONLY : IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
  sm_set_authentication_requirements(
      static_cast<std::uint8_t>(SM_AUTHREQ_SECURE_CONNECTION | SM_AUTHREQ_BONDING | protect));
  // A peer that can show and type nothing would pair without the passkey: not accepted then.
  auto methods = std::uint8_t{0u};
  if (pairing == Pairing::Passkey) {
    methods = SM_STK_GENERATION_METHOD_PASSKEY;
  } else if (pairing == Pairing::JustWorks) {
    methods = SM_STK_GENERATION_METHOD_JUST_WORKS;
  }
  sm_set_accepted_stk_generation_methods(methods);
  return true;
}

bool Peripheral::add_service(std::uint16_t uuid) noexcept {
  // A service takes 10 bytes of the database, which BTstack drops without a word if they do not fit.
  if (!g_initialised || g_started || att_db_util_get_size() + 10u > MAX_ATT_DB_SIZE) {
    return false;
  }
  static_cast<void>(att_db_util_add_service_uuid16(uuid));
  g_has_service = true;
  return true;
}

std::optional<Peripheral::Characteristic> Peripheral::add_characteristic(std::uint16_t uuid, Access access,
                                                                         std::span<const std::uint8_t> value,
                                                                         WriteHandler on_write) noexcept {
  // Declaration, value and subscription setting are at most 40 bytes of the database.
  if (!g_has_service || g_started || g_count == g_values.size() || value.size() > kMaxValueLength ||
      (!access.read && !access.write && !access.notify) || (access.secure && g_pairing == Pairing::Refused) ||
      att_db_util_get_size() + 40u > MAX_ATT_DB_SIZE) {
    return std::nullopt;
  }
  auto properties = std::uint16_t{ATT_PROPERTY_DYNAMIC};
  if (access.read) {
    properties |= ATT_PROPERTY_READ;
  }
  if (access.write) {
    properties |= ATT_PROPERTY_WRITE | ATT_PROPERTY_WRITE_WITHOUT_RESPONSE;
  }
  if (access.notify) {
    properties |= ATT_PROPERTY_NOTIFY;
  }
  auto security = std::uint8_t{ATT_SECURITY_NONE};
  if (access.secure) {
    security = g_pairing == Pairing::Passkey ? ATT_SECURITY_AUTHENTICATED_SC : ATT_SECURITY_ENCRYPTED;
  }
  g_has_secure = g_has_secure || access.secure;
  auto& slot = g_values[g_count];
  std::ranges::copy(value, slot.bytes.begin());
  slot.length = static_cast<std::uint16_t>(value.size());
  slot.access = access;
  slot.on_write = on_write;
  slot.handle = att_db_util_add_characteristic_uuid16(uuid, properties, security, security, nullptr, 0u);
  return Characteristic{static_cast<std::uint8_t>(g_count++)};
}

bool Peripheral::start(std::span<const std::uint8_t> advertisement) noexcept {
  if (!g_initialised || g_started || advertisement.size() > g_advertisement.size()) {
    return false;
  }
  g_started = true;
  g_state = State::Starting;

  att_server_init(att_db_util_get_address(), on_read, on_write);
  att_server_register_packet_handler(on_event);
  g_hci_events.callback = on_event;
  hci_add_event_handler(&g_hci_events);
  g_sm_events.callback = on_event;
  sm_add_event_handler(&g_sm_events);
  g_can_send.callback = send_pending;

  // Every 500 ms, connectable, on all three channels.
  bd_addr_t nobody = {};  // an array type, which auto would turn into a pointer to a temporary
  gap_advertisements_set_params(800u, 800u, 0u, 0u, nobody, 0x07u, 0u);
  std::ranges::copy(advertisement, g_advertisement.begin());  // BTstack keeps the pointer
  gap_advertisements_set_data(static_cast<std::uint8_t>(advertisement.size()), g_advertisement.data());
  gap_advertisements_enable(1);
  hci_set_hardware_error_callback(on_hardware_error);
  return true;
}

void Peripheral::poll(std::uint32_t now_ms) noexcept {
  g_now_ms = now_ms;
  if (!g_started || g_state == State::Failed) {
    return;
  }
  // Not in start(): the stack's timers need the clock, which comes with the first call here.
  if (!g_powered) {
    g_powered = true;
    g_powered_at_ms = now_ms;
    static_cast<void>(hci_power_control(HCI_POWER_ON));
  }
  wifi::Cyw43::poll();
  btstack_run_loop_base_poll_data_sources();
  btstack_run_loop_base_execute_callbacks();
  btstack_run_loop_base_process_timers(now_ms);
  if (g_state == State::Starting && now_ms - g_powered_at_ms >= kStartTimeoutMs) {
    g_state = State::Failed;
  }
}

bool Peripheral::set_value(Characteristic characteristic, std::span<const std::uint8_t> value) noexcept {
  if (characteristic.index >= g_count || value.size() > kMaxValueLength) {
    return false;
  }
  auto& slot = g_values[characteristic.index];
  std::ranges::copy(value, slot.bytes.begin());
  slot.length = static_cast<std::uint16_t>(value.size());
  if (subscribed(characteristic) && g_connection != HCI_CON_HANDLE_INVALID) {
    slot.pending = true;
    // An error says that it has been asked for already.
    static_cast<void>(att_server_request_to_send_notification(&g_can_send, g_connection));
  }
  return true;
}

bool Peripheral::subscribed(Characteristic characteristic) noexcept {
  return g_state != State::Failed && characteristic.index < g_count && g_values[characteristic.index].subscribed;
}

Peripheral::State Peripheral::state() noexcept { return g_state; }

std::optional<std::uint32_t> Peripheral::passkey() noexcept {
  return g_state == State::Failed ? std::nullopt : g_passkey;
}

bool Peripheral::encrypted() noexcept {
  return g_state == State::Connected && gap_encryption_key_size(g_connection) != 0;
}

}  // namespace rp2040::ble
