// BTstack's port: the clock (from poll()), a run loop that only runs inside poll(), and the HCI transport over
// rp2040::wifi::Bluetooth; and the setting up that both roles need.

#include "Stack.hpp"

#include <algorithm>
#include <array>
#include <span>

#include "rp2040/wifi/Bluetooth.hpp"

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

namespace rp2040::ble::stack {
namespace {

static_assert(HCI_ACL_BUFFER_SIZE <= wifi::Bluetooth::kMaxSendLength, "BTstack must not send more than send() takes");

constexpr auto kStartTimeoutMs = std::uint32_t{5000u};

bool g_initialised = false;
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
    const auto received = wifi::Bluetooth::receive(room);
    if (!received) {
      if (received.error() != wifi::Cyw43Error::InvalidArg) {  // a packet too long is dropped, and no more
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
    const auto sent = wifi::Bluetooth::send(static_cast<wifi::HciPacket>(type), bytes);
    if (sent) {
      return 0;
    }
    if (sent.error() != wifi::Cyw43Error::Busy) {
      break;
    }
  }
  g_failed = true;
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

}  // namespace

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

namespace {

void on_hardware_error(std::uint8_t) { g_failed = true; }

void on_event(std::uint8_t type, std::uint16_t, std::uint8_t* packet, std::uint16_t) {
  if (type == HCI_EVENT_PACKET && hci_event_packet_get_type(packet) == BTSTACK_EVENT_STATE &&
      btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
    g_working = true;
  }
}

}  // namespace

std::expected<void, wifi::Cyw43Error> init() noexcept {
  if (g_initialised) {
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
  // No pairing until set_pairing(): a request is refused at once.
  sm_set_accepted_stk_generation_methods(0u);
  sm_set_secure_connections_only_mode(true);
  // Only a key from the bond table is answered with, not one rebuilt from what the other side sends.
  sm_allow_ltk_reconstruction_without_le_device_db_entry(0);
  btstack_tlv_set_instance(&kNoStore, nullptr);
  hci_set_hardware_error_callback(on_hardware_error);
  g_events.callback = on_event;
  hci_add_event_handler(&g_events);
  return {};
}

void start() noexcept { g_started = true; }

void poll(std::uint32_t now_ms) noexcept {
  g_now_ms = now_ms;
  if (!g_started || g_failed) {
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
  if (!g_working && now_ms - g_powered_at_ms >= kStartTimeoutMs) {
    g_failed = true;
  }
}

bool initialised() noexcept { return g_initialised; }
bool started() noexcept { return g_started; }
bool working() noexcept { return g_working; }
bool failed() noexcept { return g_failed; }

void set_pairing(Pairing pairing, bool shows) noexcept {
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

}  // namespace rp2040::ble::stack
