#ifndef CONSULATE_RP2040_BOOT_BOARD_ACTIONS_HPP
#define CONSULATE_RP2040_BOOT_BOARD_ACTIONS_HPP

#include <cstdint>
#include <optional>

#include "rp2040/boot/FaultReport.hpp"

namespace rp2040::boot {

// The `Actions` of a bootloader (see UartBootloaderEngine), with what they may leave out filled in.
template <typename Actions>
class BoardActions {
 public:
  explicit BoardActions(Actions& actions) noexcept : actions_{actions} {}

  // The HardFault the previous application ended in, if `Actions` can tell (`fault_report()`) and there was one.
  [[nodiscard]] std::optional<FaultReport> fault_report() noexcept {
    if constexpr (requires(Actions& actions) { actions.fault_report(); }) {
      return actions_.fault_report();
    } else {
      return std::nullopt;
    }
  }

  // A new image makes the old crash report meaningless.
  void clear_fault() noexcept {
    if constexpr (requires(Actions& actions) { actions.clear_fault(); }) {
      actions_.clear_fault();
    }
  }

  // `Actions` for a single slot need no address.
  void boot_app([[maybe_unused]] std::uintptr_t app_xip_base) noexcept {
    if constexpr (requires(Actions& actions, std::uintptr_t base) { actions.boot_app(base); }) {
      actions_.boot_app(app_xip_base);
    } else {
      actions_.boot_app();
    }
  }

  void enter_bootsel() noexcept { actions_.enter_bootsel(); }

 private:
  Actions& actions_;
};

}  // namespace rp2040::boot

#endif
