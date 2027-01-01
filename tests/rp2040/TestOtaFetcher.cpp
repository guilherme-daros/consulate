#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "rp2040/boot/OtaFetcher.hpp"
#include "rp2040/boot/OtaReceiver.hpp"
#include "rp2040/hal/Flash.hpp"

namespace {

using namespace rp2040::boot;
using namespace rp2040::hal;

#include "TestSignedFixture.inc"

using TestFlash = SimulatedFlash<256u * 1024u>;
using Updater = OtaUpdater<TestFlash>;
using Bytes = std::vector<std::uint8_t>;
constexpr auto kSlots = std::array{Slot{0x10000u, 0x10000u}, Slot{0x20000u, 0x10000u}};
constexpr auto kRunning = static_cast<std::uint32_t>(kFlashXipBase) + 0x10000u;

// A server with a file, and a connection to it that can break.
struct FakeSource {
  Bytes file;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> asked;
  std::optional<std::size_t> breaks_after;  // so many bytes, once
  int refusals = 0;                         // so many times nobody answers
  std::size_t step = 100u;                  // what comes at once
  bool tells_size = true;

  void start(std::uint32_t first, std::uint32_t count, std::uint64_t) {
    asked.emplace_back(first, count);
    at_ = first;
    left_ = count;
    failed_ = refusals > 0;
    refusals -= failed_ ? 1 : 0;
    running_ = true;
  }
  void update(std::uint64_t) {}
  std::size_t read(std::span<std::byte> out, std::uint64_t) {
    if (!running_ || failed_) {
      return 0u;
    }
    auto size = std::min({out.size(), std::size_t{left_}, step});
    if (breaks_after) {
      size = std::min(size, *breaks_after);
      *breaks_after -= size;
      if (*breaks_after == 0u) {
        breaks_after.reset();
        failed_ = true;
      }
    }
    if (at_ + size > file.size()) {
      failed_ = true;
      return 0u;
    }
    std::ranges::copy(std::as_bytes(std::span{file}.subspan(at_, size)), out.begin());
    at_ += static_cast<std::uint32_t>(size);
    left_ -= static_cast<std::uint32_t>(size);
    return size;
  }
  bool finished() const { return running_ && !failed_ && left_ == 0u; }
  std::optional<int> error() const { return failed_ ? std::optional{1} : std::nullopt; }
  std::optional<std::uint32_t> total() const {
    return tells_size ? std::optional{static_cast<std::uint32_t>(file.size())} : std::nullopt;
  }
  void stop() {
    running_ = false;
    failed_ = false;
  }

 private:
  std::uint32_t at_{0u};
  std::uint32_t left_{0u};
  bool failed_{false};
  bool running_{false};
};

using Fetcher = OtaFetcher<Updater, FakeSource, 16u>;

class OtaFetcherTest : public testing::Test {
 protected:
  OtaFetcherTest() {
    source.file.assign(kFixturePrefix.begin(), kFixturePrefix.end());
    source.file.resize(96u);  // with a digest that nobody needs
    source.file.insert(source.file.end(), kFixtureSignature.begin(), kFixtureSignature.end());
    source.file.insert(source.file.end(), kFixtureImage.begin(), kFixtureImage.end());
    for (const auto offset : kFixtureRelocs) {
      for (auto shift = 0u; shift < 32u; shift += 8u) {
        source.file.push_back(static_cast<std::uint8_t>(std::uint32_t{offset} >> shift));
      }
    }
    set_table([](TableRecord& table) {
      EXPECT_EQ(mark_written(table, 0u, 1000u, 0x1234u, 0u, 0xa0a0u), TableError::None);
      EXPECT_EQ(activate(table, 0u, false), TableError::None);
    });
  }

  void set_table(auto change) {
    auto store = SlotTableStore<TestFlash>{flash};
    ASSERT_TRUE(store.load_or_format(kSlots));
    auto next = store.record();
    change(next);
    ASSERT_TRUE(store.commit(next));
  }
  SlotEntry other_slot() {
    auto store = SlotTableStore<TestFlash>{flash};
    EXPECT_TRUE(store.load());
    return store.record().slots[1];
  }

  // Runs the main loop until something is said. Time only passes while the fetcher waits.
  FetchEvent next(std::uint64_t patience_us = 0u) {
    for (auto i = 0; i < 200; ++i) {
      if (const auto event = fetcher.update(now); event != FetchEvent::None) {
        return event;
      }
    }
    if (patience_us != 0u) {
      now += patience_us;
      return next();
    }
    return FetchEvent::None;
  }

  TestFlash flash{};
  Updater updater{flash, kFixtureKey, kRunning};
  FakeSource source{};
  Fetcher fetcher{updater, source};
  std::uint64_t now{1'000u};
};

constexpr auto kImage = static_cast<std::uint32_t>(kFixtureImage.size());
constexpr auto kRelocBytes = static_cast<std::uint32_t>(kFixtureRelocs.size() * 4u);
using Asked = std::vector<std::pair<std::uint32_t, std::uint32_t>>;

}  // namespace

TEST_F(OtaFetcherTest, InstallsWhatTheServerHasAsATrial) {
  EXPECT_EQ(next(), FetchEvent::Installed);
  EXPECT_EQ(source.asked, (Asked{{0u, 160u}, {160u + kImage, kRelocBytes}, {160u, kImage}}));
  EXPECT_EQ(other_slot().state, SlotState::Trial);
  EXPECT_EQ(other_slot().build_id, kFixtureBuildId);
  EXPECT_EQ(next(Fetcher::kPeriodUs), FetchEvent::None);  // nothing until the restart
}

TEST_F(OtaFetcherTest, LeavesAloneWhatRunsAlreadyAndLooksAgainLater) {
  set_table([](TableRecord& table) {
    table.slots[0].build_id = kFixtureBuildId;
  });
  EXPECT_EQ(next(), FetchEvent::UpToDate);
  EXPECT_EQ(source.asked.size(), 1u);
  EXPECT_EQ(next(Fetcher::kPeriodUs - 1u), FetchEvent::None);
  EXPECT_EQ(next(1u), FetchEvent::UpToDate);
  fetcher.check(now);  // or when asked to
  EXPECT_EQ(next(), FetchEvent::UpToDate);
  EXPECT_EQ(other_slot().state, SlotState::Empty);
}

TEST_F(OtaFetcherTest, DoesNotTakeAgainWhatFailed) {
  set_table([](TableRecord& table) {
    EXPECT_EQ(mark_written(table, 1u, kImage, 0x1234u, 0u, kFixtureBuildId), TableError::None);
    table.slots[1].state = SlotState::Bad;
  });
  EXPECT_EQ(next(), FetchEvent::FailedBefore);
  EXPECT_EQ(source.asked.size(), 1u);
  set_table([](TableRecord& table) {
    table.slots[1].state = SlotState::Written;
  });  // only left
  fetcher.check(now);
  EXPECT_EQ(next(), FetchEvent::Installed);
}

TEST_F(OtaFetcherTest, GoesOnWhereTheConnectionBroke) {
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  EXPECT_TRUE(fetcher.receiving());
  EXPECT_EQ(fetcher.retry_us(), Fetcher::kFirstDelayUs);
  EXPECT_EQ(next(Fetcher::kFirstDelayUs - 1u), FetchEvent::None);
  EXPECT_EQ(next(1u), FetchEvent::Installed);
  EXPECT_EQ(source.asked.back(), (std::pair{160u + 333u, kImage - 333u}));
}

TEST_F(OtaFetcherTest, GoesOnWithTheOffsetsToo) {
  source.breaks_after = 160u + 9u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Installed);
  EXPECT_EQ(source.asked[2], (std::pair{160u + kImage + 9u, kRelocBytes - 9u}));
}

TEST_F(OtaFetcherTest, WaitsLongerEachTimeAndGivesUpForAnHour) {
  source.refusals = 1000;
  auto delay = Fetcher::kFirstDelayUs;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  for (auto tries = 2u; tries < Fetcher::kMaxTries; ++tries) {
    EXPECT_EQ(fetcher.retry_us(), delay);
    EXPECT_EQ(next(delay - 1u), FetchEvent::None);
    EXPECT_EQ(next(1u), FetchEvent::Retrying);
    delay = std::min(2u * delay, Fetcher::kLongestDelayUs);
  }
  EXPECT_EQ(next(delay), FetchEvent::GaveUp);
  EXPECT_EQ(source.asked.size(), Fetcher::kMaxTries);
  EXPECT_TRUE(source.error());  // for whoever wants to say why

  source.refusals = 1;
  EXPECT_EQ(next(Fetcher::kPeriodUs - 1u), FetchEvent::None);
  EXPECT_EQ(next(1u), FetchEvent::Retrying);
  EXPECT_EQ(fetcher.retry_us(), Fetcher::kFirstDelayUs);  // it counts anew
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Installed);
}

TEST_F(OtaFetcherTest, ASlowServerIsNotGivenUpWhileItGetsOn) {
  constexpr auto kEnough = kImage / 16u;
  source.breaks_after = 160u + kRelocBytes + kEnough;
  auto retries = 0;
  auto event = next();
  for (; event == FetchEvent::Retrying; event = next(Fetcher::kFirstDelayUs)) {
    EXPECT_EQ(fetcher.retry_us(), Fetcher::kFirstDelayUs);
    source.breaks_after = kEnough;
    ++retries;
  }
  EXPECT_EQ(event, FetchEvent::Installed);
  EXPECT_GT(retries, static_cast<int>(Fetcher::kMaxTries));
}

TEST_F(OtaFetcherTest, AFewBytesAtATimeAreNotEnough) {
  constexpr auto kPiece = kImage / 40u;  // three of them would be enough
  source.breaks_after = 160u + kRelocBytes + kPiece;
  auto events = std::vector<FetchEvent>{next()};
  while (events.back() == FetchEvent::Retrying && events.size() < 100u) {
    source.breaks_after = kPiece;
    events.push_back(next(Fetcher::kLongestDelayUs));
  }
  EXPECT_EQ(events.back(), FetchEvent::GaveUp);
  EXPECT_EQ(events.size(), Fetcher::kMaxTries);
}

TEST_F(OtaFetcherTest, StartsOverOnceIfTheFileChanges) {
  const auto good = source.file;
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  source.file.push_back(0u);
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Changed);
  EXPECT_FALSE(updater.busy());
  source.file = good;
  EXPECT_EQ(next(Fetcher::kFirstDelayUs - 1u), FetchEvent::None);
  source.breaks_after = 160u + 5u;  // among the offsets
  EXPECT_EQ(next(1u), FetchEvent::Retrying);
  EXPECT_EQ(source.asked[4], (std::pair{0u, 160u}));
  source.file.push_back(0u);
  EXPECT_EQ(next(Fetcher::kLongestDelayUs), FetchEvent::ChangedAgain);
  source.file = good;
  EXPECT_EQ(next(Fetcher::kPeriodUs - 1u), FetchEvent::None);

  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(1u), FetchEvent::Retrying);
  source.file.push_back(0u);
  EXPECT_EQ(next(Fetcher::kLongestDelayUs), FetchEvent::Changed);  // the next look may again
  source.file = good;
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Installed);
}

TEST_F(OtaFetcherTest, AnotherConnectionDisturbsItOnlyWithAnUpdateOfItsOwn) {
  auto receiver = OtaReceiver<Updater, 16u>{updater};
  const auto tell = [&](char tag, std::span<const std::uint8_t> payload = {}) {
    auto reply = std::optional<std::uint8_t>{};
    for (const auto byte : {static_cast<std::uint8_t>(tag), static_cast<std::uint8_t>(payload.size() & 0xffu),
                            static_cast<std::uint8_t>(payload.size() >> 8u)}) {
      reply = receiver.feed(byte);
    }
    for (const auto byte : payload) {
      reply = receiver.feed(byte);
    }
    return static_cast<OtaStatus>(reply.value_or(0xffu));
  };
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  EXPECT_EQ(tell('A'), OtaStatus::Ok);
  EXPECT_EQ(tell('W', std::array<std::uint8_t, 4>{}), OtaStatus::BadState);
  EXPECT_EQ(tell('F', std::array<std::uint8_t, 65>{}), OtaStatus::BadState);
  EXPECT_EQ(tell('P', kFixturePrefix), OtaStatus::Ok);
  receiver.abort();
  // Not even with one that is refused.
  auto wrong_key = kFixturePrefix;
  wrong_key[8] ^= 1u;
  EXPECT_EQ(tell('P', wrong_key), OtaStatus::Ok);
  EXPECT_EQ(tell('S'), OtaStatus::WrongKey);
  EXPECT_EQ(updater.received(), 333u);
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Installed);
}

TEST_F(OtaFetcherTest, AnotherUpdateThatWasBrokenOffIsNoticedToo) {
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  updater.abort();
  EXPECT_EQ(next(), FetchEvent::Overtaken);
}

TEST_F(OtaFetcherTest, SaysWhetherItIsLooking) {
  EXPECT_FALSE(fetcher.looking());
  EXPECT_EQ(fetcher.update(now), FetchEvent::None);
  EXPECT_TRUE(fetcher.looking());
  source.refusals = 1;
  source.breaks_after = 10u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  EXPECT_FALSE(fetcher.looking());
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Retrying);
}

TEST_F(OtaFetcherTest, AnImageWithoutOffsetsIsAskedForDirectly) {
  source.file[20] = source.file[21] = source.file[22] = source.file[23] = 0u;
  source.file.resize(160u + kImage);
  EXPECT_EQ(next(), FetchEvent::Refused);  // it was signed with them
  EXPECT_EQ(source.asked, (Asked{{0u, 160u}, {160u, kImage}}));
}

TEST_F(OtaFetcherTest, GivingUpEndsTheUpdate) {
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  source.refusals = 1000;
  auto event = FetchEvent::Retrying;
  while (event == FetchEvent::Retrying) {
    event = next(Fetcher::kLongestDelayUs);
  }
  EXPECT_EQ(event, FetchEvent::GaveUp);
  EXPECT_FALSE(updater.busy());
  EXPECT_FALSE(fetcher.receiving());
}

TEST_F(OtaFetcherTest, RefusesWhatIsNotAnImage) {
  const auto good = source.file;
  const auto refused = [&](OtaStatus status) {
    fetcher.check(now);
    EXPECT_EQ(next(), FetchEvent::Refused);
    EXPECT_EQ(fetcher.status(), status) << name(fetcher.status());
    EXPECT_EQ(next(Fetcher::kPeriodUs - 1u), FetchEvent::None);  // it is no better a moment later
    EXPECT_FALSE(updater.busy());
    source.file = good;
  };
  source.file[0] = 'X';
  refused(OtaStatus::BadHeader);
  source.file.push_back(0u);  // the sizes do not fit the file
  refused(OtaStatus::BadHeader);
  source.file[8] ^= 1u;
  refused(OtaStatus::WrongKey);
  source.file[20] = 17u;  // more offsets than fit
  refused(OtaStatus::BadRelocs);
  source.file.back() = 0xffu;  // the last offset
  refused(OtaStatus::BadRelocs);
  source.file[160u + 300u] ^= 1u;
  refused(OtaStatus::BadSignature);
  EXPECT_EQ(other_slot().state, SlotState::Empty);

  source.tells_size = false;
  source.file[15] = 0xffu;  // sizes that would not even fit in 32 bits together
  refused(OtaStatus::BadHeader);
  fetcher.check(now);
  EXPECT_EQ(next(), FetchEvent::Installed);
}

TEST_F(OtaFetcherTest, MakesRoomForAnUpdateFromSomebodyElse) {
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  const auto offsets = std::vector<std::uint32_t>{kFixtureRelocs.begin(), kFixtureRelocs.end()};
  ASSERT_EQ(updater.begin(kFixturePrefix, offsets), OtaStatus::Ok);
  EXPECT_EQ(next(Fetcher::kFirstDelayUs), FetchEvent::Overtaken);
  EXPECT_TRUE(updater.busy());  // theirs goes on

  fetcher.check(now);
  EXPECT_EQ(next(), FetchEvent::Overtaken);
  ASSERT_EQ(updater.write(kFixtureImage), OtaStatus::Ok);
  EXPECT_EQ(updater.finish(kFixtureSignature), OtaStatus::Ok);
}

TEST_F(OtaFetcherTest, StopsWhenAskedTo) {
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  fetcher.stop();
  EXPECT_FALSE(updater.busy());
  EXPECT_EQ(next(2u * Fetcher::kPeriodUs), FetchEvent::None);
  fetcher.check(now);
  EXPECT_EQ(next(), FetchEvent::Installed);
}

TEST_F(OtaFetcherTest, CheckingDoesNotDisturbADownloadButEndsAWait) {
  source.breaks_after = 160u + kRelocBytes + 333u;
  EXPECT_EQ(next(), FetchEvent::Retrying);
  fetcher.check(now);
  EXPECT_EQ(next(), FetchEvent::Installed);
  EXPECT_EQ(source.asked.size(), 4u);
}
