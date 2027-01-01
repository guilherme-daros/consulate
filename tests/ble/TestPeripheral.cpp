// The real BTstack with the firmware's configuration. The test is the controller, the phone and the clock.

#include "FakeBleController.hpp"

namespace {

class BlePeripheralTest : public testing::Test {
 protected:
  // BTstack can be set up once in a program.
  static void SetUpTestSuite() {
    ASSERT_TRUE(Peripheral::init(kController, "pico"));
    ASSERT_TRUE(Peripheral::add_service(0x181au));
    temperature = Peripheral::add_characteristic(0x2a6eu, {.read = true, .notify = true}, Bytes{0x34u, 0x0au});
    light = Peripheral::add_characteristic(0x2a56u, {.read = true, .write = true}, Bytes{0u},
                                           [](std::span<const std::uint8_t> value) noexcept {
                                             g_written.emplace_back(value.begin(), value.end());
                                           });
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

}  // namespace

TEST_F(BlePeripheralTest, GivesTheChipItsAddressAndAdvertises) {
  ASSERT_NE(command(0xfc01u), nullptr);
  EXPECT_EQ(*command(0xfc01u), (Bytes{0x04u, 0x02u, 0x01u, 0xc1u, 0xcdu, 0x28u}));
  ASSERT_NE(command(0x2008u), nullptr);
  EXPECT_EQ((Bytes{command(0x2008u)->begin(), command(0x2008u)->begin() + 4}), (Bytes{3u, 2u, 1u, 6u}));
  ASSERT_NE(command(0x200au), nullptr);
  EXPECT_EQ(*command(0x200au), Bytes{1u});
}

TEST_F(BlePeripheralTest, IsReadByAPhone) {
  const auto name = handle_of(0x2a00u);
  ASSERT_NE(name, 0u);
  EXPECT_EQ(ask({0x0au, static_cast<std::uint8_t>(name), 0u}), (Bytes{0x0bu, 'p', 'i', 'c', 'o'}));
  const auto value = handle_of(0x2a6eu);
  ASSERT_NE(value, 0u);
  EXPECT_EQ(ask({0x0au, static_cast<std::uint8_t>(value), 0u}), (Bytes{0x0bu, 0x34u, 0x0au}));
}

TEST_F(BlePeripheralTest, NotifiesOnlyWhoHasSubscribed) {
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

TEST_F(BlePeripheralTest, TellsTheProgramWhatIsWritten) {
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a56u));
  EXPECT_EQ(ask({0x12u, value, 0u, 1u}), Bytes{0x13u});
  EXPECT_EQ(g_written, std::vector<Bytes>{Bytes{1u}});
  EXPECT_EQ(ask({0x0au, value, 0u}), (Bytes{0x0bu, 1u}));

  auto long_write = Bytes{0x12u, value, 0u};
  long_write.resize(3u + Peripheral::kMaxValueLength + 1u);
  EXPECT_EQ(ask(long_write), (Bytes{0x01u, 0x12u, value, 0u, 0x0du}));  // invalid length
  EXPECT_EQ(g_written.size(), 1u);
}

TEST_F(BlePeripheralTest, PollsTheController) {
  g_controller_polls = 0;
  Peripheral::poll(++g_now_ms);
  EXPECT_EQ(g_controller_polls, 1);
}

TEST_F(BlePeripheralTest, TakesNothingMoreOnceItRuns) {
  EXPECT_FALSE(Peripheral::add_service(0x180fu));
  EXPECT_FALSE(Peripheral::add_characteristic(0x2a19u, {.read = true}, Bytes{1u}));
  EXPECT_FALSE(Peripheral::start(Bytes{}));
  EXPECT_FALSE(Peripheral::init(kController, "again"));
  EXPECT_FALSE(Peripheral::set_value(*temperature, Bytes(Peripheral::kMaxValueLength + 1u)));
}

TEST_F(BlePeripheralTest, RefusesPairingAndGoesOnAnswering) {
  g_att_sent.clear();
  request({0x01u, 0x04u, 0u, 0x01u, 16u, 0u, 0u}, 6u);  // a pairing request
  run(20);
  ASSERT_EQ(g_att_sent.size(), 1u);
  EXPECT_EQ(g_att_sent[0][0], 0x05u);  // pairing failed
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a6eu));
  ASSERT_TRUE(Peripheral::set_value(*temperature, Bytes{5u, 6u}));
  EXPECT_EQ(ask({0x0au, value, 0u}), (Bytes{0x0bu, 5u, 6u}));
}

TEST_F(BlePeripheralTest, RefusesAWriteInParts) {
  const auto value = static_cast<std::uint8_t>(handle_of(0x2a56u));
  EXPECT_EQ(ask({0x16u, value, 0u, 0u, 0u, 1u}), (Bytes{0x01u, 0x16u, value, 0u, 0x06u}));  // not supported
  EXPECT_TRUE(g_written.empty());
}

TEST_F(BlePeripheralTest, RefusesASubscriptionItDoesNotOffer) {
  const auto setting = static_cast<std::uint8_t>(handle_of(0x2a6eu) + 1u);
  EXPECT_EQ(ask({0x12u, setting, 0u, 1u}), (Bytes{0x01u, 0x12u, setting, 0u, 0x0du}));
  EXPECT_EQ(ask({0x12u, setting, 0u, 2u, 0u}), (Bytes{0x01u, 0x12u, setting, 0u, 0x13u}));
  EXPECT_FALSE(Peripheral::subscribed(*temperature));
}

// Last: there is no way back from it.
TEST_F(BlePeripheralTest, FailsWhenTheControllerReportsAHardwareError) {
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
TEST(BlePeripheralStartTest, FailsIfTheControllerNeverAnswers) {
  if (Peripheral::state() != State::Off) {
    GTEST_SKIP() << "BTstack is set up already";
  }
  g_silent = true;
  ASSERT_TRUE(Peripheral::init(kController, "pico"));
  ASSERT_TRUE(Peripheral::start(Bytes{}));
  // A clock near where it wraps around.
  auto now = std::uint32_t{0xfffffc00u};
  Peripheral::poll(now);
  Peripheral::poll(now + 4999u);
  EXPECT_EQ(Peripheral::state(), State::Starting);
  Peripheral::poll(now + 5000u);
  EXPECT_EQ(Peripheral::state(), State::Failed);
}
