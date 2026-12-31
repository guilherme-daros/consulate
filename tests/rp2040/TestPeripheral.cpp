// The real BTstack with the firmware's configuration. The test is the controller, the phone and the clock.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

#include "rp2040/ble/Peripheral.hpp"
#include "rp2040/wifi/Bluetooth.hpp"

namespace {

using Bytes = std::vector<std::uint8_t>;
using rp2040::ble::Peripheral;
using rp2040::wifi::Cyw43Error;
using rp2040::wifi::HciPacket;
using State = Peripheral::State;

constexpr auto kHandle = std::uint16_t{0x0040u};

std::uint32_t g_now_ms = 1000u;
std::deque<std::pair<HciPacket, Bytes>> g_to_host;
std::vector<std::pair<std::uint16_t, Bytes>> g_commands;
std::vector<Bytes> g_att_sent;
std::vector<Bytes> g_written;
bool g_silent = false;  // the controller answers nothing

Bytes le16(std::uint16_t value) { return {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8u)}; }
void append(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }
void event(std::uint8_t code, const Bytes& parameters) {
  auto packet = Bytes{code, static_cast<std::uint8_t>(parameters.size())};
  append(packet, parameters);
  g_to_host.emplace_back(HciPacket::Event, packet);
}

// What a command is answered with, after its status.
Bytes answer(std::uint16_t opcode) {
  switch (opcode) {
    case 0x1001u:  // local version: Bluetooth 5.2, a Cypress chip
      return {0x0bu, 0u, 0u, 0x0bu, 0x31u, 0x01u, 0u, 0u};
    case 0x0c14u:  // local name
      return Bytes(248u);
    case 0x1002u:  // supported commands
      return Bytes(64u);
    case 0x1003u:  // features: LE, and no classic Bluetooth
      return {0u, 0u, 0u, 0u, 0x60u, 0u, 0u, 0u};
    case 0x1005u:  // buffers: 1021 bytes, 8 of them
      return {0xfdu, 0x03u, 0u, 8u, 0u, 0u, 0u};
    case 0x2002u:  // LE buffers
      return {251u, 0u, 4u};
    case 0x1009u:  // the address
      return {4u, 2u, 1u, 0xc1u, 0xcdu, 0x28u};
    case 0x200fu:  // accept list size
      return {1u};
    default:
      return Bytes(16u);
  }
}

void connect() {
  event(0x3eu, {0x01u, 0u, 0x40u, 0x00u, 0x01u, 0x00u, 1u, 2u, 3u, 4u, 5u, 6u, 0x18u, 0u, 0u, 0u, 0x48u, 0u, 0u});
}
void disconnect() { event(0x05u, {0u, 0x40u, 0x00u, 0x13u}); }

// A request from the phone, on L2CAP channel 4 (ATT) or 6 (pairing).
void request(const Bytes& pdu, std::uint16_t channel = 4u) {
  auto packet = le16(kHandle | 0x2000u);
  append(packet, le16(static_cast<std::uint16_t>(pdu.size() + 4u)));
  append(packet, le16(static_cast<std::uint16_t>(pdu.size())));
  append(packet, le16(channel));
  append(packet, pdu);
  g_to_host.emplace_back(HciPacket::Acl, packet);
}

}  // namespace

namespace rp2040::wifi {

std::expected<void, Cyw43Error> Bluetooth::start() noexcept { return {}; }

std::expected<void, Cyw43Error> Bluetooth::send(HciPacket type, std::span<const std::uint8_t> packet) noexcept {
  if (type == HciPacket::Command) {
    const auto opcode = static_cast<std::uint16_t>(packet[0] | (packet[1] << 8u));
    g_commands.emplace_back(opcode, Bytes{packet.begin() + 3, packet.end()});
    if (opcode != 0x0c35u && !g_silent) {  // "completed packets" has no answer
      auto parameters = Bytes{1u};
      append(parameters, le16(opcode));
      parameters.push_back(0u);
      append(parameters, answer(opcode));
      event(0x0eu, parameters);
    }
  } else if (type == HciPacket::Acl) {
    g_att_sent.emplace_back(packet.begin() + 8, packet.end());
    event(0x13u, {1u, 0x40u, 0x00u, 1u, 0u});  // the controller has sent it on
  }
  return {};
}

std::expected<Bluetooth::Received, Cyw43Error> Bluetooth::receive(std::span<std::uint8_t> buffer) noexcept {
  if (g_to_host.empty()) {
    return Received{};
  }
  const auto [type, packet] = g_to_host.front();
  g_to_host.pop_front();
  std::ranges::copy(packet, buffer.begin());
  return Received{type, packet.size()};
}

void Cyw43::poll() noexcept {}
std::array<std::uint8_t, 6> Cyw43::mac_address() noexcept { return {0x28, 0xcd, 0xc1, 0x01, 0x02, 0x03}; }

}  // namespace rp2040::wifi

namespace {

void run(int rounds = 200) {
  for (auto i = 0; i < rounds; ++i) {
    Peripheral::poll(++g_now_ms);
  }
}

// The one answer to a request.
Bytes ask(const Bytes& pdu) {
  g_att_sent.clear();
  request(pdu);
  run(20);
  return g_att_sent.size() == 1u ? g_att_sent.front() : Bytes{};
}

// The handle of the value with this UUID, found as a phone finds it.
std::uint16_t handle_of(std::uint16_t uuid) {
  auto pdu = Bytes{0x08u, 0x01u, 0x00u, 0xffu, 0xffu};
  append(pdu, le16(uuid));
  const auto response = ask(pdu);
  return response.size() >= 4u && response[0] == 0x09u ? static_cast<std::uint16_t>(response[2] | (response[3] << 8u))
                                                       : std::uint16_t{0u};
}

class Rp2040BlePeripheralTest : public testing::Test {
 protected:
  // BTstack can be set up once in a program.
  static void SetUpTestSuite() {
    ASSERT_TRUE(Peripheral::init("pico"));
    ASSERT_TRUE(Peripheral::add_service(0x181au));
    temperature = Peripheral::add_characteristic(0x2a6eu, {.read = true, .notify = true}, Bytes{0x34u, 0x0au});
    light = Peripheral::add_characteristic(
        0x2a56u, {.read = true, .write = true}, Bytes{0u},
        [](std::span<const std::uint8_t> value) noexcept { g_written.emplace_back(value.begin(), value.end()); });
    ASSERT_TRUE(temperature && light);
    ASSERT_TRUE(Peripheral::start(Bytes{2u, 1u, 6u}));
    run();
    ASSERT_EQ(Peripheral::state(), State::Advertising);
  }

  void SetUp() override {
    connect();
    run();
    ASSERT_EQ(Peripheral::state(), State::Connected);
    g_written.clear();
  }
  void TearDown() override {
    if (Peripheral::state() == State::Failed) {
      return;  // nothing comes back from it
    }
    disconnect();
    run();
    EXPECT_EQ(Peripheral::state(), State::Advertising);
    EXPECT_FALSE(Peripheral::subscribed(*temperature));
  }

  static inline std::optional<Peripheral::Characteristic> temperature;
  static inline std::optional<Peripheral::Characteristic> light;
};

const Bytes* command(std::uint16_t opcode) {
  const auto found = std::ranges::find(g_commands, opcode, [](const auto& entry) { return entry.first; });
  return found == g_commands.end() ? nullptr : &found->second;
}

}  // namespace

TEST_F(Rp2040BlePeripheralTest, GivesTheChipItsAddressAndAdvertises) {
  ASSERT_NE(command(0xfc01u), nullptr);
  EXPECT_EQ(*command(0xfc01u), (Bytes{0x04u, 0x02u, 0x01u, 0xc1u, 0xcdu, 0x28u}));
  ASSERT_NE(command(0x2008u), nullptr);
  EXPECT_EQ((Bytes{command(0x2008u)->begin(), command(0x2008u)->begin() + 4}), (Bytes{3u, 2u, 1u, 6u}));
  ASSERT_NE(command(0x200au), nullptr);
  EXPECT_EQ(*command(0x200au), Bytes{1u});
}

TEST_F(Rp2040BlePeripheralTest, IsReadByAPhone) {
  const auto name = handle_of(0x2a00u);
  ASSERT_NE(name, 0u);
  EXPECT_EQ(ask({0x0au, static_cast<std::uint8_t>(name), 0u}), (Bytes{0x0bu, 'p', 'i', 'c', 'o'}));
  const auto value = handle_of(0x2a6eu);
  ASSERT_NE(value, 0u);
  EXPECT_EQ(ask({0x0au, static_cast<std::uint8_t>(value), 0u}), (Bytes{0x0bu, 0x34u, 0x0au}));
}

TEST_F(Rp2040BlePeripheralTest, NotifiesOnlyWhoHasSubscribed) {
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a6eu));
  g_att_sent.clear();
  ASSERT_TRUE(Peripheral::set_value(*temperature, Bytes{1u, 2u}));
  run();
  EXPECT_TRUE(g_att_sent.empty());

  const auto setting = static_cast<std::uint8_t>(value + 1u);
  EXPECT_EQ(ask({0x12u, setting, 0u, 1u, 0u}), Bytes{0x13u});
  EXPECT_TRUE(Peripheral::subscribed(*temperature));
  EXPECT_EQ(ask({0x0au, setting, 0u}), (Bytes{0x0bu, 1u, 0u}));

  g_att_sent.clear();
  ASSERT_TRUE(Peripheral::set_value(*temperature, Bytes{3u, 4u}));
  run();
  ASSERT_EQ(g_att_sent.size(), 1u);
  EXPECT_EQ(g_att_sent[0], (Bytes{0x1bu, value, 0u, 3u, 4u}));
}

TEST_F(Rp2040BlePeripheralTest, TellsTheProgramWhatIsWritten) {
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a56u));
  EXPECT_EQ(ask({0x12u, value, 0u, 1u}), Bytes{0x13u});
  EXPECT_EQ(g_written, std::vector<Bytes>{Bytes{1u}});
  EXPECT_EQ(ask({0x0au, value, 0u}), (Bytes{0x0bu, 1u}));

  auto long_write = Bytes{0x12u, value, 0u};
  long_write.resize(3u + Peripheral::kMaxValueLength + 1u);
  EXPECT_EQ(ask(long_write), (Bytes{0x01u, 0x12u, value, 0u, 0x0du}));  // invalid length
  EXPECT_EQ(g_written.size(), 1u);
}

TEST_F(Rp2040BlePeripheralTest, TakesNothingMoreOnceItRuns) {
  EXPECT_FALSE(Peripheral::add_service(0x180fu));
  EXPECT_FALSE(Peripheral::add_characteristic(0x2a19u, {.read = true}, Bytes{1u}));
  EXPECT_FALSE(Peripheral::start(Bytes{}));
  EXPECT_FALSE(Peripheral::init("again"));
  EXPECT_FALSE(Peripheral::set_value(*temperature, Bytes(Peripheral::kMaxValueLength + 1u)));
}

TEST_F(Rp2040BlePeripheralTest, RefusesPairingAndGoesOnAnswering) {
  g_att_sent.clear();
  request({0x01u, 0x04u, 0u, 0x01u, 16u, 0u, 0u}, 6u);  // a pairing request
  run(20);
  ASSERT_EQ(g_att_sent.size(), 1u);
  EXPECT_EQ(g_att_sent[0][0], 0x05u);  // pairing failed
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a6eu));
  ASSERT_TRUE(Peripheral::set_value(*temperature, Bytes{5u, 6u}));
  EXPECT_EQ(ask({0x0au, value, 0u}), (Bytes{0x0bu, 5u, 6u}));
}

TEST_F(Rp2040BlePeripheralTest, RefusesAWriteInParts) {
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a56u));
  EXPECT_EQ(ask({0x16u, value, 0u, 0u, 0u, 1u}), (Bytes{0x01u, 0x16u, value, 0u, 0x06u}));  // not supported
  EXPECT_TRUE(g_written.empty());
}

TEST_F(Rp2040BlePeripheralTest, RefusesASubscriptionItDoesNotOffer) {
  const auto setting = static_cast<std::uint8_t>(handle_of(0x2a6eu) + 1u);
  EXPECT_EQ(ask({0x12u, setting, 0u, 1u}), (Bytes{0x01u, 0x12u, setting, 0u, 0x0du}));
  EXPECT_EQ(ask({0x12u, setting, 0u, 2u, 0u}), (Bytes{0x01u, 0x12u, setting, 0u, 0x13u}));
  EXPECT_FALSE(Peripheral::subscribed(*temperature));
}

// Last: there is no way back from it.
TEST_F(Rp2040BlePeripheralTest, FailsWhenTheControllerReportsAHardwareError) {
  const auto setting = static_cast<std::uint8_t>(handle_of(0x2a6eu) + 1u);
  EXPECT_EQ(ask({0x12u, setting, 0u, 1u, 0u}), Bytes{0x13u});
  ASSERT_TRUE(Peripheral::subscribed(*temperature));

  event(0x10u, {0x01u});
  run(20);
  EXPECT_EQ(Peripheral::state(), State::Failed);
  EXPECT_FALSE(Peripheral::subscribed(*temperature));
  g_att_sent.clear();
  EXPECT_TRUE(Peripheral::set_value(*temperature, Bytes{7u, 8u}));
  run(20);
  EXPECT_TRUE(g_att_sent.empty());
}

// In a process of its own, as ctest runs it.
TEST(Rp2040BlePeripheralStartTest, FailsIfTheControllerNeverAnswers) {
  if (Peripheral::state() != State::Off) {
    GTEST_SKIP() << "BTstack is set up already";
  }
  g_silent = true;
  ASSERT_TRUE(Peripheral::init("pico"));
  ASSERT_TRUE(Peripheral::start(Bytes{}));
  // A clock near where it wraps around.
  auto now = std::uint32_t{0xfffffc00u};
  Peripheral::poll(now);
  Peripheral::poll(now + 4999u);
  EXPECT_EQ(Peripheral::state(), State::Starting);
  Peripheral::poll(now + 5000u);
  EXPECT_EQ(Peripheral::state(), State::Failed);
}
