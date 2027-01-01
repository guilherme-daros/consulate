#ifndef CONSULATE_RP2040_HAL_USB_HOST_PORT_HPP
#define CONSULATE_RP2040_HAL_USB_HOST_PORT_HPP

#include <boost/sml.hpp>
#include <cstdint>

#include "rp2040/hal/UsbHostTypes.hpp"
#include "rp2040/regs/svd/Usb.hpp"

namespace rp2040::hal {

// Root-hub port lifecycle state machine backed by boost::sml.
namespace detail {

struct UsbHostPortSmContext {
  UsbHostSpeed speed = UsbHostSpeed::Disconnected;
};

struct UsbHostPortDetached {};
struct UsbHostPortAttached {};
struct UsbHostPortResetting {};
struct UsbHostPortOperational {};

struct UsbHostPortEvAttach {
  UsbHostSpeed speed = UsbHostSpeed::Disconnected;
};
struct UsbHostPortEvDetach {};
struct UsbHostPortEvResetBegin {};
struct UsbHostPortEvResetEnd {};

struct UsbHostPortTransitionTable {
  auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto detached = state<UsbHostPortDetached>;
    constexpr auto attached = state<UsbHostPortAttached>;
    constexpr auto resetting = state<UsbHostPortResetting>;
    constexpr auto operational = state<UsbHostPortOperational>;

    constexpr auto latch_speed = [](UsbHostPortSmContext& ctx, const UsbHostPortEvAttach& ev) noexcept {
      ctx.speed = ev.speed;
    };
    constexpr auto clear_speed = [](UsbHostPortSmContext& ctx) noexcept {
      ctx.speed = UsbHostSpeed::Disconnected;
    };

    // clang-format off
    return make_transition_table(
        *detached    + event<UsbHostPortEvAttach>     / latch_speed = attached,
         detached    + event<UsbHostPortEvDetach>     / clear_speed = detached,

         attached    + event<UsbHostPortEvAttach>     / latch_speed = attached,
         attached    + event<UsbHostPortEvResetBegin>               = resetting,
         attached    + event<UsbHostPortEvDetach>     / clear_speed = detached,

         resetting   + event<UsbHostPortEvResetEnd>                 = operational,
         resetting   + event<UsbHostPortEvAttach>     / latch_speed = attached,
         resetting   + event<UsbHostPortEvDetach>     / clear_speed = detached,

         operational + event<UsbHostPortEvResetBegin>               = resetting,
         operational + event<UsbHostPortEvAttach>     / latch_speed = attached,
         operational + event<UsbHostPortEvDetach>     / clear_speed = detached
    );
    // clang-format on
  }
};

}  // namespace detail

class UsbHostPortSm {
 public:
  using Detached = detail::UsbHostPortDetached;
  using Attached = detail::UsbHostPortAttached;
  using Resetting = detail::UsbHostPortResetting;
  using Operational = detail::UsbHostPortOperational;

  using EvAttach = detail::UsbHostPortEvAttach;
  using EvDetach = detail::UsbHostPortEvDetach;
  using EvResetBegin = detail::UsbHostPortEvResetBegin;
  using EvResetEnd = detail::UsbHostPortEvResetEnd;

  UsbHostPortSm() noexcept : sm_(ctx_) {}

  UsbHostPortSm(const UsbHostPortSm&) = delete;
  UsbHostPortSm& operator=(const UsbHostPortSm&) = delete;
  UsbHostPortSm(UsbHostPortSm&&) = delete;
  UsbHostPortSm& operator=(UsbHostPortSm&&) = delete;

  void reset() noexcept { sm_.process_event(EvDetach{}); }

  void on_attach(UsbHostSpeed speed) noexcept { sm_.process_event(EvAttach{.speed = speed}); }

  void on_detach() noexcept { sm_.process_event(EvDetach{}); }

  void on_reset_begin() noexcept { sm_.process_event(EvResetBegin{}); }

  void on_reset_end() noexcept { sm_.process_event(EvResetEnd{}); }

  [[nodiscard]] UsbHostPortState state() const noexcept {
    if (sm_.is(boost::sml::state<Attached>)) {
      return UsbHostPortState::Attached;
    }
    if (sm_.is(boost::sml::state<Resetting>)) {
      return UsbHostPortState::Resetting;
    }
    if (sm_.is(boost::sml::state<Operational>)) {
      return UsbHostPortState::Operational;
    }
    return UsbHostPortState::Detached;
  }

  [[nodiscard]] UsbHostSpeed speed() const noexcept { return ctx_.speed; }

  [[nodiscard]] bool connected() const noexcept {
    return state() != UsbHostPortState::Detached && ctx_.speed != UsbHostSpeed::Disconnected;
  }

 private:
  detail::UsbHostPortSmContext ctx_{};
  boost::sml::sm<detail::UsbHostPortTransitionTable> sm_;
};

// The root-hub port: its lifecycle, and the speed of what is plugged into it.
template <typename AtomicOps>
class UsbHostPort {
 public:
  using UsbRegs = regs::svd::Usb<AtomicOps>;

  explicit UsbHostPort(UsbRegs& usb_regs) noexcept : usb_(usb_regs) {}

  void reset() noexcept { sm_.reset(); }
  void on_reset_begin() noexcept { sm_.on_reset_begin(); }
  void on_reset_end() noexcept { sm_.on_reset_end(); }

  [[nodiscard]] UsbHostPortState state() const noexcept { return sm_.state(); }

  [[nodiscard]] UsbHostSpeed speed() const noexcept {
    if (sm_.connected()) {
      return sm_.speed();
    }
    return decode_live_speed();
  }

  // Acknowledges HOST_CONN_DIS. Returns the speed of the device that is there now, Disconnected if there is none.
  UsbHostSpeed take_connection_change() noexcept {
    // Read SIE_STATUS.SPEED BEFORE clearing RW1C flags so host simulation and real silicon behave identically.
    const auto speed = decode_live_speed();
    usb_.sie_status.clear_flags_mask(UsbRegs::SieStatus::Speed::shifted_mask);

    if (speed != UsbHostSpeed::Disconnected) {
      sm_.on_attach(speed);
    } else {
      sm_.on_detach();
    }
    return speed;
  }

 private:
  [[nodiscard]] UsbHostSpeed decode_live_speed() const noexcept {
    const auto raw = usb_.sie_status.template read<typename UsbRegs::SieStatus::Speed>();
    if (raw == 1u) {
      return UsbHostSpeed::Low;
    }
    if (raw == 2u) {
      return UsbHostSpeed::Full;
    }
    return UsbHostSpeed::Disconnected;
  }

  UsbRegs& usb_;
  UsbHostPortSm sm_{};
};

}  // namespace rp2040::hal

#endif
