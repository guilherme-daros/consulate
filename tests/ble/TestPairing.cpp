// Pairing as far as a test can follow it without a peer's cryptography: what is asked for and refused, and the passkey.
// That the link does get encrypted is tried on a board.

#include "FakeBleController.hpp"

namespace {

// The answer on the pairing channel: the codes of the Security Manager protocol.
constexpr auto kPairingRequest = std::uint8_t{0x01u};
constexpr auto kPairingResponse = std::uint8_t{0x02u};
constexpr auto kPairingFailed = std::uint8_t{0x05u};
constexpr auto kPublicKey = std::uint8_t{0x0cu};

// A phone with a keyboard and a display. `auth` 0x0d: bonding, protection from a man in the middle, Secure Connections.
Bytes pairing_request(std::uint8_t io = 4u, std::uint8_t auth = 0x0du) {
  return {kPairingRequest, io, 0u, auth, 16u, 0u, 0u};
}

// The public half of the key pair that the specification gives for debugging: x, then y, both little endian.
Bytes public_key() {
  auto pdu = Bytes{kPublicKey};
  append(pdu, {0xe6u, 0x9du, 0x35u, 0x0eu, 0x48u, 0x01u, 0x03u, 0xccu, 0xdbu, 0xfdu, 0xf4u,
               0xacu, 0x11u, 0x91u, 0xf4u, 0xefu, 0xb9u, 0xa5u, 0xf9u, 0xe9u, 0xa7u, 0x83u,
               0x2cu, 0x5eu, 0x2cu, 0xbeu, 0x97u, 0xf2u, 0xd2u, 0x03u, 0xb0u, 0x20u});
  append(pdu, {0x8bu, 0xd2u, 0x89u, 0x15u, 0xd0u, 0x8eu, 0x1cu, 0x74u, 0x24u, 0x30u, 0xedu,
               0x8fu, 0xc2u, 0x45u, 0x63u, 0x76u, 0x5cu, 0x15u, 0x52u, 0x5au, 0xbfu, 0x9au,
               0x32u, 0x63u, 0x6du, 0xebu, 0x2au, 0x65u, 0x49u, 0x9cu, 0x80u, 0xdcu});
  return pdu;
}

class BlePairingTest : public testing::Test {
 protected:
  static void SetUpTestSuite() {
    static constexpr auto kWithAddress = [] {
      auto controller = kController;
      controller.set_address_command = 0u;
      return controller;
    }();
    ASSERT_TRUE(Peripheral::init(kWithAddress, "pico"));
    ASSERT_FALSE(Peripheral::add_characteristic(0x2a6eu, {.read = true}, Bytes{}));  // no service yet
    ASSERT_TRUE(Peripheral::add_service(0x1815u));
    ASSERT_FALSE(Peripheral::add_characteristic(0x2a56u, {.read = true, .secure = true}, Bytes{}));  // no pairing
    ASSERT_TRUE(Peripheral::allow_pairing(Peripheral::Pairing::Passkey));
    open = Peripheral::add_characteristic(0x2a6eu, {.read = true}, Bytes{7u});
    secure = Peripheral::add_characteristic(0x2a56u, {.read = true, .write = true, .notify = true, .secure = true},
                                            Bytes{1u});
    ASSERT_TRUE(open && secure);
    ASSERT_TRUE(Peripheral::start(Bytes{2u, 1u, 6u}));
    run();
    ASSERT_EQ(Peripheral::state(), State::Advertising);
    ASSERT_TRUE(std::ranges::none_of(g_all_commands, [](const auto& sent) {
      return sent.first == 0xfc01u;
    }));
    ASSERT_FALSE(Peripheral::allow_pairing(Peripheral::Pairing::Refused));
  }
  void SetUp() override {
    connect();
    run();
  }
  void TearDown() override {
    disconnect();
    run();
    EXPECT_EQ(Peripheral::passkey(), std::nullopt);
  }

  // The answers on the pairing channel; a passkey or a key takes a few rounds.
  static std::vector<Bytes> pair(const Bytes& pdu) {
    g_att_sent.clear();
    request(pdu, 6u);
    run();
    return g_att_sent;
  }

  static inline std::optional<Peripheral::Characteristic> open;
  static inline std::optional<Peripheral::Characteristic> secure;
};

}  // namespace

TEST_F(BlePairingTest, KeepsTheSecureValueFromAnUnpairedPhone) {
  EXPECT_FALSE(Peripheral::encrypted());
  const auto plain = static_cast<std::uint8_t>(handle_of(0x2a6eu));
  EXPECT_EQ(ask({0x0au, plain, 0u}), (Bytes{0x0bu, 7u}));

  auto find = Bytes{0x08u, 0x01u, 0x00u, 0xffu, 0xffu, 0x03u, 0x28u};  // every characteristic declaration
  find[1] = static_cast<std::uint8_t>(plain + 1u);
  const auto declared = ask(find);
  ASSERT_GE(declared.size(), 9u);
  const auto value = declared[5];
  const auto setting = static_cast<std::uint8_t>(value + 1u);
  const auto refused = [](std::uint8_t request_code, std::uint8_t handle) {
    return Bytes{0x01u, request_code, handle, 0u, 0x05u};  // insufficient authentication
  };
  EXPECT_EQ(ask({0x0au, value, 0u}), refused(0x0au, value));
  EXPECT_EQ(ask({0x12u, value, 0u, 0u}), refused(0x12u, value));
  EXPECT_EQ(ask({0x12u, setting, 0u, 1u, 0u}), refused(0x12u, setting));
  EXPECT_FALSE(Peripheral::subscribed(*secure));
}

TEST_F(BlePairingTest, AsksForSecureConnectionsAndAPasskey) {
  const auto response = pair(pairing_request());
  ASSERT_EQ(response.size(), 1u);
  ASSERT_EQ(response[0].size(), 7u);
  EXPECT_EQ(response[0][0], kPairingResponse);
  EXPECT_EQ(response[0][1], 0u);             // shows, and takes no input
  EXPECT_EQ(response[0][3] & 0x0du, 0x0du);  // bonding, protection, Secure Connections

  const auto key = pair(public_key());
  ASSERT_FALSE(key.empty());
  EXPECT_EQ(key[0].size(), 65u);
  EXPECT_EQ(key[0][0], kPublicKey);
  ASSERT_TRUE(Peripheral::passkey());
  EXPECT_LT(*Peripheral::passkey(), 1'000'000u);
}

TEST_F(BlePairingTest, RefusesLegacyPairing) {
  const auto response = pair(pairing_request(4u, 0x05u));
  ASSERT_EQ(response.size(), 1u);
  EXPECT_EQ(response[0][0], kPairingFailed);
}

TEST_F(BlePairingTest, RefusesAPeerThatCannotTakeThePasskey) {
  const auto response = pair(pairing_request(3u));  // no input, no output
  ASSERT_EQ(response.size(), 1u);
  EXPECT_EQ(response[0][0], kPairingFailed);
}

// BTstack would work the key out from what is sent here, with no pairing before it. Its bit 4 says "authenticated".
TEST_F(BlePairingTest, GivesNoKeyToAStrangerWhoAsksAsAfterLegacyPairing) {
  g_commands.clear();
  ask_for_key(0x1234u, {0x1fu, 0u, 0u, 0u, 0u, 0u, 0u, 0u});
  run();
  EXPECT_EQ(command(0x201au), nullptr);  // no key
  EXPECT_NE(command(0x201bu), nullptr);  // refused
}

// The root keys that BTstack has when nobody gives it others are 30..3f and 90..9f.
TEST_F(BlePairingTest, MakesKeysOfItsOwnAtEachStart) {
  auto defaults = 0;
  for (const auto& [opcode, parameters] : g_all_commands) {
    if (opcode == 0x2017u && parameters.size() >= 16u) {  // LE Encrypt: the key, last byte first
      defaults += (parameters[0] == 0x9fu && parameters[15] == 0x90u) ? 1 : 0;
      defaults += (parameters[0] == 0x3fu && parameters[15] == 0x30u) ? 1 : 0;
    }
  }
  EXPECT_NE(std::ranges::find(g_all_commands, 0x2017u,
                              [](const auto& entry) {
                                return entry.first;
                              }),
            g_all_commands.end());
  EXPECT_EQ(defaults, 0);
}
