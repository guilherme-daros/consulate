// Bonds that were kept while the board was off, and which are saved. How one is made takes a peer's cryptography, and
// is tried on a board. Each test needs a BTstack that nobody has set up yet, so a process of its own, as CTest gives
// it.

#include "../../libs/ble/Stack.hpp"
#include "FakeBleController.hpp"

#include "ble/BondStorage.hpp"

// BTstack's ble/le_device_db.h, whose folder the tests do not get.
extern "C" {
int le_device_db_add(int address_type, std::uint8_t* address, std::uint8_t* identity_key);
void le_device_db_encryption_set(int index, std::uint16_t ediv, std::uint8_t* rand, std::uint8_t* link_key,
                                 int key_size, int authenticated, int authorized, int secure_connection);
}

namespace {

using ble::BondStorage;
using ble::Pairing;
using Stored = std::array<std::uint8_t, BondStorage::kSize>;

constexpr auto kKeyGiven = std::uint16_t{0x201au};
constexpr auto kNoKey = std::uint16_t{0x201bu};
constexpr auto kSecure = std::uint16_t{0x2a56u};  // a characteristic for paired phones

struct Bond {
  std::uint8_t last_of_address;  // after 06:05:04:03:02, which is what the phones of these tests have
  std::uint8_t key;              // 16 times; and its inverse is the one that a changing address is recognised by
  bool passkey = true;
  std::uint8_t address_type = 0u;
};

// As Stack.cpp writes them.
Stored block(std::initializer_list<Bond> bonds) {
  auto stored = Stored{};
  for (const auto& bond : bonds) {
    auto* const at = &stored[1u + stored[0]++ * BondStorage::kBytesPerBond];
    std::ranges::copy(Bytes{bond.address_type, 6u, 5u, 4u, 3u, 2u, bond.last_of_address}, at);
    std::fill_n(at + 7, 16u, static_cast<std::uint8_t>(~bond.key));
    std::fill_n(at + 23, 16u, bond.key);
    at[39] = bond.passkey ? 1u : 0u;
  }
  return stored;
}

Stored g_stored{};
bool g_readable = true;
bool g_takes = true;  // what it is asked to save or to erase
std::vector<Stored> g_saved;
int g_erases = 0;

constexpr auto kStorage = BondStorage{
    .load =
        [](std::span<std::uint8_t, BondStorage::kSize> bytes) noexcept {
          std::ranges::copy(g_stored, bytes.begin());
          return g_readable;
        },
    .save =
        [](std::span<const std::uint8_t, BondStorage::kSize> bytes) noexcept {
          std::ranges::copy(bytes, g_saved.emplace_back().begin());
          return g_takes;
        },
    .erase =
        []() noexcept {
          ++g_erases;
          return g_takes;
        },
};

class BleBondsTest : public testing::Test {
 protected:
  void SetUp() override {
    if (ble::stack::initialised()) {
      GTEST_SKIP() << "BTstack is set up already";
    }
  }

  static void start(const Stored& stored, Pairing pairing = Pairing::Passkey) {
    g_stored = stored;
    ASSERT_FALSE(Peripheral::keep_bonds(kStorage));  // not before init()
    ASSERT_TRUE(Peripheral::init(kController, "pico"));
    ASSERT_TRUE(Peripheral::allow_pairing(pairing));
    if (pairing == Pairing::Passkey) {
      ASSERT_TRUE(Peripheral::add_service(0x181au));
      ASSERT_TRUE(Peripheral::add_characteristic(kSecure, {.read = true, .secure = true}, Bytes{42u}));
    }
    ASSERT_TRUE(Peripheral::keep_bonds(kStorage));
    ASSERT_TRUE(Peripheral::start(Bytes{2u, 1u, 6u}));
    ASSERT_FALSE(Peripheral::keep_bonds(kStorage));  // nor after start()
    run();
    ASSERT_EQ(Peripheral::state(), State::Advertising);
  }

  static void connect_from(std::uint8_t last_of_address) {
    disconnect();
    run();
    event(0x3eu, {0x01u, 0u, 0x40u, 0x00u, 0x01u, 0x00u, last_of_address, 2u, 3u, 4u, 5u, 6u, 0x18u, 0u, 0u, 0u, 0x48u,
                  0u, 0u});
    run();
  }

  // The key that the board answers the connected phone with; nothing if it has none for it.
  static Bytes key() {
    g_commands.clear();
    ask_for_key(0u, Bytes(8u));
    run();
    const auto* const given = command(kKeyGiven);
    EXPECT_EQ(given == nullptr, command(kNoKey) != nullptr);
    return given == nullptr ? Bytes{} : Bytes{given->begin() + 2, given->end()};
  }
  static Bytes key_for(std::uint8_t last_of_address) {
    connect_from(last_of_address);
    return key();
  }
};

}  // namespace

TEST_F(BleBondsTest, ABondedPhoneGetsItsKeyAfterAReset) {
  start(block({{1u, 0x5au}, {3u, 0x7cu}}));
  EXPECT_EQ(Peripheral::bond_count(), 2u);
  EXPECT_EQ(key_for(3u), Bytes(16u, 0x7cu));
  EXPECT_EQ(key_for(1u), Bytes(16u, 0x5au));
  // By its type it may be read only over a link that is encrypted with a key of the strongest kind.
  const auto read = Bytes{0x08u, 1u, 0u, 0xffu, 0xffu, static_cast<std::uint8_t>(kSecure), kSecure >> 8u};
  EXPECT_EQ(ask(read), Bytes{});  // waits for that
  event(0x08u, {0u, 0x40u, 0x00u, 1u});
  run();
  EXPECT_TRUE(Peripheral::encrypted());
  ASSERT_EQ(g_att_sent.size(), 1u);
  EXPECT_EQ(g_att_sent[0].at(0), 0x09u);
  EXPECT_EQ(g_att_sent[0].back(), 42u);
  EXPECT_TRUE(g_saved.empty());  // nothing is new
}

TEST_F(BleBondsTest, ABondWithoutAPasskeyIsNotTakenWhereOneIsWanted) {
  start(block({{1u, 0x5au}, {2u, 0x6bu, false}}));
  EXPECT_EQ(Peripheral::bond_count(), 1u);
  EXPECT_EQ(key_for(2u), Bytes{});
}

TEST_F(BleBondsTest, ABondWithoutAPasskeyIsTakenWhereNoneIsWanted) {
  start(block({{2u, 0x6bu, false}}), Pairing::JustWorks);
  EXPECT_EQ(key_for(2u), Bytes(16u, 0x6bu));
}

TEST_F(BleBondsTest, NoneIsTakenWherePairingIsRefused) {
  start(block({{1u, 0x5au}}), Pairing::Refused);
  EXPECT_EQ(Peripheral::bond_count(), 0u);
}

TEST_F(BleBondsTest, AStorageThatCannotBeReadGivesNone) {
  g_readable = false;
  start(block({{1u, 0x5au}}));
  EXPECT_EQ(Peripheral::bond_count(), 0u);
}

TEST_F(BleBondsTest, MoreBondsThanThereCanBeAreNone) {
  auto stored = block({{1u, 0x5au}, {2u, 0x5au}, {3u, 0x5au}, {4u, 0x5au}});
  stored[0] = 5u;
  start(stored);
  EXPECT_EQ(Peripheral::bond_count(), 0u);
}

TEST_F(BleBondsTest, ABondThatCannotHaveBeenSavedIsLeftOut) {
  start(block({{1u, 0u}, {2u, 0x6bu, true, 7u}, {3u, 0x7cu}}));
  EXPECT_EQ(Peripheral::bond_count(), 1u);
  EXPECT_EQ(key_for(3u), Bytes(16u, 0x7cu));
}

TEST_F(BleBondsTest, SavesThemTheOldestFirst) {
  start(block({{1u, 0x5au}, {3u, 0x7cu}}));
  connect_from(1u);
  ble::stack::tidy_bonds(kHandle);  // as after a pairing, which makes this the newest
  EXPECT_TRUE(g_saved.empty());     // not from inside BTstack
  run();
  ASSERT_EQ(g_saved.size(), 1u);
  EXPECT_EQ(g_saved[0], block({{3u, 0x7cu}, {1u, 0x5au}}));
  EXPECT_TRUE(Peripheral::bonds_kept());
}

TEST_F(BleBondsTest, TheOldestLeavesForAFifth) {
  start(block({{1u, 0x11u}, {2u, 0x22u}, {3u, 0x33u}, {4u, 0x44u}}));
  auto address = std::array<std::uint8_t, 6>{6u, 5u, 4u, 3u, 2u, 5u};
  auto none = std::array<std::uint8_t, 16>{};
  auto identity_key = std::array<std::uint8_t, 16>{};
  identity_key.fill(0xaau);
  auto link_key = std::array<std::uint8_t, 16>{};
  link_key.fill(0x55u);
  const auto fifth = le_device_db_add(0, address.data(), identity_key.data());
  ASSERT_GE(fifth, 0);
  le_device_db_encryption_set(fifth, 0u, none.data(), link_key.data(), 16, 1, 0, 1);
  connect_from(5u);
  ble::stack::tidy_bonds(kHandle);
  run();
  ASSERT_EQ(g_saved.size(), 1u);
  EXPECT_EQ(g_saved[0], block({{2u, 0x22u}, {3u, 0x33u}, {4u, 0x44u}, {5u, 0x55u}}));
}

TEST_F(BleBondsTest, SaysSoIfABondWasNotSaved) {
  g_takes = false;
  start(block({{1u, 0x5au}}));
  connect_from(1u);
  ble::stack::tidy_bonds(kHandle);
  run();
  EXPECT_EQ(g_saved.size(), 1u);  // once, and not at every poll
  EXPECT_FALSE(Peripheral::bonds_kept());
  EXPECT_FALSE(Peripheral::forget_bonds());
  EXPECT_TRUE(Peripheral::bonds_kept());  // there is none to keep any more
}

TEST_F(BleBondsTest, ForgettingErasesTheStorageAndNoPhoneGetsAKey) {
  start(block({{1u, 0x5au}, {3u, 0x7cu}}));
  connect_from(1u);
  EXPECT_TRUE(Peripheral::forget_bonds());
  EXPECT_EQ(g_erases, 1);
  EXPECT_EQ(Peripheral::bond_count(), 0u);
  EXPECT_EQ(key(), Bytes{});  // the one that is connected
  EXPECT_EQ(key_for(3u), Bytes{});
  EXPECT_TRUE(g_saved.empty());
}
