#ifndef CONSULATE_RP2040_HAL_PIN_CLAIMS_HPP
#define CONSULATE_RP2040_HAL_PIN_CLAIMS_HPP

#include <cstdint>
#include <utility>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/SpinLock.hpp"

// Each GPIO has one owner at a time, checked at run time: a GpioPin claims its GPIO when it is made and gives it back
// when it is destroyed, so everything built on GpioPin (the Native* ports, I2s, PwmOutput, OnboardLed) does too.
// Claiming a GPIO that is taken is a programming error and stops the CPU; the fault report names the GPIO and where it
// was claimed the second time (boot/FaultReport.hpp).
//
//   auto uart = board::pico::Uart0{};             // owns GP0 and GP1
//   auto pin = hal::GpioPin<0>{};                 // stops here
//   auto led = OnboardLed{hal::kUnowned};         // does not claim: for an interrupt handler or the other core
//
// - Giving a GPIO back leaves its function and level as they are.
// - A core that is reset does not run destructors, so what its objects claimed stays claimed.
// - GpioPort works on masks of GPIOs and claims nothing.
// - PinPlan.hpp does the same check at compile time, for the ports that are listed.

namespace rp2040::hal {

// Makes a GpioPin, a Led, a PwmOutput, a PwmInput or a ClockOutput on a GPIO that another object owns. The ports have
// no such constructor; the Native* ones can be given their registers and unowned pins.
struct Unowned {
  explicit Unowned() = default;
};
inline constexpr auto kUnowned = Unowned{};

// Which GPIOs are taken. Not safe against other users by itself: see PinClaimPolicy.
class PinClaims {
 public:
  [[nodiscard]] constexpr bool try_claim(unsigned pin) noexcept {
    const auto bit = std::uint32_t{1u} << pin;
    const auto free = (claimed_ & bit) == 0u;
    claimed_ |= bit;
    return free;
  }
  constexpr void release(unsigned pin) noexcept { claimed_ &= ~(std::uint32_t{1u} << pin); }
  [[nodiscard]] constexpr std::uint32_t mask() const noexcept { return claimed_; }

 private:
  std::uint32_t claimed_{0u};
};

namespace detail {

// Lets go of the lock before it stops, so that the other core can still make pins.
template <typename AtomicOps>
[[gnu::always_inline]] inline void claim_or_stop(PinClaims& claims, const SpinLock<kPinClaimLockId, AtomicOps>& lock,
                                                 unsigned pin, std::uint32_t claimed_at) noexcept {
  auto guard = SpinLockGuard{lock};
  const auto free = claims.try_claim(pin);
  guard.release();
  if (!free) {
    rp2040::stop_with<kPinClaimedTag>(pin, claimed_at, 0u);
  }
}

}  // namespace detail

// Where the pins of an AtomicOps are claimed. Not at all for simulated registers, where every board has its own GP0.
template <typename AtomicOps>
struct PinClaimPolicy {
  static constexpr bool kEnabled = false;
};

// The one chip.
template <>
struct PinClaimPolicy<rp2040::HwAtomicOps> {
  static constexpr bool kEnabled = true;

  // Not inline, so that the return address is in the code that made the pin, or in the constructor of the port that has
  // it. Read first: the calls below overwrite lr. Less 3, for the Thumb bit and to be inside the call, not after it.
  [[gnu::noinline]] static void claim(unsigned pin) noexcept {
    const auto claimed_at =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(__builtin_return_address(0))) - 3u;
    detail::claim_or_stop(claims, SpinLock<kPinClaimLockId>{}, pin, claimed_at);
  }
  [[gnu::noinline]] static void release(unsigned pin) noexcept {
    const auto lock = SpinLock<kPinClaimLockId>{};
    const auto guard = SpinLockGuard{lock};
    claims.release(pin);
  }
  [[nodiscard]] static std::uint32_t mask() noexcept { return claims.mask(); }

 private:
  static constinit inline auto claims = PinClaims{};  // before any constructor: globals own pins too
};

// Bit n is set while GPn has an owner.
[[nodiscard]] inline std::uint32_t claimed_pins() noexcept { return PinClaimPolicy<rp2040::HwAtomicOps>::mask(); }

// The claim on one GPIO, held by its GpioPin. Takes no space when claims are off.
template <unsigned Pin, typename AtomicOps, bool = PinClaimPolicy<AtomicOps>::kEnabled>
class PinClaim {
 public:
  constexpr PinClaim() noexcept = default;
  constexpr explicit PinClaim(Unowned) noexcept {}
};

template <unsigned Pin, typename AtomicOps>
class PinClaim<Pin, AtomicOps, true> {
 public:
  [[gnu::always_inline]] PinClaim() noexcept : owned_(true) { PinClaimPolicy<AtomicOps>::claim(Pin); }
  constexpr explicit PinClaim(Unowned) noexcept : owned_(false) {}

  PinClaim(PinClaim&& other) noexcept : owned_(std::exchange(other.owned_, false)) {}
  PinClaim(const PinClaim&) = delete;
  PinClaim& operator=(const PinClaim&) = delete;
  PinClaim& operator=(PinClaim&&) = delete;

  ~PinClaim() noexcept {
    if (owned_) {
      PinClaimPolicy<AtomicOps>::release(Pin);
    }
  }

 private:
  bool owned_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_PIN_CLAIMS_HPP
