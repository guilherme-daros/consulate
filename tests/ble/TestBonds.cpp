// Bonds that were kept while the board was off. How one is made takes a peer's cryptography, and is tried on a board.

#include "FakeBleController.hpp"

#include "ble/BondStorage.hpp"

namespace {

using ble::BondStorage;
using Stored = std::array<std::uint8_t, BondStorage::kSize>;

// One bond, as Stack.cpp writes it. connect()'s phone has the address 06:05:04:03:02:01.
void put(Stored& stored, std::uint8_t last_of_address, std::uint8_t key, bool passkey) {
  auto* const bond = &stored[1u + stored[0]++ * BondStorage::kBytesPerBond];
  const auto address = Bytes{0u, 0x06u, 0x05u, 0x04u, 0x03u, 0x02u, last_of_address};
  std::ranges::copy(address, bond);
  std::fill_n(bond + 23, 16u, key);
  bond[39] = passkey ? 1u : 0u;
}

const auto g_stored = [] {
  auto stored = Stored{};
  put(stored, 0x01u, 0x5au, true);
  put(stored, 0x02u, 0x6bu, false);  // made when the program asked for no passkey
  put(stored, 0x03u, 0x7cu, true);
  return stored;
}();

int g_loads = 0;
int g_saves = 0;
int g_erases = 0;

constexpr auto kStorage = BondStorage{
    .load =
        [](std::span<std::uint8_t, BondStorage::kSize> bytes) noexcept {
          ++g_loads;
          std::ranges::copy(g_stored, bytes.begin());
          return true;
        },
    .save = [](std::span<const std::uint8_t, BondStorage::kSize>) noexcept { ++g_saves; },
    .erase = []() noexcept { ++g_erases; },
};

void connect_from(std::uint8_t last_of_address) {
  event(0x3eu,
        {0x01u, 0u, 0x40u, 0x00u, 0x01u, 0x00u, last_of_address, 2u, 3u, 4u, 5u, 6u, 0x18u, 0u, 0u, 0u, 0x48u, 0u, 0u});
  run();
}

class BleBondsTest : public testing::Test {
 protected:
  static void SetUpTestSuite() {
    EXPECT_FALSE(Peripheral::keep_bonds(kStorage));  // not before init()
    ASSERT_TRUE(Peripheral::init(kController, "pico"));
    ASSERT_TRUE(Peripheral::allow_pairing(Peripheral::Pairing::Passkey));
    ASSERT_TRUE(Peripheral::keep_bonds(kStorage));
    ASSERT_TRUE(Peripheral::start(Bytes{2u, 1u, 6u}));
    EXPECT_EQ(g_loads, 1);
    EXPECT_FALSE(Peripheral::keep_bonds(kStorage));  // nor after start()
    run();
    ASSERT_EQ(Peripheral::state(), State::Advertising);
  }
  void SetUp() override { g_commands.clear(); }
  void TearDown() override {
    disconnect();
    run();
  }

  // The key that the board answers with, last byte first; nothing if it has none for this phone.
  static Bytes key_for(std::uint8_t last_of_address) {
    connect_from(last_of_address);
    g_commands.clear();
    ask_for_key(0u, Bytes(8u));
    run();
    const auto* const answer = command(0x201au);
    EXPECT_EQ(answer == nullptr, command(0x201bu) != nullptr);
    return answer == nullptr ? Bytes{} : Bytes{answer->begin() + 2, answer->end()};
  }
};

}  // namespace

TEST_F(BleBondsTest, ABondedPhoneGetsItsKeyAfterAReset) {
  EXPECT_EQ(Peripheral::bond_count(), 2u);
  EXPECT_EQ(key_for(0x01u), Bytes(16u, 0x5au));
  disconnect();
  run();
  EXPECT_EQ(key_for(0x03u), Bytes(16u, 0x7cu));
  EXPECT_EQ(g_saves, 0);  // nothing is new
}

TEST_F(BleBondsTest, ABondWithoutAPasskeyIsNotTakenWhereOneIsWanted) { EXPECT_EQ(key_for(0x02u), Bytes{}); }

TEST_F(BleBondsTest, ForgettingErasesTheStorageAndNoPhoneGetsAKey) {
  Peripheral::forget_bonds();
  run();
  EXPECT_EQ(g_erases, 1);
  EXPECT_EQ(g_saves, 0);
  EXPECT_EQ(Peripheral::bond_count(), 0u);
  EXPECT_EQ(key_for(0x01u), Bytes{});
}
