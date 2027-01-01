// ble::Central and the real BTstack, against a fake controller that plays a device: its advertisements and its
// GATT server.

#include "FakeBleController.hpp"
#include "ble/Central.hpp"

namespace {

using ble::Central;
using ble::Pairing;
using Phase = Central::State;

std::vector<std::pair<std::size_t, Bytes>> g_values;
Bytes g_requests;  // the opcode of each ATT request that the device got
bool g_refuses_discovery = false;

void on_value(std::size_t n, std::span<const std::uint8_t> value) noexcept {
  g_values.emplace_back(n, Bytes{value.begin(), value.end()});
}

// The address that a test sees is 28:cd:c1:04:02:04; on the air it goes last byte first.
const auto kAddress = Bytes{0x04u, 0x02u, 0x04u, 0xc1u, 0xcdu, 0x28u};

void advertise(const Bytes& data, std::uint8_t type = 0u) {
  auto parameters = Bytes{0x02u, 1u, type, 0u};
  append(parameters, kAddress);
  parameters.push_back(static_cast<std::uint8_t>(data.size()));
  append(parameters, data);
  parameters.push_back(0xc4u);  // -60 dBm
  event(0x3eu, parameters);
}

void connected(std::uint8_t status = 0u) {
  auto parameters = Bytes{0x01u, status, 0x40u, 0x00u, 0x00u, 0x00u};  // we are the central
  append(parameters, kAddress);
  append(parameters, {0x18u, 0u, 0u, 0u, 0x48u, 0u, 0u});
  event(0x3eu, parameters);
}

// The device: a temperature (service 181a: 2a6e at handle 3, its CCCD at 4) and a light (service 1815: 2a56 at handle
// 7, which takes writes and refuses reads until paired).
Bytes serve(const Bytes& pdu) {
  const auto opcode = pdu.at(0);
  const auto first = static_cast<std::uint16_t>(pdu.size() >= 3u ? pdu[1] | (pdu[2] << 8u) : 0u);
  const auto none = Bytes{0x01u, opcode, pdu.size() >= 3u ? pdu[1] : std::uint8_t{0u}, 0u, 0x0au};
  switch (opcode) {
    case 0x02u:  // exchange MTU
      return {0x03u, 23u, 0u};
    case 0x10u:  // the services
      if (g_refuses_discovery) {
        return {0x01u, opcode, 1u, 0u, 0x0eu};
      }
      if (first <= 1u) {
        return {0x11u, 6u, 1u, 0u, 4u, 0u, 0x1au, 0x18u, 5u, 0u, 7u, 0u, 0x15u, 0x18u};
      }
      return none;
    case 0x04u:  // the descriptors
      if (first <= 4u) {
        return {0x05u, 1u, 4u, 0u, 0x02u, 0x29u};
      }
      return none;
    case 0x08u: {
      const auto type = static_cast<std::uint16_t>(pdu.at(5) | (pdu.at(6) << 8u));
      if (type == 0x2803u && first <= 2u) {
        return {0x09u, 7u, 2u, 0u, 0x12u, 3u, 0u, 0x6eu, 0x2au};
      }
      if (type == 0x2803u && first >= 5u && first <= 6u) {
        return {0x09u, 7u, 6u, 0u, 0x0au, 7u, 0u, 0x56u, 0x2au};
      }
      return none;
    }
    case 0x0au:  // read
      if (first == 3u) {
        return {0x0bu, 0x34u, 0x08u};
      }
      return {0x01u, opcode, pdu[1], 0u, 0x05u};  // insufficient authentication
    case 0x12u:                                   // write
      return {0x13u};
    default:
      return none;
  }
}

// Runs, and answers what the central asks, until it asks no more.
void exchange() {
  for (auto i = 0; i < 40; ++i) {
    run(10);
    const auto sent = std::exchange(g_att_sent, {});
    if (sent.empty()) {
      return;
    }
    for (const auto& pdu : sent) {
      g_requests.push_back(pdu.at(0));
      request(serve(pdu));
    }
  }
}

class BleCentralTest : public testing::Test {
 protected:
  static void SetUpTestSuite() {
    g_poll = &Central::poll;
    static constexpr auto kTooShort = [] {
      auto controller = kController;
      controller.max_send_length = 254u;  // one less than BTstack's longest
      return controller;
    }();
    ASSERT_FALSE(Central::init(kTooShort, "pico"));
    ASSERT_TRUE(Central::init(kController, "pico"));  // the refusal has left nothing behind
    Central::on_value(on_value);
    ASSERT_TRUE(Central::allow_pairing(Pairing::Passkey));
    ASSERT_TRUE(Central::start());
    ASSERT_EQ(Central::state(), Phase::Starting);
    ASSERT_FALSE(Central::scan());
    run();
    ASSERT_EQ(Central::state(), Phase::Idle);
  }
  void SetUp() override {
    g_commands.clear();
    g_requests.clear();
    g_values.clear();
    g_refuses_discovery = false;
  }
  void TearDown() override {
    if (Central::state() == Phase::Connected) {
      disconnect();
      run();
    }
    Central::stop_scan();
    run();
    EXPECT_EQ(Central::state(), Phase::Idle);
    EXPECT_TRUE(Central::characteristics().empty());
    EXPECT_FALSE(Central::busy());
  }

  static Central::Device found() {
    EXPECT_TRUE(Central::scan());
    run();
    advertise({2u, 0x01u, 0x06u, 3u, 0x03u, 0x1au, 0x18u});
    advertise({5u, 0x09u, 'd', 'e', 's', 'k'}, 4u);  // the answer to the scan
    run();
    return Central::devices().empty() ? Central::Device{} : Central::devices().front();
  }

  static void connect_to_it() {
    ASSERT_TRUE(Central::connect(found()));
    run();
    connected();
    exchange();
    ASSERT_EQ(Central::state(), Phase::Connected);
  }
};

TEST_F(BleCentralTest, ListsADeviceOnceWithWhatItAdvertises) {
  const auto device = found();

  ASSERT_EQ(Central::devices().size(), 1u);
  EXPECT_EQ(device.address, (std::array<std::uint8_t, 6>{0x28, 0xcd, 0xc1, 0x04, 0x02, 0x04}));
  EXPECT_FALSE(device.random_address);
  EXPECT_EQ(device.name(), "desk");
  EXPECT_EQ(device.rssi, -60);
  EXPECT_TRUE(device.offers(0x181au));
  EXPECT_FALSE(device.offers(0x1815u));
  EXPECT_NE(command(0x200cu), nullptr);  // the scan was switched on
}

TEST_F(BleCentralTest, TakesTheLongestNameAndAMalformedAdvertisement) {
  ASSERT_TRUE(Central::scan());
  run();
  auto long_name = Bytes{30u, 0x09u};  // all that fits in the 31 bytes of an advertisement
  long_name.insert(long_name.end(), Central::kMaxNameLength, 'x');
  advertise(long_name);
  advertise({9u, 0x09u, 'a'});  // says more than it has
  run();

  ASSERT_EQ(Central::devices().size(), 1u);
  EXPECT_EQ(Central::devices().front().name().size(), Central::kMaxNameLength);
}

TEST_F(BleCentralTest, FindsTheCharacteristicsOfEveryService) {
  connect_to_it();

  const auto found_ones = Central::characteristics();
  ASSERT_EQ(found_ones.size(), 2u);
  EXPECT_FALSE(Central::truncated());
  EXPECT_EQ(found_ones[0].service, 0x181au);
  EXPECT_EQ(found_ones[0].uuid, 0x2a6eu);
  EXPECT_TRUE(found_ones[0].read);
  EXPECT_TRUE(found_ones[0].notify);
  EXPECT_FALSE(found_ones[0].write);
  EXPECT_EQ(found_ones[1].service, 0x1815u);
  EXPECT_EQ(found_ones[1].uuid, 0x2a56u);
  EXPECT_TRUE(found_ones[1].write);
}

TEST_F(BleCentralTest, ReadsWritesAndIsToldOfChanges) {
  connect_to_it();

  ASSERT_TRUE(Central::read(0u));
  EXPECT_TRUE(Central::busy());
  EXPECT_FALSE(Central::read(0u));  // one at a time
  exchange();
  EXPECT_FALSE(Central::busy());
  EXPECT_EQ(Central::error(), 0u);
  ASSERT_EQ(g_values.size(), 1u);
  EXPECT_EQ(g_values[0], (std::pair<std::size_t, Bytes>{0u, {0x34u, 0x08u}}));

  ASSERT_TRUE(Central::write(1u, Bytes{1u}));
  exchange();
  EXPECT_EQ(Central::error(), 0u);
  EXPECT_EQ(g_requests.back(), 0x12u);

  ASSERT_TRUE(Central::subscribe(0u));
  exchange();
  EXPECT_EQ(Central::error(), 0u);
  request({0x1bu, 3u, 0u, 0x35u, 0x08u});  // a notification
  run();
  ASSERT_EQ(g_values.size(), 2u);
  EXPECT_EQ(g_values[1], (std::pair<std::size_t, Bytes>{0u, {0x35u, 0x08u}}));
}

TEST_F(BleCentralTest, SaysWhyARequestWasRefused) {
  connect_to_it();

  ASSERT_TRUE(Central::read(1u));
  exchange();

  EXPECT_FALSE(Central::busy());
  EXPECT_EQ(Central::error(), 0x05u);
  EXPECT_TRUE(g_values.empty());
}

TEST_F(BleCentralTest, RefusesWhatACharacteristicDoesNotAllow) {
  connect_to_it();

  EXPECT_FALSE(Central::write(0u, Bytes{1u}));
  EXPECT_FALSE(Central::subscribe(1u));
  EXPECT_FALSE(Central::read(2u));
  EXPECT_FALSE(Central::write(1u, Bytes(Central::kMaxWriteLength + 1u)));
  EXPECT_FALSE(Central::scan());  // not while connected
}

TEST_F(BleCentralTest, AsksToPairWithSecureConnectionsAndAKeyboard) {
  connect_to_it();
  g_att_sent.clear();

  ASSERT_TRUE(Central::pair());
  EXPECT_TRUE(Central::pairing());
  EXPECT_FALSE(Central::pair());
  run();

  // A pairing request: keyboard only; bonding, protection from a man in the middle, Secure Connections.
  ASSERT_EQ(g_att_sent.size(), 1u);
  EXPECT_EQ(g_att_sent[0].at(0), 0x01u);
  EXPECT_EQ(g_att_sent[0].at(1), 0x02u);
  EXPECT_EQ(g_att_sent[0].at(3) & 0x0du, 0x0du);
  EXPECT_FALSE(Central::passkey_wanted());
  EXPECT_FALSE(Central::enter_passkey(123456u));
}

TEST_F(BleCentralTest, DisconnectsADeviceThatDoesNotListItsServices) {
  g_refuses_discovery = true;
  ASSERT_TRUE(Central::connect(found()));
  run();
  connected();
  exchange();

  EXPECT_NE(command(0x0406u), nullptr);
  EXPECT_NE(Central::state(), Phase::Connected);
  disconnect();
  run();
}

TEST_F(BleCentralTest, DisconnectsAfterARequestThatNobodyAnswered) {
  connect_to_it();
  ASSERT_TRUE(Central::read(0u));
  run();
  g_commands.clear();
  g_now_ms += 30'000u;
  run();

  EXPECT_EQ(Central::error(), 0x7fu);
  EXPECT_NE(command(0x0406u), nullptr);
  disconnect();
  run();
}

TEST_F(BleCentralTest, DisconnectsAfterAPairingThatNobodyAnswered) {
  connect_to_it();
  ASSERT_TRUE(Central::pair());
  run();
  g_commands.clear();
  g_now_ms += 30'000u;
  run();

  EXPECT_FALSE(Central::pairing());
  EXPECT_NE(command(0x0406u), nullptr);
  disconnect();
  run();
}

TEST_F(BleCentralTest, DoesNotPairBecauseTheDeviceAsks) {
  connect_to_it();
  g_att_sent.clear();
  request({0x0bu, 0x0du}, 6u);  // a security request
  run();

  EXPECT_TRUE(g_att_sent.empty());
  EXPECT_FALSE(Central::passkey_wanted());
}

// BTstack has not sent the request yet, so it reports the end from inside the call.
TEST_F(BleCentralTest, CancelsAConnectionThatWasNotAskedForYet) {
  ASSERT_TRUE(Central::connect(found()));
  EXPECT_EQ(command(0x200du), nullptr);
  ASSERT_EQ(Central::state(), Phase::Connecting);
  Central::disconnect();

  EXPECT_EQ(Central::state(), Phase::Idle);
  EXPECT_TRUE(Central::scan());
}

TEST_F(BleCentralTest, ALostConnectionEndsTheRequestAndThePairing) {
  connect_to_it();
  ASSERT_TRUE(Central::read(0u));
  ASSERT_TRUE(Central::pair());
  disconnect();
  run();

  EXPECT_EQ(Central::state(), Phase::Idle);
  EXPECT_FALSE(Central::busy());
  EXPECT_FALSE(Central::pairing());

  connect_to_it();
  EXPECT_TRUE(Central::read(0u));
  EXPECT_TRUE(Central::pair());
}

// BTstack reports the end of a request once more for an answer about descriptors, even if none is running.
TEST_F(BleCentralTest, AnAnswerThatComesTooLateDoesNotHideTheTimeout) {
  connect_to_it();
  ASSERT_TRUE(Central::subscribe(0u));
  run();
  g_now_ms += 30'000u;
  run();
  ASSERT_EQ(Central::error(), 0x7fu);
  request({0x05u, 1u, 4u, 0u, 0x02u, 0x29u});
  run();

  EXPECT_EQ(Central::error(), 0x7fu);
}

TEST_F(BleCentralTest, GivesUpOnADeviceThatDoesNotAnswer) {
  ASSERT_TRUE(Central::connect(found()));
  run();
  EXPECT_EQ(Central::state(), Phase::Connecting);
  g_now_ms += 10'000u;
  run();
  EXPECT_NE(command(0x200eu), nullptr);  // the attempt is cancelled
  connected(0x02u);
  run();

  EXPECT_EQ(Central::state(), Phase::Idle);
}

// A program that has bonds from before a reset: with the device, and with one that hides behind changing addresses.
// Each test needs a BTstack that nobody has set up yet, so a process of its own, as CTest gives it.
class BleCentralWithABondTest : public testing::Test {
 protected:
  static constexpr auto kKey = std::uint8_t{0x5au};
  static constexpr auto kHiddenKey = std::uint8_t{0x6bu};
  static constexpr auto kDisconnect = std::uint16_t{0x0406u};
  static constexpr auto kStartEncryption = std::uint16_t{0x2019u};

  void SetUp() override {
    static constexpr auto kStorage = ble::BondStorage{
        .load =
            [](std::span<std::uint8_t, ble::BondStorage::kSize> bytes) noexcept {
              std::ranges::fill(bytes, std::uint8_t{0u});
              bytes[0] = 2u;  // as Stack.cpp writes them
              std::copy(kAddress.rbegin(), kAddress.rend(), bytes.begin() + 2);
              std::fill_n(bytes.begin() + 24, 16u, kKey);
              bytes[40] = 1u;                                    // made with a passkey
              std::fill_n(bytes.begin() + 42, 6u, 0x77u);        // the other one's address,
              std::fill_n(bytes.begin() + 48, 16u, 0x33u);       // the key to recognise it by,
              std::fill_n(bytes.begin() + 64, 16u, kHiddenKey);  // and the one for the link
              bytes[80] = 1u;
              return true;
            },
        .save =
            [](std::span<const std::uint8_t, ble::BondStorage::kSize>) noexcept {
              return true;
            },
        .erase =
            []() noexcept {
              return true;
            },
    };
    g_poll = &Central::poll;
    if (!Central::init(kController, "pico")) {
      GTEST_SKIP() << "BTstack is set up already";
    }
    ASSERT_TRUE(Central::allow_pairing(Pairing::Passkey));
    ASSERT_TRUE(Central::keep_bonds(kStorage));
    ASSERT_TRUE(Central::start());
    run();
    ASSERT_EQ(Central::bond_count(), 2u);
    ASSERT_TRUE(Central::scan());
    run();
    advertise({2u, 0x01u, 0x06u});
    run();
    ASSERT_TRUE(Central::connect(Central::devices().front()));
    run();
  }

  // From a private address that the controller's answer to "encrypt this", all zeros, makes the hidden device's.
  static void connected_hidden(std::uint8_t lowest = 0u) {
    event(0x3eu, {0x01u, 0u, 0x40u, 0x00u, 0x00u, 0x01u, lowest, 0u, 0u, 0x11u, 0x22u, 0x40u, 0x18u, 0u, 0u, 0u, 0x48u,
                  0u, 0u});
  }
  static void encryption_changed(std::uint8_t status) {
    event(0x08u, {status, 0x40u, 0x00u, status == 0u ? std::uint8_t{1u} : std::uint8_t{0u}});
  }
  static Bytes key_used() {
    const auto* const encrypt = command(kStartEncryption);
    return encrypt == nullptr ? Bytes{} : Bytes(encrypt->end() - 16, encrypt->end());
  }
  static void expect_to_hang_up() {
    ASSERT_EQ(command(kDisconnect), nullptr);
    g_now_ms += 10'000u;
    run();
    EXPECT_NE(command(kDisconnect), nullptr);
    disconnect();
    run();
    EXPECT_EQ(Central::state(), Phase::Idle);
    EXPECT_FALSE(Central::busy());
  }
};

TEST_F(BleCentralWithABondTest, EncryptsBeforeItAsksForAnything) {
  connected();
  run();
  EXPECT_EQ(key_used(), Bytes(16u, kKey));
  EXPECT_TRUE(g_att_sent.empty());
  EXPECT_EQ(Central::state(), Phase::Discovering);
  EXPECT_TRUE(Central::busy());
  EXPECT_FALSE(Central::pair());  // the link may be encrypted in a moment

  encryption_changed(0u);
  exchange();
  EXPECT_EQ(Central::state(), Phase::Connected);
  EXPECT_EQ(Central::characteristics().size(), 2u);
  EXPECT_TRUE(Central::encrypted());
  EXPECT_FALSE(Central::lost_bond());
  EXPECT_TRUE(Central::subscribe(0u));
  exchange();
  g_now_ms += 30'000u;  // no timer is left over
  run();
  EXPECT_EQ(command(kDisconnect), nullptr);
}

TEST_F(BleCentralWithABondTest, RecognisesADeviceThatHidesItsAddress) {
  connected_hidden();
  run();
  EXPECT_EQ(key_used(), Bytes(16u, kHiddenKey));
  encryption_changed(0u);
  exchange();
  EXPECT_EQ(Central::state(), Phase::Connected);
}

TEST_F(BleCentralWithABondTest, AsksAStrangerThatHidesItsAddressAtOnce) {
  connected_hidden(1u);  // an address that no key makes
  exchange();
  EXPECT_EQ(command(kStartEncryption), nullptr);
  EXPECT_EQ(Central::state(), Phase::Connected);
  EXPECT_FALSE(Central::lost_bond());
}

TEST_F(BleCentralWithABondTest, PairsAgainWithADeviceThatHasForgottenTheBond) {
  connected();
  run();
  encryption_changed(0x06u);  // it has no key
  exchange();
  ASSERT_EQ(Central::state(), Phase::Connected);
  EXPECT_FALSE(Central::encrypted());
  EXPECT_TRUE(Central::lost_bond());
  EXPECT_FALSE(Central::subscribe(0u));  // BTstack would drop what comes
  EXPECT_TRUE(Central::read(0u));
  exchange();

  ASSERT_TRUE(Central::pair());
  run();
  ASSERT_EQ(g_att_sent.size(), 1u);
  EXPECT_EQ(g_att_sent[0].at(0), 0x01u);  // a pairing request
}

TEST_F(BleCentralWithABondTest, HangsUpIfTheEndOfTheEncryptionIsNotReported) {
  connected();
  run();
  ASSERT_NE(command(kStartEncryption), nullptr);
  auto unexpected = Bytes(17u);
  unexpected[0] = 0x04u;  // a part of a pairing, which makes the security manager forget what it was doing
  request(unexpected, 6u);
  run();
  encryption_changed(0u);
  run();
  expect_to_hang_up();
}

TEST_F(BleCentralWithABondTest, HangsUpIfTheEncryptionIsNeverStarted) {
  connected_hidden();
  request({0x0bu, 0x01u}, 6u);  // asks for less than is allowed here, while it is being recognised
  run();
  ASSERT_EQ(command(kStartEncryption), nullptr);
  expect_to_hang_up();
}

TEST_F(BleCentralWithABondTest, TheNextAttemptHasItsFullTimeAfterOneThatEndedInTheMiddle) {
  constexpr auto kCancel = std::uint16_t{0x200eu};
  connected();
  run();
  ASSERT_EQ(Central::state(), Phase::Discovering);
  disconnect();
  run();
  g_now_ms += 6'000u;
  run(1);
  ASSERT_TRUE(Central::connect(Central::devices().front()));
  run();
  g_commands.clear();
  g_now_ms += 5'000u;  // the first one's time is over
  run();
  EXPECT_EQ(Central::state(), Phase::Connecting);
  EXPECT_EQ(command(kCancel), nullptr);
  g_now_ms += 5'000u;
  run();
  EXPECT_NE(command(kCancel), nullptr);
}

TEST_F(BleCentralWithABondTest, AConnectionThatEndsWhileItIsLookedUpLeavesItIdle) {
  g_silent = true;  // the lookup waits for the controller
  connected_hidden();
  run();
  ASSERT_EQ(Central::state(), Phase::Discovering);
  disconnect();
  run();
  EXPECT_EQ(Central::state(), Phase::Idle);
  EXPECT_FALSE(Central::busy());
}

}  // namespace
