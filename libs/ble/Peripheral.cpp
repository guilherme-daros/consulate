// ble::Peripheral on BTstack; Stack.cpp has its port.

#include "ble/Peripheral.hpp"

#include <algorithm>
#include <array>
#include <boost/sml.hpp>

#include "Stack.hpp"

extern "C" {
#include "ble/att_db.h"
#include "ble/att_db_util.h"
#include "ble/att_server.h"
#include "ble/le_device_db.h"
#include "ble/sm.h"
#include "bluetooth_gatt.h"
#include "btstack_event.h"
#include "gap.h"
#include "hci.h"
#include "l2cap.h"
}

namespace ble {
namespace {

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
bool g_has_service = false;
bool g_initialised = false;  // by this role
bool g_has_secure = false;
Peripheral::Pairing g_pairing = Peripheral::Pairing::Refused;
std::optional<std::uint32_t> g_passkey;
btstack_packet_callback_registration_t g_sm_events{};
hci_con_handle_t g_connection = HCI_CON_HANDLE_INVALID;
std::array<std::uint8_t, 31> g_advertisement{};
btstack_context_callback_registration_t g_can_send{};
btstack_packet_callback_registration_t g_hci_events{};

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
  if (stack::failed()) {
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

// These two return the ATT error, or 0.
[[nodiscard]] int write_value(Value& value, std::uint16_t offset, std::span<const std::uint8_t> bytes) {
  if (offset != 0u) {
    return ATT_ERROR_INVALID_OFFSET;
  }
  if (bytes.size() > value.bytes.size()) {
    return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
  }
  std::copy_n(bytes.begin(), bytes.size(), value.bytes.begin());
  value.length = static_cast<std::uint16_t>(bytes.size());
  if (value.on_write != nullptr) {
    value.on_write(value.view());
  }
  return 0;
}

[[nodiscard]] int write_subscription(Value& value, std::span<const std::uint8_t> bytes) noexcept {
  if (bytes.size() != 2u) {
    return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
  }
  const auto setting = little_endian_read_16(bytes.data(), 0);
  if (setting != 0u && setting != GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION) {
    return ATT_ERROR_VALUE_NOT_ALLOWED;  // indications are not offered
  }
  value.subscribed = setting != 0u;
  value.pending = value.pending && value.subscribed;
  return 0;
}

int on_write(hci_con_handle_t, std::uint16_t handle, std::uint16_t mode, std::uint16_t offset, std::uint8_t* buffer,
             std::uint16_t size) {
  // Long and reliable writes are not offered: no value is longer than one packet. Refused when they are prepared; the
  // other steps of one have nothing to do.
  if (mode != ATT_TRANSACTION_MODE_NONE) {
    return mode == ATT_TRANSACTION_MODE_ACTIVE ? ATT_ERROR_REQUEST_NOT_SUPPORTED : 0;
  }
  if (auto* value = find(handle)) {
    return write_value(*value, offset, std::span{buffer, size});
  }
  if (auto* value = find(static_cast<std::uint16_t>(handle - 1u)); value != nullptr && value->access.notify) {
    return write_subscription(*value, std::span{buffer, size});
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

// --- The connection ---

// BTstack starts the advertising again by itself when a connection ends. That the controller is lost is not in here: it
// comes from below, at any time and for good, and Peripheral::state() asks for it.
struct PeripheralMachine {
  struct Off {};
  struct Starting {};
  struct Advertising {};
  struct Connected {};

  struct Start {};
  struct Working {};
  struct Opened {
    hci_con_handle_t connection;
  };
  struct Closed {};
  struct PasskeyMade {
    std::uint32_t passkey;
  };
  struct PairingDone {};

  constexpr auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto off = state<Off>;
    constexpr auto starting = state<Starting>;
    constexpr auto advertising = state<Advertising>;
    constexpr auto connected = state<Connected>;

    constexpr auto keep_connection = [](const Opened& ev) noexcept {
      g_connection = ev.connection;
    };
    constexpr auto show_passkey = [](const PasskeyMade& ev) noexcept {
      g_passkey = ev.passkey;
    };
    constexpr auto hide_passkey = []() noexcept {
      g_passkey.reset();
    };
    constexpr auto forget = []() noexcept {
      forget_connection();
    };

    // clang-format off
    return make_transition_table(
        *off         + event<Start>                         = starting,
         starting    + event<Working>                       = advertising,
         advertising + event<Opened>      / keep_connection = connected,
         connected   + event<PasskeyMade> / show_passkey,
         connected   + event<PairingDone> / hide_passkey,
         connected   + event<Closed>      / forget          = advertising
    );
    // clang-format on
  }
};

using Machine = PeripheralMachine;
constinit boost::sml::sm<Machine> g_machine{};

// Whether there is room for one like that, and sense in it.
[[nodiscard]] bool may_add(Peripheral::Access access, std::size_t value_size) noexcept {
  if (!g_has_service || stack::started() || g_count == g_values.size() || value_size > Peripheral::kMaxValueLength) {
    return false;
  }
  if (access.secure && g_pairing == Peripheral::Pairing::Refused) {
    return false;
  }
  // Declaration, value and subscription setting are at most 40 bytes of the database.
  return (access.read || access.write || access.notify) && att_db_util_get_size() + 40u <= MAX_ATT_DB_SIZE;
}

void on_stack_state(const std::uint8_t* packet) {
  if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
    g_machine.process_event(Machine::Working{});
  }
}

void on_security_event(std::uint8_t event, const std::uint8_t* packet) {
  switch (event) {
    case SM_EVENT_JUST_WORKS_REQUEST:
      if (g_pairing == Peripheral::Pairing::JustWorks) {
        sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
      } else {
        sm_bonding_decline(sm_event_just_works_request_get_handle(packet));
      }
      break;
    case SM_EVENT_PASSKEY_DISPLAY_NUMBER:
      g_machine.process_event(Machine::PasskeyMade{sm_event_passkey_display_number_get_passkey(packet)});
      break;
    case SM_EVENT_PAIRING_COMPLETE:
      g_machine.process_event(Machine::PairingDone{});
      if (sm_event_pairing_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
        stack::tidy_bonds(sm_event_pairing_complete_get_handle(packet));
      }
      break;
    default:
      break;
  }
}

// The controller and the connection.
void on_link_event(std::uint8_t event, const std::uint8_t* packet) {
  switch (event) {
    case BTSTACK_EVENT_STATE:
      on_stack_state(packet);
      break;
    case ATT_EVENT_CONNECTED:
      g_machine.process_event(Machine::Opened{att_event_connected_get_handle(packet)});
      break;
    case ATT_EVENT_DISCONNECTED:
      g_machine.process_event(Machine::Closed{});
      break;
    default:
      on_security_event(event, packet);
      break;
  }
}

// Each group of events hands on what it does not know.
void on_event(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type != HCI_EVENT_PACKET || stack::failed()) {
    return;
  }
  on_link_event(hci_event_packet_get_type(packet), packet);
}

}  // namespace

bool Peripheral::init(const Controller& controller, std::string_view name) noexcept {
  if (stack::initialised() || name.empty() || name.size() > kMaxNameLength) {
    return false;
  }
  if (!stack::init(controller)) {
    return false;
  }
  g_initialised = true;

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
  return true;
}

bool Peripheral::allow_pairing(Pairing pairing) noexcept {
  if (!g_initialised || stack::started() || g_has_secure) {
    return false;
  }
  g_pairing = pairing;
  stack::set_pairing(pairing, true);
  return true;
}

bool Peripheral::keep_bonds(const BondStorage& storage) noexcept {
  if (!g_initialised || stack::started()) {
    return false;
  }
  stack::keep_bonds(storage);
  return true;
}

bool Peripheral::forget_bonds() noexcept { return g_initialised && stack::started() && stack::forget_bonds(); }

bool Peripheral::bonds_kept() noexcept { return stack::bonds_kept(); }

std::size_t Peripheral::bond_count() noexcept { return g_initialised ? stack::bond_count() : 0u; }

bool Peripheral::add_service(std::uint16_t uuid) noexcept {
  // A service takes 10 bytes of the database, which BTstack drops without a word if they do not fit.
  if (!g_initialised || stack::started() || att_db_util_get_size() + 10u > MAX_ATT_DB_SIZE) {
    return false;
  }
  static_cast<void>(att_db_util_add_service_uuid16(uuid));
  g_has_service = true;
  return true;
}

std::optional<Peripheral::Characteristic> Peripheral::add_characteristic(std::uint16_t uuid, Access access,
                                                                         std::span<const std::uint8_t> value,
                                                                         WriteHandler on_write) noexcept {
  if (!may_add(access, value.size())) {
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
  if (!g_initialised || stack::started() || advertisement.size() > g_advertisement.size()) {
    return false;
  }
  stack::start();
  g_machine.process_event(Machine::Start{});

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
  return true;
}

void Peripheral::poll(std::uint32_t now_ms) noexcept { stack::poll(now_ms); }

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
  return !stack::failed() && characteristic.index < g_count && g_values[characteristic.index].subscribed;
}

Peripheral::State Peripheral::state() noexcept {
  using boost::sml::state;
  if (g_machine.is(state<Machine::Off>)) {
    return State::Off;
  }
  if (stack::failed()) {
    return State::Failed;
  }
  if (g_machine.is(state<Machine::Starting>)) {
    return State::Starting;
  }
  return g_machine.is(state<Machine::Connected>) ? State::Connected : State::Advertising;
}

std::optional<std::uint32_t> Peripheral::passkey() noexcept { return stack::failed() ? std::nullopt : g_passkey; }

bool Peripheral::encrypted() noexcept {
  return state() == State::Connected && gap_encryption_key_size(g_connection) != 0;
}

}  // namespace ble
