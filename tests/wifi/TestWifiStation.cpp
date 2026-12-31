#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "wifi/Station.hpp"

namespace {

using wifi::Error;
using wifi::JoinStatus;

struct FakeRadio {
  static inline JoinStatus status = JoinStatus::Idle;
  static inline bool takes_join = true;
  static inline std::vector<std::string> calls;

  static std::expected<void, Error> join(std::string_view ssid, std::string_view password,
                                         wifi::Protection protection) noexcept {
    calls.push_back("join " + std::string{ssid} + "/" + std::string{password} +
                    (protection == wifi::Protection::Wpa3 ? " WPA3" : ""));
    if (!takes_join) {
      return std::unexpected(Error::Timeout);
    }
    status = JoinStatus::Joining;
    return {};
  }
  static void leave() noexcept {
    calls.push_back("leave");
    status = JoinStatus::Idle;
  }
  static JoinStatus join_status() noexcept { return status; }
};

using Station = wifi::Station<FakeRadio>;
using State = Station::State;
using Calls = std::vector<std::string>;

class WifiStationTest : public testing::Test {
 protected:
  void SetUp() override {
    FakeRadio::status = JoinStatus::Idle;
    FakeRadio::takes_join = true;
    FakeRadio::calls.clear();
  }

  void join() {
    ASSERT_TRUE(station.connect("home", "password", 0u));
    station.update(0u);
    FakeRadio::status = JoinStatus::Joined;
    station.update(1u);
    ASSERT_EQ(station.state(), State::Joined);
    FakeRadio::calls.clear();
  }

  Station station{};
};

}  // namespace

TEST_F(WifiStationTest, JoinsAtOnceAndStays) {
  station.update(0u);
  EXPECT_TRUE(FakeRadio::calls.empty());
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  EXPECT_EQ(station.state(), State::Joining);
  FakeRadio::status = JoinStatus::Joined;
  station.update(1u);
  station.update(Station::kJoinTimeoutUs * 2u);
  EXPECT_EQ(station.state(), State::Joined);
  EXPECT_EQ(FakeRadio::calls, (Calls{"join home/password"}));
}

TEST_F(WifiStationTest, SaysThatTheNetworkIsMissingAlsoIfTheTimeEndsWhileItAsksAgain) {
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  FakeRadio::status = JoinStatus::NetworkNotFound;
  station.update(1u);  // asks again
  ASSERT_EQ(FakeRadio::status, JoinStatus::Joining);
  station.update(Station::kJoinTimeoutUs);
  EXPECT_EQ(station.failure(), JoinStatus::NetworkNotFound);

  station.update(Station::kJoinTimeoutUs + Station::kRetryDelayUs);  // the next try finds it, and gets no further
  station.update(2u * Station::kJoinTimeoutUs + Station::kRetryDelayUs);
  EXPECT_EQ(station.failure(), JoinStatus::Failed);
}

TEST_F(WifiStationTest, DoesNotCallANetworkMissingThatDroppedIt) {
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  FakeRadio::status = JoinStatus::NetworkNotFound;
  station.update(1u);  // asks again
  FakeRadio::status = JoinStatus::Idle;
  station.update(2u);
  EXPECT_EQ(station.failure(), JoinStatus::Failed);
}

TEST_F(WifiStationTest, KeepsToWpa3WhenItTriesAgain) {
  ASSERT_TRUE(station.connect("home", "password", 0u, wifi::Protection::Wpa3));
  station.update(0u);
  FakeRadio::status = JoinStatus::Failed;
  station.update(1u);
  station.update(1u + Station::kRetryDelayUs);
  EXPECT_EQ(FakeRadio::calls, (Calls{"join home/password WPA3", "leave", "join home/password WPA3"}));

  ASSERT_TRUE(station.connect("cafe", "password", 0u));  // and the next network starts anew
  station.update(Station::kLeaveDelayUs);
  EXPECT_EQ(FakeRadio::calls.back(), "join cafe/password");
}

TEST_F(WifiStationTest, SaysWhyItFailedAndTriesAgainLater) {
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  FakeRadio::status = JoinStatus::WrongPassword;
  station.update(10u);
  EXPECT_EQ(station.state(), State::Waiting);
  EXPECT_EQ(station.failure(), JoinStatus::WrongPassword);
  station.update(9u + Station::kRetryDelayUs);
  EXPECT_EQ(station.state(), State::Waiting);
  station.update(10u + Station::kRetryDelayUs);
  EXPECT_EQ(station.state(), State::Joining);
  EXPECT_EQ(station.failure(), JoinStatus::WrongPassword);  // until it works
  FakeRadio::status = JoinStatus::Joined;
  station.update(11u + Station::kRetryDelayUs);
  EXPECT_EQ(station.failure(), JoinStatus::Idle);
  EXPECT_EQ(FakeRadio::calls, (Calls{"join home/password", "leave", "join home/password"}));
}

TEST_F(WifiStationTest, AnAccessPointThatDoesNotAnswerIsReported) {
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  FakeRadio::status = JoinStatus::NoAnswer;
  station.update(1u);
  EXPECT_EQ(station.state(), State::Waiting);
  EXPECT_EQ(station.failure(), JoinStatus::NoAnswer);
}

TEST_F(WifiStationTest, ANetworkNotFoundIsAskedForAgainAtOnce) {
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  FakeRadio::status = JoinStatus::NetworkNotFound;
  station.update(1'000'000u);
  EXPECT_EQ(station.state(), State::Joining);
  EXPECT_EQ(station.failure(), JoinStatus::Idle);
  EXPECT_EQ(FakeRadio::calls, (Calls{"join home/password", "join home/password"}));
  FakeRadio::status = JoinStatus::Joined;
  station.update(2'000'000u);
  EXPECT_EQ(station.state(), State::Joined);
}

TEST_F(WifiStationTest, ANetworkThatIsNeverFoundIsReported) {
  ASSERT_TRUE(station.connect("home", "password", 0u));
  station.update(0u);
  for (auto now = std::uint64_t{0u}; now < Station::kJoinTimeoutUs; now += 1'000'000u) {
    FakeRadio::status = JoinStatus::NetworkNotFound;
    station.update(now);
    ASSERT_EQ(station.state(), State::Joining);
  }
  FakeRadio::status = JoinStatus::NetworkNotFound;
  station.update(Station::kJoinTimeoutUs);
  EXPECT_EQ(station.state(), State::Waiting);
  EXPECT_EQ(station.failure(), JoinStatus::NetworkNotFound);
}

TEST_F(WifiStationTest, GivesUpOnAJoinThatNeverEnds) {
  ASSERT_TRUE(station.connect("home", "", 0u));
  station.update(0u);
  station.update(Station::kJoinTimeoutUs - 1u);
  EXPECT_EQ(station.state(), State::Joining);
  station.update(Station::kJoinTimeoutUs);
  EXPECT_EQ(station.state(), State::Waiting);
  EXPECT_EQ(station.failure(), JoinStatus::Failed);
}

TEST_F(WifiStationTest, ARequestTheChipDoesNotTakeIsTriedAgain) {
  FakeRadio::takes_join = false;
  ASSERT_TRUE(station.connect("home", "", 0u));
  station.update(0u);
  EXPECT_EQ(station.state(), State::Waiting);
  EXPECT_EQ(station.failure(), JoinStatus::Failed);
  FakeRadio::takes_join = true;
  station.update(Station::kRetryDelayUs);
  EXPECT_EQ(station.state(), State::Joining);
}

TEST_F(WifiStationTest, JoinsAgainWhenTheNetworkIsLost) {
  join();
  FakeRadio::status = JoinStatus::Idle;
  station.update(100u);
  EXPECT_EQ(station.state(), State::Waiting);
  station.update(100u + Station::kLeaveDelayUs);
  EXPECT_EQ(FakeRadio::calls, (Calls{"leave", "join home/password"}));
}

TEST_F(WifiStationTest, AnotherNetworkWaitsForTheFirstToBeLeft) {
  join();
  ASSERT_TRUE(station.connect("cafe", "", 100u));
  station.update(100u);
  EXPECT_EQ(FakeRadio::calls, (Calls{"leave"}));
  station.update(100u + Station::kLeaveDelayUs);
  EXPECT_EQ(FakeRadio::calls, (Calls{"leave", "join cafe/"}));
}

TEST_F(WifiStationTest, ImpossibleCredentialsChangeNothing) {
  join();
  EXPECT_FALSE(station.connect("", "password", 0u));
  EXPECT_FALSE(station.connect(std::string(33u, 'a'), "password", 0u));
  EXPECT_FALSE(station.connect("home", "7 chars", 0u));
  EXPECT_FALSE(station.connect("home", std::string(65u, 'a'), 0u));
  EXPECT_EQ(station.state(), State::Joined);
  EXPECT_EQ(station.ssid(), "home");
  EXPECT_TRUE(FakeRadio::calls.empty());
}

TEST_F(WifiStationTest, ACopyGoesOnByItself) {
  join();
  auto copy = station;
  station.disconnect();
  FakeRadio::status = JoinStatus::Joined;
  copy.update(100u);
  EXPECT_EQ(copy.state(), State::Joined);
  EXPECT_EQ(copy.ssid(), "home");
  EXPECT_EQ(station.state(), State::Off);
}

TEST_F(WifiStationTest, DisconnectStaysOff) {
  join();
  station.disconnect();
  station.update(Station::kRetryDelayUs * 10u);
  EXPECT_EQ(station.state(), State::Off);
  EXPECT_EQ(FakeRadio::calls, (Calls{"leave"}));
}
