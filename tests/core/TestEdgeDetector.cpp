#include <gtest/gtest.h>

#include <vector>

#include "consulate/io/EdgeDetector.hpp"

using namespace consulate;

static_assert([] {
  auto detector = io::EdgeDetector{};
  return detector.update(true) == io::Edge::Rising && detector.update(true) == io::Edge::None;
}());

TEST(EdgeDetectorTest, StartsLowByDefaultSoFirstHighIsRising) {
  auto link = io::EdgeDetector{};
  EXPECT_FALSE(link.level());
  EXPECT_EQ(link.update(false), io::Edge::None);
  EXPECT_EQ(link.update(true), io::Edge::Rising);
  EXPECT_TRUE(link.level());
}

TEST(EdgeDetectorTest, ReportsEachTransitionExactlyOnce) {
  auto link = io::EdgeDetector{};
  const auto samples = std::vector<bool>{false, true, true, true, false, false, true, false};
  auto edges = std::vector<io::Edge>{};
  for (const auto level : samples) {
    edges.push_back(link.update(level));
  }

  const auto expected = std::vector<io::Edge>{
      io::Edge::None,    io::Edge::Rising, io::Edge::None,   io::Edge::None,
      io::Edge::Falling, io::Edge::None,   io::Edge::Rising, io::Edge::Falling,
  };
  EXPECT_EQ(edges, expected);
}

TEST(EdgeDetectorTest, InitialLevelHighSuppressesTheFirstRisingEdge) {
  auto link = io::EdgeDetector{true};
  EXPECT_TRUE(link.level());
  EXPECT_EQ(link.update(true), io::Edge::None);
  EXPECT_EQ(link.update(false), io::Edge::Falling);
}
