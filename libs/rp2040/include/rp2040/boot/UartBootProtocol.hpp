#ifndef CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP
#define CONSULATE_RP2040_BOOT_UART_BOOT_PROTOCOL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/BootSlots.hpp"
#include "rp2040/boot/Bytes.hpp"
#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/FaultReport.hpp"
#include "rp2040/boot/Layout.hpp"
#include "rp2040/boot/SlotInstaller.hpp"
#include "rp2040/boot/SlotRecords.hpp"
#include "rp2040/boot/SlotTable.hpp"
#include "rp2040/boot/UartBootFrame.hpp"
#include "rp2040/hal/Bootrom.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/regs/svd/Nvic.hpp"
#include "rp2040/regs/svd/Scb.hpp"

// The UART bootloader of the RP2040.
//
// Flash layout: see rp2040/boot/Layout.hpp (bootloader, slot table, application slots A and B).
// Commands, replies and frames: see rp2040/boot/UartBootFrame.hpp.

namespace rp2040::boot {

// Tears down NVIC/SysTick, sets SCB.VTOR to `app_xip_base`, loads MSP, and branches to Reset_Handler.
[[noreturn]] inline void chainload_app(std::uintptr_t app_xip_base = kAppXipBase) noexcept {
#if defined(__arm__) || defined(__thumb__)
  asm volatile("cpsid i" ::: "memory");

  // Disable and clear all NVIC interrupts so the app starts in a clean hardware state.
  auto& nvic = regs::svd::nvic();
  nvic.clear_enable_mask(0xffffffffu);
  nvic.clear_pending_mask(0xffffffffu);

  // Stop SysTick if active (PPB SYST_CSR at 0xE000E010).
  *reinterpret_cast<volatile std::uint32_t*>(0xE000E010u) = 0u;

  // Point VTOR at the application vector table.
  regs::svd::scb().vtor.write_raw(static_cast<std::uint32_t>(app_xip_base));
  asm volatile("dsb\n\tisb" ::: "memory");

  const auto* vec = reinterpret_cast<const volatile std::uint32_t*>(app_xip_base);
  const std::uint32_t app_sp = vec[0];
  const std::uint32_t app_reset = vec[1];

  asm volatile(
      "msr msp, %0\n\t"
      "cpsie i\n\t"
      "bx %1\n\t"
      :
      : "r"(app_sp), "r"(app_reset)
      : "memory");
#else
  (void)app_xip_base;
#endif
  while (true) {
  }
}

struct HardwareBootActions {
  [[noreturn]] void boot_app(std::uintptr_t app_xip_base) const noexcept { chainload_app(app_xip_base); }
  [[noreturn]] void enter_bootsel() const noexcept { hal::bootrom::reset_usb_boot(); }
};

// The bootloader end of the protocol: takes the bytes that arrive, does what each frame asks and answers it.
// Parameterized over:
//   - Transport: provides `void write_bytes(std::span<const std::uint8_t>)` and `void flush()`
//   - FlashBackend: provides `erase(offset, size)`, `program(offset, span)`, `read_view(offset, size)`, `kTotalSize`
//   - Actions: provides `void boot_app(std::uintptr_t app_xip_base)` (or `void boot_app()` for a single slot) and
//     `void enter_bootsel()`
template <typename Transport, typename FlashBackend, typename Actions = HardwareBootActions>
class UartBootloaderEngine {
 public:
  // One slot: from `app_flash_offset` to the end of flash.
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions,
                       std::uint32_t app_flash_offset = kAppFlashOffset) noexcept
      : transport_{transport},
        actions_{actions},
        slots_{flash, Slot{app_flash_offset, (FlashBackend::kTotalSize > app_flash_offset)
                                                 ? (FlashBackend::kTotalSize - app_flash_offset)
                                                 : 0u}},
        installer_{flash, slots_, records_} {}

  // Several slots (at most kMaxSlots, ignoring the rest); `initial` is the one the host talks to until it picks another
  // with the Slot command (an index past the last slot falls back to slot 0).
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions, std::span<const Slot> slots,
                       std::size_t initial = 0u) noexcept
      : transport_{transport}, actions_{actions}, slots_{flash, slots, initial}, installer_{flash, slots_, records_} {}

  // With a slot table: geometry and states come from `table` (already loaded or formatted). The engine boots what the
  // table says (see plan_boot): `boot_other` instead targets the slot that is not active, once, without touching the
  // table (the GP15 override; use_other_slot() does the same later, while the boot window is still open). Host commands
  // then keep the table up to date (Erase empties a slot, Verify marks it Written, Activate / Confirm / Rollback change
  // the state machine) and refuse to overwrite the running image.
  UartBootloaderEngine(Transport& transport, FlashBackend& flash, Actions& actions, SlotTableStore<FlashBackend>& table,
                       bool boot_other = false) noexcept
      : transport_{transport},
        actions_{actions},
        slots_{flash, table, boot_other},
        records_{&table},
        installer_{flash, slots_, records_} {}

  // The GP15 override: the slot that is not active becomes the one that boots, once, without touching the table (no
  // trial boot is spent and nothing is rolled back). Callable at any point before the automatic boot, and again with no
  // further effect; it does nothing without a table or a second slot. Whether the other slot holds an image that can
  // boot shows in auto_boot_ready(): when it does not, the caller should stay in the bootloader, as it does at
  // power-up.
  void use_other_slot() noexcept {
    if (slots_.select_other()) {
      installer_.signature().cancel();  // a signed install belongs to the slot it began in
    }
  }

  // Whether the override is in effect (use_other_slot() was called, or the engine was built with `boot_other`).
  [[nodiscard]] bool other_slot_selected() const noexcept { return slots_.other_selected(); }

  // Makes this bootloader check signed images (SignedBegin / Signature) against `key`. With `require_signed` it
  // refuses to write anything that is not signed with it. The key is copied.
  void set_signing_key(std::span<const std::uint8_t, ed25519::kPublicKeyBytes> key, bool require_signed) noexcept {
    installer_.signature().set_key(key, require_signed);
  }

  // Whether power-up should boot on its own: the table's choice has a bootable image (without a table: the target
  // slot has one).
  [[nodiscard]] bool auto_boot_ready() const noexcept { return slots_.auto_boot_ready(); }

  // Applies the table's decision for an automatic boot (spends a trial boot, or records a rollback) and returns the
  // address to boot. A table that cannot be written does not stop the boot.
  [[nodiscard]] std::uintptr_t commit_auto_boot() noexcept {
    slots_.commit_auto_boot();
    return target_base();
  }

  // Whether the target slot holds a bootable image.
  [[nodiscard]] bool has_valid_app() const noexcept { return slots_.has_image(slots_.target()); }

  // Flash address (XIP) of the target slot, i.e. what `Boot` would start.
  [[nodiscard]] std::uintptr_t target_base() const noexcept { return slots_.target_base(); }

  // True once at least one valid authenticated frame has been received from the host.
  [[nodiscard]] bool host_synced() const noexcept { return host_synced_; }

  // Feeds one received UART byte into the frame parser. Returns true when a full frame was processed.
  bool feed_byte(std::uint8_t byte) noexcept {
    const auto result = reader_.feed(byte);
    if (result == FrameResult::Incomplete) {
      return false;
    }
    if (result == FrameResult::BadLength) {
      reply(Status::InvalidLength);
    } else if (!reader_.is_intact()) {
      reply(Status::BadCrc);
    } else {
      host_synced_ = true;
      process_frame(reader_.command(), reader_.payload());
    }
    return true;
  }

 private:
  // Answers the frame that was read last.
  void reply(Status status, std::span<const std::uint8_t> payload = {}) noexcept {
    send_frame(transport_, status, reader_.seq(), payload);
  }

  void process_frame(Command cmd, std::span<const std::uint8_t> payload) noexcept {
    if (cmd != Command::Relocs && cmd != Command::Write) {
      installer_.drop_relocs();
    }
    switch (cmd) {
      case Command::Ping:
        handle_ping();
        return;
      case Command::Erase:
        reply(installer_.erase(payload, [this]() noexcept { clear_fault(); }));
        return;
      case Command::Write:
        reply(installer_.write(payload));
        return;
      case Command::Verify:
        handle_verify(payload);
        return;
      case Command::Boot:
        handle_boot();
        return;
      case Command::Bootsel:
        handle_bootsel();
        return;
      case Command::Fault:
        handle_fault();
        return;
      case Command::Slot:
        handle_slot(payload);
        return;
      case Command::Relocs:
        reply(installer_.take_relocs(payload));
        return;
      case Command::SignedBegin:
      case Command::Signature:
        if (installer_.signature().has_key()) {
          reply(cmd == Command::SignedBegin ? installer_.begin_signed(payload) : installer_.signature().check(payload));
          return;
        }
        break;
      case Command::Table:
      case Command::Activate:
      case Command::Confirm:
      case Command::Rollback:
        if (records_.has_table()) {
          handle_table_command(cmd, payload);
          return;
        }
        break;
    }
    reply(Status::UnknownCommand);
  }

  void handle_ping() noexcept {
    auto info = std::array<std::uint8_t, 20>{};
    write_u32_le(&info[0], kProtocolVersion);
    write_u32_le(&info[4], static_cast<std::uint32_t>(target_base()));
    write_u32_le(&info[8], slots_.target_slot().size);
    write_u32_le(&info[12], hal::kFlashPageSize);
    write_u32_le(&info[16], hal::kFlashSectorSize);
    reply(Status::Ok, info);
  }

  void handle_slot(std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 1u) {
      reply(Status::InvalidLength);
      return;
    }
    if (payload[0] >= slots_.count()) {
      reply(Status::OutOfBounds);
      return;
    }
    slots_.select(payload[0]);
    installer_.signature().cancel();  // a signed install belongs to the slot it began in
    auto info = std::array<std::uint8_t, 12>{};
    write_u32_le(&info[0], static_cast<std::uint32_t>(slots_.count()));
    write_u32_le(&info[4], static_cast<std::uint32_t>(target_base()));
    write_u32_le(&info[8], slots_.target_slot().size);
    reply(Status::Ok, info);
  }

  // Reports the HardFault the previous application ended in, if `Actions` can tell (`fault_report()`); empty if none.
  void handle_fault() noexcept {
    if constexpr (requires(Actions& actions) { actions.fault_report(); }) {
      if (const auto report = actions_.fault_report(); report.has_value()) {
        auto bytes = std::array<std::uint8_t, kFaultReportBytes>{};
        write_fault_bytes(*report, bytes);
        reply(Status::Ok, bytes);
        return;
      }
    }
    reply(Status::Ok);
  }

  // A new image makes the old crash report meaningless.
  void clear_fault() noexcept {
    if constexpr (requires(Actions& actions) { actions.clear_fault(); }) {
      actions_.clear_fault();
    }
  }

  void handle_verify(std::span<const std::uint8_t> payload) noexcept {
    const auto result = installer_.verify(payload);
    if (!result.crc.has_value()) {
      reply(result.status);
      return;
    }
    auto crc = std::array<std::uint8_t, 4>{};
    write_u32_le(crc.data(), *result.crc);
    reply(result.status, crc);
  }

  void handle_boot() noexcept {
    if (installer_.signature().is_required() && !records_.is_installed(slots_.target())) {
      reply(Status::NotSigned);
      return;
    }
    if (!has_valid_app()) {
      reply(Status::InvalidApp);
      return;
    }
    records_.spend_trial_boot(slots_.target());
    reply(Status::Ok);
    transport_.flush();
    if constexpr (requires(Actions& actions, std::uintptr_t base) { actions.boot_app(base); }) {
      actions_.boot_app(target_base());
    } else {
      actions_.boot_app();
    }
  }

  void handle_bootsel() noexcept {
    reply(Status::Ok);
    transport_.flush();
    actions_.enter_bootsel();
  }

  void handle_table_command(Command cmd, std::span<const std::uint8_t> payload) noexcept {
    switch (cmd) {
      case Command::Table: {
        auto bytes = std::array<std::uint8_t, kTableReplyBytes>{};
        const auto size = records_.write_reply(bytes, payload.size() == 1u && payload[0] == 1u);
        reply(Status::Ok, std::span{bytes}.first(size));
        return;
      }
      case Command::Activate:
        reply(activate_slot(payload));
        return;
      case Command::Confirm:
        reply(records_.confirm_active());
        return;
      default:  // Rollback
        reply(records_.roll_back());
        return;
    }
  }

  [[nodiscard]] Status activate_slot(std::span<const std::uint8_t> payload) noexcept {
    if (payload.size() != 2u) {
      return Status::InvalidLength;
    }
    if (payload[1] > 1u) {
      return Status::BadState;
    }
    if (!slots_.has_image(payload[0])) {
      return payload[0] >= slots_.count() ? Status::OutOfBounds : Status::InvalidApp;
    }
    return records_.activate_slot(payload[0], payload[1] == 1u);
  }

  Transport& transport_;
  Actions& actions_;
  FrameReader reader_{};
  BootSlots<FlashBackend> slots_;
  SlotRecords<FlashBackend> records_{};
  SlotInstaller<FlashBackend> installer_;
  bool host_synced_ = false;
};

}  // namespace rp2040::boot

#endif
