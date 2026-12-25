#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

#include "drivers/Led.hpp"
#include "mmio/Ops.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/NativeI2c.hpp"
#include "rp2040/hal/PinClaims.hpp"
#include "support/ExpectTrap.hpp"

namespace {

// Simulated registers whose pins are claimed the way the real chip's are.
struct ClaimingOps : mmio::MemoryOps {};
constinit auto g_claims = rp2040::hal::PinClaims{};

}  // namespace

template <>
struct rp2040::hal::PinClaimPolicy<ClaimingOps> {
  static constexpr bool kEnabled = true;
  static void claim(unsigned pin) noexcept {
    if (!g_claims.try_claim(pin)) {
      __builtin_trap();
    }
  }
  static void release(unsigned pin) noexcept { g_claims.release(pin); }
};

namespace {

namespace hal = rp2040::hal;

struct Board {
  rp2040::regs::svd::IoBank0<ClaimingOps> io{};
  rp2040::regs::svd::PadsBank0<ClaimingOps> pads{};
  rp2040::regs::svd::Sio<ClaimingOps> sio{};
};

template <unsigned N>
using Pin = hal::GpioPin<N, ClaimingOps>;

constexpr std::uint32_t bit(unsigned pin) { return std::uint32_t{1u} << pin; }

static_assert(!hal::PinClaimPolicy<mmio::MemoryOps>::kEnabled);
static_assert(hal::PinClaimPolicy<rp2040::HwAtomicOps>::kEnabled);
static_assert(sizeof(hal::GpioPin<0, mmio::MemoryOps>) == 3u * sizeof(void*));  // nothing is stored when claims are off
static_assert(!std::is_convertible_v<hal::Unowned, hal::GpioPin<0>>);           // it has to be said

TEST(PinClaims, TracksEachGpioByItself) {
  auto claims = hal::PinClaims{};
  EXPECT_TRUE(claims.try_claim(0u));
  EXPECT_TRUE(claims.try_claim(29u));
  EXPECT_FALSE(claims.try_claim(0u));
  EXPECT_EQ(claims.mask(), bit(0u) | bit(29u));
  claims.release(0u);
  EXPECT_EQ(claims.mask(), bit(29u));
  EXPECT_TRUE(claims.try_claim(0u));
}

TEST(PinClaims, APinOwnsItsGpioWhileItLives) {
  Board board;
  {
    const auto pin = Pin<3>{board.io, board.pads, board.sio};
    const auto other = Pin<4>{board.io, board.pads, board.sio};
    EXPECT_EQ(g_claims.mask(), bit(3u) | bit(4u));
  }
  EXPECT_EQ(g_claims.mask(), 0u);
  const auto again = Pin<3>{board.io, board.pads, board.sio};
  EXPECT_EQ(g_claims.mask(), bit(3u));
}

TEST(PinClaims, AMovedPinTakesItsClaimAlong) {
  Board board;
  {
    auto to = [&] {
      auto from = Pin<3>{board.io, board.pads, board.sio};
      return Pin<3>{std::move(from)};
    }();  // `from` is gone, and must not have given the GPIO back
    EXPECT_EQ(g_claims.mask(), bit(3u));
  }
  EXPECT_EQ(g_claims.mask(), 0u);
}

TEST(PinClaims, AnUnownedPinNeitherClaimsNorReleases) {
  Board board;
  const auto owner = Pin<3>{board.io, board.pads, board.sio};
  {
    auto borrowed = Pin<3>{hal::kUnowned, board.io, board.pads, board.sio};
    borrowed.set_function(hal::GpioFunction::Pwm);
    EXPECT_EQ(owner.function(), hal::GpioFunction::Pwm);  // the same GPIO
  }
  EXPECT_EQ(g_claims.mask(), bit(3u));
  auto led = drivers::Led<Pin<3>>{hal::kUnowned, board.io, board.pads, board.sio};  // through a driver as well
  EXPECT_EQ(led.pin().function(), hal::GpioFunction::Pwm);
  EXPECT_EQ(g_claims.mask(), bit(3u));
}

TEST(PinClaims, APortOwnsItsPins) {
  Board board;
  {
    rp2040::regs::svd::I2c<ClaimingOps> regs{};
    const auto i2c = hal::NativeI2c<0, 4, 5, ClaimingOps>{regs, Pin<4>{board.io, board.pads, board.sio},
                                                          Pin<5>{board.io, board.pads, board.sio}};
    EXPECT_EQ(g_claims.mask(), bit(4u) | bit(5u));
  }
  EXPECT_EQ(g_claims.mask(), 0u);
}

TEST(PinClaimsDeathTest, ASecondOwnerStops) {
  Board board;
  const auto pin = Pin<3>{board.io, board.pads, board.sio};
  EXPECT_TRAP((Pin<3>{board.io, board.pads, board.sio}));
}

}  // namespace
