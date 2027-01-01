// BTstack's port: the clock (from poll()), a run loop that only runs inside poll(), and the HCI transport over
// a ble::Controller; and the setting up that both roles need.

#include "Stack.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <utility>

extern "C" {
#include "ble/le_device_db.h"
#include "ble/sm.h"
#include "btstack_event.h"
#include "btstack_memory.h"
#include "btstack_run_loop_base.h"
#include "btstack_tlv.h"
#include "hci.h"
#include "l2cap.h"
}

namespace ble::stack {
namespace {

constexpr auto kStartTimeoutMs = std::uint32_t{5000u};

const Controller* g_controller = nullptr;  // nothing before init()
bool g_started = false;
bool g_powered = false;
bool g_working = false;
bool g_failed = false;
std::uint32_t g_powered_at_ms = 0u;
std::uint32_t g_now_ms = 0u;
btstack_packet_callback_registration_t g_events{};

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
  for (auto count = 0; count < 8 && g_packet_handler != nullptr && !g_failed; ++count) {
    const auto received = g_controller->receive(room);
    if (!received) {
      if (received.error() != HciError::TooLong) {  // a packet too long is dropped, and no more
        g_failed = true;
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
  if (g_failed) {
    return -1;  // each try could stall
  }
  const auto bytes = std::span<const std::uint8_t>{packet, static_cast<std::size_t>(size)};
  for (auto attempt = 0; attempt < 1000; ++attempt) {
    const auto sent = g_controller->send(static_cast<HciPacket>(type), bytes);
    if (sent) {
      return 0;
    }
    if (sent.error() != HciError::Busy) {
      break;
    }
  }
  g_failed = true;
  return -1;
}

const hci_transport_t kTransport = {
    .name = "HCI",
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

// The chip maker's command that gives the chip its address.
void set_address_command(bd_addr_t address, std::uint8_t* command) {
  little_endian_store_16(command, 0, g_controller->set_address_command);
  command[2] = 6u;
  reverse_bd_addr(address, command + 3);
}
const btstack_chipset_t kChipset = {
    .name = "address",
    .init = nullptr,
    .next_command = nullptr,
    .set_baudrate_command = nullptr,
    .set_bd_addr_command = set_address_command,
};

// --- Keys and bonds ---

// BTstack derives keys of its own from two root keys, ER and IR. It makes random ones at each start if it has a store
// to ask for them; without one it uses constants that anyone can read in its source, from which a stranger can work out
// a key that encrypts a link without pairing. This store keeps nothing: a bond has its key with it and needs neither.
int no_tag(void*, std::uint32_t, std::uint8_t*, std::uint32_t) { return 0; }
int keep_nothing(void*, std::uint32_t, const std::uint8_t*, std::uint32_t) { return 0; }
void delete_nothing(void*, std::uint32_t) {}
const btstack_tlv_t kNoStore = {.get_tag = no_tag, .store_tag = keep_nothing, .delete_tag = delete_nothing};

std::array<std::uint32_t, MAX_NR_LE_DEVICE_DB_ENTRIES> g_bonded_at{};  // the order in which the bonds were made
std::uint32_t g_bonds_made = 0u;
const BondStorage* g_storage = nullptr;
bool g_bonds_changed = false;
bool g_bonds_kept = true;
auto g_pairing = Pairing::Refused;

static_assert(MAX_NR_LE_DEVICE_DB_ENTRIES == kMaxBonds + 1u);  // and a place for the next

[[nodiscard]] bool is_used(int index) noexcept {
  auto type = int{};
  le_device_db_info(index, &type, nullptr, nullptr);
  return type != BD_ADDR_TYPE_UNKNOWN;
}

// In the storage: how many, and then each bond, the oldest first: address type | address (6) | identity key (16) |
// link key (16) | whether it was made with a passkey.
constexpr auto kAddressAt = std::size_t{1u};
constexpr auto kIdentityAt = kAddressAt + 6u;
constexpr auto kLinkKeyAt = kIdentityAt + 16u;
constexpr auto kPasskeyAt = kLinkKeyAt + 16u;
static_assert(kPasskeyAt + 1u == BondStorage::kBytesPerBond);

void save_bonds() noexcept {
  auto bytes = std::array<std::uint8_t, BondStorage::kSize>{};
  auto after = std::uint32_t{0u};
  while (bytes[0] < kMaxBonds) {
    auto next = -1;
    for (auto i = 0; i < le_device_db_max_count(); ++i) {
      const auto made = g_bonded_at[static_cast<std::size_t>(i)];
      if (is_used(i) && made > after && (next < 0 || made < g_bonded_at[static_cast<std::size_t>(next)])) {
        next = i;
      }
    }
    if (next < 0) {
      break;
    }
    after = g_bonded_at[static_cast<std::size_t>(next)];
    auto* const bond = &bytes[1u + bytes[0] * BondStorage::kBytesPerBond];
    auto type = int{};
    auto passkey = int{};
    le_device_db_info(next, &type, bond + kAddressAt, bond + kIdentityAt);
    le_device_db_encryption_get(next, nullptr, nullptr, bond + kLinkKeyAt, nullptr, &passkey, nullptr, nullptr);
    bond[0] = static_cast<std::uint8_t>(type);
    bond[kPasskeyAt] = passkey != 0 ? 1u : 0u;
    ++bytes[0];
  }
  g_bonds_kept = g_storage->save(bytes);
}

// One that was saved here, and not with less than what the program asks for now.
[[nodiscard]] bool may_use(const std::uint8_t* bond) noexcept {
  const auto key = std::span{bond + kLinkKeyAt, 16u};
  if (bond[0] > BD_ADDR_TYPE_LE_RANDOM || std::ranges::all_of(key, [](std::uint8_t byte) {
        return byte == 0u;
      })) {
    return false;
  }
  return g_pairing != Pairing::Passkey || bond[kPasskeyAt] != 0u;
}

void load_bonds() noexcept {
  auto bytes = std::array<std::uint8_t, BondStorage::kSize>{};
  if (g_pairing == Pairing::Refused || !g_storage->load(bytes) || bytes[0] > kMaxBonds) {
    return;
  }
  for (auto i = std::size_t{0u}; i < bytes[0]; ++i) {
    auto* const bond = &bytes[1u + i * BondStorage::kBytesPerBond];
    if (!may_use(bond)) {
      continue;
    }
    const auto index = le_device_db_add(bond[0], bond + kAddressAt, bond + kIdentityAt);
    if (index < 0) {
      return;
    }
    auto none = std::array<std::uint8_t, 8>{};  // these are for legacy pairing
    le_device_db_encryption_set(index, 0u, none.data(), bond + kLinkKeyAt, 16, bond[kPasskeyAt] != 0u ? 1 : 0, 0, 1);
    g_bonded_at[static_cast<std::size_t>(index)] = ++g_bonds_made;
  }
}

}  // namespace

// After a pairing: at most one bond for an address, and a place free for the next one, as BTstack drops it otherwise.
// `other` may be negative: none.
[[nodiscard]] bool is_older(int index, int other) noexcept {
  return other < 0 || g_bonded_at[static_cast<std::size_t>(index)] < g_bonded_at[static_cast<std::size_t>(other)];
}

void tidy_bonds(hci_con_handle_t connection) noexcept {
  const auto latest = sm_le_device_index(connection);
  if (latest < 0) {
    return;
  }
  auto type = int{};
  bd_addr_t address;
  le_device_db_info(latest, &type, address, nullptr);
  g_bonded_at[static_cast<std::size_t>(latest)] = ++g_bonds_made;
  g_bonds_changed = true;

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
    } else if (is_older(i, oldest)) {
      oldest = i;
    }
  }
  if (le_device_db_count() == le_device_db_max_count() && oldest >= 0) {
    le_device_db_remove(oldest);
  }
}

namespace {

void on_hardware_error(std::uint8_t) { g_failed = true; }

void on_event(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type == HCI_EVENT_PACKET && hci_event_packet_get_type(packet) == BTSTACK_EVENT_STATE &&
      btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
    g_working = true;
  }
}

}  // namespace

bool init(const Controller& controller) noexcept {
  // BTstack must not send more than the controller takes.
  if (g_controller != nullptr || controller.max_send_length < HCI_ACL_BUFFER_SIZE) {
    return false;
  }
  g_controller = &controller;

  btstack_memory_init();
  btstack_run_loop_init(&kRunLoop);
  hci_init(&kTransport, nullptr);
  if (g_controller->set_address_command != 0u) {
    auto address = g_controller->address();
    hci_set_chipset(&kChipset);
    hci_set_bd_addr(address.data());
  }
  l2cap_init();
  sm_init();
  // No pairing until set_pairing(): a request is refused at once.
  sm_set_accepted_stk_generation_methods(0u);
  sm_set_secure_connections_only_mode(true);
  // Only a key from the bond table is answered with, not one rebuilt from what the other side sends.
  sm_allow_ltk_reconstruction_without_le_device_db_entry(0);
  btstack_tlv_set_instance(&kNoStore, nullptr);
  hci_set_hardware_error_callback(on_hardware_error);
  g_events.callback = on_event;
  hci_add_event_handler(&g_events);
  return true;
}

void start() noexcept {
  g_started = true;
  if (g_storage != nullptr) {
    load_bonds();
  }
}

void keep_bonds(const BondStorage& storage) noexcept { g_storage = &storage; }

bool forget_bonds() noexcept {
  auto none = std::array<std::uint8_t, 16>{};
  for (auto i = 0; i < le_device_db_max_count(); ++i) {
    // The key too: a connection that is there still finds it, and would be encrypted with it.
    le_device_db_encryption_set(i, 0u, none.data(), none.data(), 0, 0, 0, 0);
    le_device_db_remove(i);
  }
  g_bonds_changed = false;
  g_bonds_kept = true;
  return g_storage == nullptr || g_storage->erase();
}

bool bonds_kept() noexcept { return g_bonds_kept; }

std::size_t bond_count() noexcept { return static_cast<std::size_t>(le_device_db_count()); }

void poll(std::uint32_t now_ms) noexcept {
  g_now_ms = now_ms;
  if (!g_started) {
    return;
  }
  // Here and not where they change, which is deep inside BTstack: this can take a while. Also if the controller failed.
  if (std::exchange(g_bonds_changed, false) && g_storage != nullptr) {
    save_bonds();
  }
  if (g_failed) {
    return;
  }
  // Not in start(): the stack's timers need the clock, which comes with the first call here.
  if (!g_powered) {
    g_powered = true;
    g_powered_at_ms = now_ms;
    static_cast<void>(hci_power_control(HCI_POWER_ON));
  }
  g_controller->poll();
  btstack_run_loop_base_poll_data_sources();
  btstack_run_loop_base_execute_callbacks();
  btstack_run_loop_base_process_timers(now_ms);
  if (!g_working && now_ms - g_powered_at_ms >= kStartTimeoutMs) {
    g_failed = true;
  }
}

bool initialised() noexcept { return g_controller != nullptr; }
bool started() noexcept { return g_started; }
bool working() noexcept { return g_working; }
bool failed() noexcept { return g_failed; }

void set_pairing(Pairing pairing, bool shows) noexcept {
  g_pairing = pairing;
  auto capability = IO_CAPABILITY_NO_INPUT_NO_OUTPUT;
  if (pairing == Pairing::Passkey) {
    capability = shows ? IO_CAPABILITY_DISPLAY_ONLY : IO_CAPABILITY_KEYBOARD_ONLY;
  }
  sm_set_io_capabilities(capability);
  const auto protect = pairing == Pairing::Passkey ? SM_AUTHREQ_MITM_PROTECTION : 0;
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
}

}  // namespace ble::stack
