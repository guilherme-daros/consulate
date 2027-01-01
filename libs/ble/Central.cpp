// ble::Central on BTstack's GAP and GATT client; Stack.cpp has its port.

#include "ble/Central.hpp"

#include <algorithm>
#include <array>
#include <boost/sml.hpp>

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

namespace ble {
namespace {

using State = Central::State;

constexpr auto kConnectTimeoutMs = std::uint32_t{10'000u};
constexpr auto kEncryptTimeoutMs = std::uint32_t{10'000u};

Pairing g_pairing = Pairing::Refused;
Central::ValueHandler g_on_value = nullptr;
bool g_initialised = false;

std::array<Central::Device, Central::kMaxDevices> g_devices{};
std::size_t g_device_count = 0u;

hci_con_handle_t g_connection = HCI_CON_HANDLE_INVALID;
std::array<gatt_client_service_t, Central::kMaxServices> g_services{};
std::size_t g_service_count = 0u;
std::size_t g_service = 0u;       // whose characteristics are being asked for
std::size_t g_next_service = 0u;  // and whose are next
std::array<Central::Characteristic, Central::kMaxCharacteristics> g_characteristics{};
std::array<gatt_client_characteristic_t, Central::kMaxCharacteristics> g_handles{};
std::size_t g_characteristic_count = 0u;
bool g_truncated = false;

std::size_t g_target = 0u;  // the characteristic of the last read
std::uint8_t g_error = 0u;
std::array<std::uint8_t, Central::kMaxWriteLength> g_written{};  // BTstack keeps the pointer
gatt_client_notification_t g_notifications{};
bool g_listening = false;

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
}

// Ends the connection; the state follows when the controller says that it has ended.
void give_up() noexcept { static_cast<void>(gap_disconnect(g_connection)); }

void ask_for_services() noexcept {
  g_next_service = 0u;
  if (gatt_client_discover_primary_services(on_gatt, g_connection) != ERROR_CODE_SUCCESS) {
    give_up();
  }
}

void ask_for_next_characteristics() noexcept {
  g_service = g_next_service++;
  if (gatt_client_discover_characteristics_for_service(on_gatt, g_connection, &g_services[g_service]) !=
      ERROR_CODE_SUCCESS) {
    give_up();
  }
}

// To every notification of this connection, whichever characteristic it is from.
void listen() noexcept {
  gatt_client_listen_for_characteristic_value_updates(&g_notifications, on_gatt, g_connection, nullptr);
  g_listening = true;
}

void settle_bond(hci_con_handle_t connection, std::uint8_t status) noexcept {
  if (status == ERROR_CODE_SUCCESS) {
    stack::tidy_bonds(connection);
  } else if (status == ERROR_CODE_CONNECTION_TIMEOUT) {
    give_up();  // the security manager takes nothing more on this connection
  }
}

// Three things at once: the connection, the one request that may run on it, and the pairing. The end of the connection
// ends all three. That the controller is lost is not in here: it comes from below, at any time and for good, and
// Central::state() asks for it.
//
// BTstack may call back from inside a call. An event from inside a transition would reach the regions below before the
// event that it came from, so what does that is called outside: gap_connect_cancel(). So is what can be refused,
// gap_connect() and the requests: the machine is told once BTstack has taken it. The calls in here report later, from
// poll().
struct CentralMachine {
  struct Off {};
  struct Starting {};
  struct Idle {};
  struct Scanning {};
  struct Connecting {};
  struct Securing {};  // a bonded device may answer nothing before the link is encrypted, so that comes first
  struct Discovering {};
  struct Ending {};  // the device did not list what it has
  struct Connected {};

  struct NoRequest {};
  struct Requesting {};

  struct NotPairing {};
  struct Pairing {};
  struct PasskeyWanted {};

  struct Start {};
  struct Working {};
  struct Scan {};
  struct StopScan {};
  struct Connect {};
  struct NotOpened {};
  struct Opened {
    hci_con_handle_t connection;
  };
  struct Identified {
    bool bonded;
  };
  struct Closed {};
  struct Asked {};  // a request of the program's
  struct QueryDone {
    std::uint8_t status;
  };
  struct Pair {};
  struct PasskeyAsked {};
  struct PasskeyEntered {
    std::uint32_t passkey;
  };
  struct JustWorksAsked {
    hci_con_handle_t connection;
  };
  struct PairingDone {
    hci_con_handle_t connection;
    std::uint8_t status;
  };
  struct Reencrypted {};
  struct NotReencrypted {};  // and nobody says why: the security manager has cases in which it reports nothing

  constexpr auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto off = state<Off>;
    constexpr auto starting = state<Starting>;
    constexpr auto idle = state<Idle>;
    constexpr auto scanning = state<Scanning>;
    constexpr auto connecting = state<Connecting>;
    constexpr auto securing = state<Securing>;
    constexpr auto discovering = state<Discovering>;
    constexpr auto ending = state<Ending>;
    constexpr auto connected = state<Connected>;
    constexpr auto no_request = state<NoRequest>;
    constexpr auto requesting = state<Requesting>;
    constexpr auto not_pairing = state<NotPairing>;
    constexpr auto pairing = state<Pairing>;
    constexpr auto passkey_wanted = state<PasskeyWanted>;

    constexpr auto has_more = [](const QueryDone& ev) noexcept {
      return ev.status == ATT_ERROR_SUCCESS && g_next_service < g_service_count;
    };
    constexpr auto was_last = [](const QueryDone& ev) noexcept {
      return ev.status == ATT_ERROR_SUCCESS && g_next_service >= g_service_count;
    };
    constexpr auto was_refused = [](const QueryDone& ev) noexcept {
      return ev.status != ATT_ERROR_SUCCESS;
    };
    constexpr auto just_works = []() noexcept {
      return g_pairing == ble::Pairing::JustWorks;
    };

    constexpr auto start_scan = []() noexcept {
      g_device_count = 0u;
      // Active, to get names; listens half of the time, which leaves Wi-Fi some.
      gap_set_scan_parameters(1u, 96u, 48u);
      gap_start_scan();
    };
    constexpr auto end_scan = []() noexcept {
      gap_stop_scan();
    };
    constexpr auto start_timer = []() noexcept {
      btstack_run_loop_set_timer(&g_connect_timer, kConnectTimeoutMs);
      btstack_run_loop_add_timer(&g_connect_timer);
    };
    constexpr auto stop_timer = []() noexcept {
      btstack_run_loop_remove_timer(&g_connect_timer);
    };
    constexpr auto keep_connection = [](const Opened& ev) noexcept {
      btstack_run_loop_remove_timer(&g_connect_timer);
      btstack_run_loop_set_timer(&g_connect_timer, kEncryptTimeoutMs);
      btstack_run_loop_add_timer(&g_connect_timer);
      g_connection = ev.connection;
    };
    constexpr auto bonded = [](const Identified& ev) noexcept {
      return ev.bonded;
    };
    // With a bond this pairs only if the bond is weaker than what pairing takes now, and Stack.cpp has none of those.
    constexpr auto encrypt = []() noexcept {
      sm_request_pairing(g_connection);
    };
    constexpr auto discover = []() noexcept {
      btstack_run_loop_remove_timer(&g_connect_timer);
      ask_for_services();
    };
    constexpr auto ask_next = []() noexcept {
      ask_for_next_characteristics();
    };
    constexpr auto hang_up = []() noexcept {
      give_up();
    };
    constexpr auto start_listening = []() noexcept {
      listen();
    };
    constexpr auto forget = []() noexcept {
      btstack_run_loop_remove_timer(&g_connect_timer);
      forget_connection();
    };

    constexpr auto clear_error = []() noexcept {
      g_error = 0u;
    };
    constexpr auto keep_result = [](const QueryDone& ev) noexcept {
      g_error = ev.status;
      if (ev.status == ATT_ERROR_TIMEOUT) {
        give_up();  // after a request that nobody answered, ATT allows no other on this connection
      }
    };

    constexpr auto ask_to_pair = []() noexcept {
      sm_request_pairing(g_connection);
    };
    constexpr auto confirm = [](const JustWorksAsked& ev) noexcept {
      sm_just_works_confirm(ev.connection);
    };
    constexpr auto decline = [](const JustWorksAsked& ev) noexcept {
      sm_bonding_decline(ev.connection);
    };
    constexpr auto send_passkey = [](const PasskeyEntered& ev) noexcept {
      sm_passkey_input(g_connection, ev.passkey);
    };
    constexpr auto settle = [](const PairingDone& ev) noexcept {
      settle_bond(ev.connection, ev.status);
    };

    // clang-format off
    return make_transition_table(
        *off            + event<Start>                                         = starting,
         starting       + event<Working>                                       = idle,
         idle           + event<Scan>                        / start_scan      = scanning,
         scanning       + event<StopScan>                    / end_scan        = idle,
         idle           + event<Connect>                     / start_timer     = connecting,
         connecting     + event<NotOpened>                   / stop_timer      = idle,
         connecting     + event<Opened>                      / keep_connection = securing,
         securing       + event<Identified>    [bonded]      / encrypt,
         securing       + event<Identified>    [!bonded]     / discover        = discovering,
         // Also if it failed, as the device may have forgotten this side: then the two can pair again.
         securing       + event<Reencrypted>                 / discover        = discovering,
         securing       + event<NotReencrypted>              / hang_up         = ending,
         securing       + event<Closed>                      / forget          = idle,
         discovering    + event<QueryDone>     [has_more]    / ask_next,
         discovering    + event<QueryDone>     [was_last]    / start_listening = connected,
         discovering    + event<QueryDone>     [was_refused] / hang_up         = ending,
         discovering    + event<Closed>                      / forget          = idle,
         ending         + event<Closed>                      / forget          = idle,
         connected      + event<Closed>                      / forget          = idle,

        *no_request     + event<Asked>                       / clear_error     = requesting,
         requesting     + event<QueryDone>                   / keep_result     = no_request,
         requesting     + event<Closed>                                        = no_request,

        *not_pairing    + event<Pair>                        / ask_to_pair     = pairing,
         not_pairing    + event<PasskeyAsked>                                  = passkey_wanted,
         not_pairing    + event<JustWorksAsked>              / decline,
         // Not expected: BTstack pairs only when asked. If it does end one, that is settled all the same.
         not_pairing    + event<PairingDone>                 / settle,
         pairing        + event<PasskeyAsked>                                  = passkey_wanted,
         pairing        + event<JustWorksAsked> [just_works] / confirm,
         pairing        + event<JustWorksAsked> [!just_works] / decline,
         pairing        + event<PairingDone>                 / settle          = not_pairing,
         pairing        + event<Reencrypted>                                   = not_pairing,
         pairing        + event<Closed>                                        = not_pairing,
         passkey_wanted + event<PasskeyEntered>              / send_passkey    = pairing,
         passkey_wanted + event<JustWorksAsked>              / decline,
         passkey_wanted + event<PairingDone>                 / settle          = not_pairing,
         passkey_wanted + event<Reencrypted>                                   = not_pairing,
         passkey_wanted + event<Closed>                                        = not_pairing
    );
    // clang-format on
  }
};

using Machine = CentralMachine;
constinit boost::sml::sm<Machine> g_machine{};

template <class T>
[[nodiscard]] bool is() noexcept {
  return g_machine.is(boost::sml::state<T>);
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

[[nodiscard]] bool is_connected() noexcept { return !stack::failed() && g_connection != HCI_CON_HANDLE_INVALID; }

void add_service(const std::uint8_t* packet) noexcept {
  if (g_service_count == g_services.size()) {
    g_truncated = true;
    return;
  }
  gatt_event_service_query_result_get_service(packet, &g_services[g_service_count++]);
}

void add_characteristic(const std::uint8_t* packet) noexcept {
  if (g_characteristic_count == g_characteristics.size()) {
    g_truncated = true;
    return;
  }
  auto& handle = g_handles[g_characteristic_count];
  gatt_event_characteristic_query_result_get_characteristic(packet, &handle);
  auto& found = g_characteristics[g_characteristic_count++];
  found.service = g_services[g_service].uuid16;
  found.uuid = handle.uuid16;
  std::ranges::copy(handle.uuid128, found.uuid128.begin());
  found.read = (handle.properties & ATT_PROPERTY_READ) != 0u;
  found.write = (handle.properties & (ATT_PROPERTY_WRITE | ATT_PROPERTY_WRITE_WITHOUT_RESPONSE)) != 0u;
  found.notify = (handle.properties & (ATT_PROPERTY_NOTIFY | ATT_PROPERTY_INDICATE)) != 0u;
}

void deliver_read(const std::uint8_t* packet) noexcept {
  if (g_on_value != nullptr) {
    g_on_value(g_target, {gatt_event_characteristic_value_query_result_get_value(packet),
                          gatt_event_characteristic_value_query_result_get_value_length(packet)});
  }
}

void on_gatt(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type != HCI_EVENT_PACKET || !is_connected()) {
    return;
  }
  switch (hci_event_packet_get_type(packet)) {
    case GATT_EVENT_SERVICE_QUERY_RESULT:
      add_service(packet);
      break;
    case GATT_EVENT_CHARACTERISTIC_QUERY_RESULT:
      add_characteristic(packet);
      break;
    case GATT_EVENT_CHARACTERISTIC_VALUE_QUERY_RESULT:
      deliver_read(packet);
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
      g_machine.process_event(Machine::QueryDone{gatt_event_query_complete_get_att_status(packet)});
      break;
    default:
      break;
  }
}

// The device in the list, added if it is new; nullptr if there is no room.
[[nodiscard]] Central::Device* find_or_add_device(const std::array<std::uint8_t, 6>& address, bool random) noexcept {
  for (auto& known : std::span{g_devices}.first(g_device_count)) {
    if (known.address == address && known.random_address == random) {
      return &known;
    }
  }
  if (g_device_count == g_devices.size()) {
    return nullptr;
  }
  auto& device = g_devices[g_device_count++];
  device = {};
  device.address = address;
  device.random_address = random;
  return &device;
}

void set_name(Central::Device& device, std::span<const std::uint8_t> name) noexcept {
  const auto length = std::min(name.size(), device.name_chars.size());
  std::copy_n(name.begin(), length, device.name_chars.begin());
  device.name_length = static_cast<std::uint8_t>(length);
}

// `uuids` has 16-bit ones, least significant byte first.
void add_services(Central::Device& device, std::span<const std::uint8_t> uuids) noexcept {
  for (auto i = std::size_t{0u}; i + 1u < uuids.size(); i += 2u) {
    const auto service = static_cast<std::uint16_t>(uuids[i] | (uuids[i + 1u] << 8u));
    if (!device.offers(service) && device.service_count < device.services.size()) {
      device.services[device.service_count++] = service;
    }
  }
}

void on_advertisement(const std::uint8_t* packet) noexcept {
  auto address = std::array<std::uint8_t, 6>{};
  gap_event_advertising_report_get_address(packet, address.data());
  const auto random = gap_event_advertising_report_get_address_type(packet) != 0u;
  auto* const device = find_or_add_device(address, random);
  if (device == nullptr) {
    return;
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
      set_name(*device, data);
    } else if (kind == BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS ||
               kind == BLUETOOTH_DATA_TYPE_INCOMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS) {
      add_services(*device, data);
    }
  }
}

void on_connect_timeout(btstack_timer_source_t*) {
  if (is<Machine::Connecting>()) {
    static_cast<void>(gap_connect_cancel());
  } else {
    g_machine.process_event(Machine::NotReencrypted{});
  }
}

void on_connection_complete(const std::uint8_t* packet) {
  if (hci_subevent_le_connection_complete_get_status(packet) != ERROR_CODE_SUCCESS) {
    g_machine.process_event(Machine::NotOpened{});  // cancelled, or refused
    return;
  }
  const auto connection = hci_subevent_le_connection_complete_get_connection_handle(packet);
  g_machine.process_event(Machine::Opened{connection});
  // The security manager heard of the connection first, and may have looked for the bond already.
  if (const auto lookup = sm_identity_resolving_state(connection);
      lookup == IRK_LOOKUP_SUCCEEDED || lookup == IRK_LOOKUP_FAILED) {
    g_machine.process_event(Machine::Identified{lookup == IRK_LOOKUP_SUCCEEDED});
  }
}

void on_stack_state(const std::uint8_t* packet) {
  if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
    g_machine.process_event(Machine::Working{});
  }
}

void on_disconnection(const std::uint8_t* packet) {
  if (hci_event_disconnection_complete_get_connection_handle(packet) == g_connection) {
    g_machine.process_event(Machine::Closed{});
  }
}

// Bonds and pairing.
void on_security_event(std::uint8_t event, const std::uint8_t* packet) {
  switch (event) {
    case SM_EVENT_IDENTITY_RESOLVING_SUCCEEDED:
      g_machine.process_event(Machine::Identified{true});
      break;
    case SM_EVENT_IDENTITY_RESOLVING_FAILED:
      g_machine.process_event(Machine::Identified{false});
      break;
    case SM_EVENT_JUST_WORKS_REQUEST:
      g_machine.process_event(Machine::JustWorksAsked{sm_event_just_works_request_get_handle(packet)});
      break;
    case SM_EVENT_PASSKEY_INPUT_NUMBER:
      g_machine.process_event(Machine::PasskeyAsked{});
      break;
    case SM_EVENT_PAIRING_COMPLETE:
      g_machine.process_event(Machine::PairingDone{sm_event_pairing_complete_get_handle(packet),
                                                   sm_event_pairing_complete_get_status(packet)});
      break;
    case SM_EVENT_REENCRYPTION_COMPLETE:
      g_machine.process_event(Machine::Reencrypted{});
      break;
    default:
      break;
  }
}

// The controller, the scan and the connection.
void on_link_event(std::uint8_t event, const std::uint8_t* packet) {
  switch (event) {
    case BTSTACK_EVENT_STATE:
      on_stack_state(packet);
      break;
    case GAP_EVENT_ADVERTISING_REPORT:
      if (is<Machine::Scanning>()) {
        on_advertisement(packet);
      }
      break;
    case HCI_EVENT_LE_META:
      if (hci_event_le_meta_get_subevent_code(packet) == HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
        on_connection_complete(packet);
      }
      break;
    case HCI_EVENT_DISCONNECTION_COMPLETE:
      on_disconnection(packet);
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

[[nodiscard]] bool may_request(std::size_t n) noexcept {
  return !stack::failed() && is<Machine::Connected>() && is<Machine::NoRequest>() && n < g_characteristic_count;
}

[[nodiscard]] bool asked(std::uint8_t status) noexcept {
  if (status != ERROR_CODE_SUCCESS) {
    return false;
  }
  g_machine.process_event(Machine::Asked{});
  return true;
}

}  // namespace

bool Central::Device::offers(std::uint16_t service) const noexcept {
  const auto listed = std::span{services}.first(service_count);
  return std::ranges::find(listed, service) != listed.end();
}

bool Central::init(const Controller& controller, std::string_view name) noexcept {
  if (stack::initialised() || name.empty() || name.size() > kMaxNameLength) {
    return false;
  }
  if (!stack::init(controller)) {
    return false;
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
  return true;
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

bool Central::keep_bonds(const BondStorage& storage) noexcept {
  if (!g_initialised || stack::started()) {
    return false;
  }
  stack::keep_bonds(storage);
  return true;
}

bool Central::forget_bonds() noexcept { return g_initialised && stack::started() && stack::forget_bonds(); }

bool Central::bonds_kept() noexcept { return stack::bonds_kept(); }

std::size_t Central::bond_count() noexcept { return g_initialised ? stack::bond_count() : 0u; }

bool Central::start() noexcept {
  if (!g_initialised || stack::started()) {
    return false;
  }
  g_machine.process_event(Machine::Start{});
  att_server_init(att_db_util_get_address(), nullptr, nullptr);
  g_hci_events.callback = on_event;
  hci_add_event_handler(&g_hci_events);
  g_sm_events.callback = on_event;
  sm_add_event_handler(&g_sm_events);
  stack::start();
  return true;
}

void Central::poll(std::uint32_t now_ms) noexcept { stack::poll(now_ms); }

Central::State Central::state() noexcept {
  if (is<Machine::Off>()) {
    return State::Off;
  }
  if (stack::failed()) {
    return State::Failed;
  }
  if (is<Machine::Starting>()) {
    return State::Starting;
  }
  if (is<Machine::Scanning>()) {
    return State::Scanning;
  }
  if (is<Machine::Connecting>()) {
    return State::Connecting;
  }
  if (is<Machine::Securing>() || is<Machine::Discovering>() || is<Machine::Ending>()) {
    return State::Discovering;
  }
  return is<Machine::Connected>() ? State::Connected : State::Idle;
}

bool Central::scan() noexcept {
  if (state() != State::Idle) {
    return false;
  }
  g_machine.process_event(Machine::Scan{});
  return true;
}

void Central::stop_scan() noexcept {
  if (!stack::failed()) {
    g_machine.process_event(Machine::StopScan{});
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
  btstack_run_loop_set_timer_handler(&g_connect_timer, on_connect_timeout);
  g_machine.process_event(Machine::Connect{});
  return true;
}

void Central::disconnect() noexcept {
  if (stack::failed()) {
    return;
  }
  if (is<Machine::Connecting>()) {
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
  return asked(gatt_client_read_value_of_characteristic(on_gatt, g_connection, &g_handles[n]));
}

bool Central::write(std::size_t n, std::span<const std::uint8_t> value) noexcept {
  if (!may_request(n) || !g_characteristics[n].write || value.size() > g_written.size()) {
    return false;
  }
  std::ranges::copy(value, g_written.begin());
  const auto length = static_cast<std::uint16_t>(value.size());
  const auto handle = g_handles[n].value_handle;
  if ((g_handles[n].properties & ATT_PROPERTY_WRITE) != 0u) {
    return asked(gatt_client_write_value_of_characteristic(on_gatt, g_connection, handle, length, g_written.data()));
  }
  // Without an answer there is nothing to wait for.
  g_error = 0u;
  return gatt_client_write_value_of_characteristic_without_response(g_connection, handle, length, g_written.data()) ==
         ERROR_CODE_SUCCESS;
}

bool Central::subscribe(std::size_t n) noexcept {
  // From a bonded device BTstack drops all that comes over an open link, so nothing would ever arrive.
  if (!may_request(n) || !g_characteristics[n].notify || lost_bond()) {
    return false;
  }
  const auto what = (g_handles[n].properties & ATT_PROPERTY_NOTIFY) != 0u
                        ? GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_NOTIFICATION
                        : GATT_CLIENT_CHARACTERISTICS_CONFIGURATION_INDICATION;
  return asked(gatt_client_write_client_characteristic_configuration(on_gatt, g_connection, &g_handles[n], what));
}

bool Central::busy() noexcept {
  return !stack::failed() && (is<Machine::Requesting>() || is<Machine::Securing>() || is<Machine::Discovering>());
}
std::uint8_t Central::error() noexcept { return g_error; }

bool Central::pair() noexcept {
  if (stack::failed() || g_pairing == Pairing::Refused || g_connection == HCI_CON_HANDLE_INVALID ||
      !is<Machine::NotPairing>() || is<Machine::Securing>() || encrypted()) {
    return false;
  }
  g_machine.process_event(Machine::Pair{});
  return true;
}

bool Central::lost_bond() noexcept { return state() == State::Connected && gap_bonded(g_connection) && !encrypted(); }

bool Central::pairing() noexcept { return !stack::failed() && !is<Machine::NotPairing>(); }
bool Central::passkey_wanted() noexcept { return !stack::failed() && is<Machine::PasskeyWanted>(); }

bool Central::enter_passkey(std::uint32_t passkey) noexcept {
  if (!passkey_wanted() || passkey > 999'999u) {
    return false;
  }
  g_machine.process_event(Machine::PasskeyEntered{passkey});
  return true;
}

bool Central::encrypted() noexcept {
  return !stack::failed() && g_connection != HCI_CON_HANDLE_INVALID && gap_encryption_key_size(g_connection) != 0;
}

}  // namespace ble
