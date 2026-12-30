#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "drivers/Led.hpp"
#include "rp2040/BinaryInfo.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/boot/UartBootProtocol.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/PinPlan.hpp"
#include "rp2040/hal/Pwm.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/System.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/hal/Watchdog.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/UsbSerial.hpp"

#if defined(CONSULATE_BOOT_SIGNING)
#include "BootPublicKey.hpp"  // generated from CONSULATE_BOOT_PUBLIC_KEY by CMake
#endif

// Standalone bare-metal RP2040 Serial Bootloader (zero pico-sdk, zero newlib).
//
// Lives in the first 48 KB of Flash (0x10000000..0x1000BFFF) and programs/boots applications in two slots:
//   slot A  0x10010000..0x10107FFF  (992 KB)  built as <Name>App
//   slot B  0x10108000..0x101FFFFF  (992 KB)  built as <Name>AppB (both in output/<Name>App.rpimg)
// Apps run in place from flash, so a plain .bin is linked for exactly one slot (`flash` picks it from the reset
// vector); a .rpimg carries what is needed to install it into either.
//
// A slot table (two sectors at 0x1000C000, see rp2040/boot/SlotTable.hpp) records which slot is active and each slot's
// state. An update goes to the inactive slot and is activated as a *trial*: the new app has three boots to confirm
// itself (rp2040::boot::confirm()); otherwise the bootloader marks it Bad and boots the previous slot again. Nothing is
// copied, so the rollback is instant. A blank table is formatted on first boot.
//
// Accepts the framed CRC32 protocol over EITHER:
//   - Built-in USB CDC-ACM (cafe:1011 -> /dev/ttyACM0 via regular USB cable)
//   - Hardware UART0 (GP0 TX / GP1 RX @ 115200 8N1)
//
// Controls & LED:
//   RUN (Pin 30) -> Pull LOW twice within half a second to enter the ROM's BOOTSEL (UF2) mode
//   GP14 (Pin 19) -> Optional: pull LOW to force bootloader mode indefinitely
//   GP15 (Pin 20) -> Pull LOW at any point of the 3s window to boot the slot that is NOT active, once, without
//                    changing the table (the LED goes dark to confirm it); if that slot is empty, stay in the
//                    bootloader
//   LED           -> GP25; on the Pico W an external LED on GP16 (Pin 21) through a resistor to GND, as the board's own
//                    is on the wireless chip, out of reach without its firmware
//   LED states    -> Solid ON during 3s auto-boot window; fast 5 Hz blink in flash mode
//
// Host flasher:
//   ./scripts/attach-serial --wait
//   ./scripts/flash /dev/ttyACM0 output/BlinkApp.rpimg --wait

namespace {

inline constexpr std::uint32_t kBaudRate = 115200u;
inline constexpr std::uint64_t kAutoBootWindowUs = 3'000'000u;  // 3 seconds
inline constexpr unsigned kForceBootPin = 14u;
inline constexpr unsigned kSlotSelectPin = 15u;

using BootUart = rp2040::board::pico::Uart0;

#if defined(CONSULATE_BOARD_PICO_W) && CONSULATE_BOARD_PICO_W
inline constexpr unsigned kBootLedPin = 16u;
#else
inline constexpr unsigned kBootLedPin = rp2040::board::pico::kLedPin;
#endif
using BootLedPin = rp2040::hal::GpioPin<kBootLedPin>;

#if defined(CONSULATE_BOARD_PICO_W) && CONSULATE_BOARD_PICO_W
// The external LED is dimmed with PWM: at full duty it glares even through a large resistor.
class BootLed {
 public:
  static constexpr std::uint16_t kPeriod = 1000u;
  static constexpr std::uint16_t kOnLevel = 100u;  // 10 % duty

  void init(bool initial_on) noexcept {
    rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Pwm>();
    pwm_.init({.wrap = kPeriod - 1u, .div_int = 125u});  // 1 kHz from a 125 MHz system clock
    set(initial_on);
  }
  void on() noexcept { set(true); }
  void off() noexcept { set(false); }
  void toggle() noexcept { set(!on_); }

  // Stops the PWM and leaves the pin low, for the program that runs next.
  void release() noexcept {
    pwm_.pin().init_output(false);
    rp2040::hal::Resets{}.reset_unreset_block_blocking<rp2040::hal::ResetBlock::Pwm>();
  }

 private:
  void set(bool on) noexcept {
    on_ = on;
    pwm_.set_level(on ? kOnLevel : 0u);
  }

  rp2040::hal::PwmOutput<kBootLedPin> pwm_{};
  bool on_{false};
};
#else
using BootLed = drivers::Led<BootLedPin, drivers::LedPolarity::ActiveHigh>;
#endif

// Puts the LED out before another program takes over.
template <typename LedT>
void release_led(LedT& led) noexcept {
  led.off();
  if constexpr (requires { led.release(); }) {
    led.release();
  }
}

enum class ActiveChannel : std::uint8_t {
  Usb,
  Uart,
};

// Routes bootloader responses back to whichever transport (USB CDC or UART0) supplied the command.
template <typename TimerT>
class DualSerialTransport {
 public:
  DualSerialTransport(rp2040::usb::UsbSerial& usb, BootUart& uart, TimerT& timer) noexcept
      : usb_(usb), uart_(uart), timer_(timer) {}

  void set_active(ActiveChannel ch) noexcept { active_ = ch; }

  void write_bytes(std::span<const std::uint8_t> data) noexcept {
    if (active_ == ActiveChannel::Uart) {
      for (const std::uint8_t byte : data) {
        uart_.putc_raw(byte);
      }
      return;
    }

    // Queue all bytes into TinyUSB TX FIFO and pump tud_task() with a bounded timeout.
    const auto bytes = std::span<const std::byte>{reinterpret_cast<const std::byte*>(data.data()), data.size()};
    auto offset = std::size_t{0u};
    const auto deadline = timer_.now_us() + 250'000u;
    while (offset < bytes.size() && usb_.mounted() && timer_.now_us() < deadline) {
      offset += usb_.write(bytes.subspan(offset));
      usb_.flush();
      usb_.poll();
    }
  }

  void flush() noexcept {
    if (active_ == ActiveChannel::Uart) {
      uart_.tx_wait_blocking();
      return;
    }

    // Give TinyUSB ~30 ms to finish transmitting the final ACK IN packet to the host
    // before we disconnect USB and jump to the application or ROM BOOTSEL.
    const auto deadline = timer_.now_us() + 30'000u;
    while (timer_.now_us() < deadline) {
      usb_.flush();
      usb_.poll();
    }
  }

 private:
  rp2040::usb::UsbSerial& usb_;
  BootUart& uart_;
  TimerT& timer_;
  ActiveChannel active_ = ActiveChannel::Usb;
};

template <typename LedT>
struct BootloaderActions {
  LedT& led;

  [[noreturn]] void boot_app(std::uintptr_t app_xip_base) const noexcept {
    release_led(led);
    // The app must not find our marker and take its own start for a second tap.
    rp2040::hal::disarm_double_tap(rp2040::hal::__double_tap_slot);
    // Cleanly tear down USB and UART0 so the loaded app sees a fresh hardware state
    // and the host observes a clean USB detach before the app re-enumerates (if it uses USB).
    rp2040::hal::Nvic{}.disable<rp2040::hal::Irq::UsbCtrl>();
    rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::UsbCtrl, rp2040::hal::ResetBlock::Uart0>();
    rp2040::boot::chainload_app(app_xip_base);
  }

  [[noreturn]] void enter_bootsel() const noexcept {
    release_led(led);
    rp2040::hal::disarm_double_tap(rp2040::hal::__double_tap_slot);
    rp2040::hal::Nvic{}.disable<rp2040::hal::Irq::UsbCtrl>();
    rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::UsbCtrl, rp2040::hal::ResetBlock::Uart0>();
    rp2040::hal::bootrom::reset_usb_boot();
  }

  // The HardFault the previous application ended in (the bootloader itself opts into the fault handler, and so can
  // apps): the host reads it with the Fault command. A new image makes it stale, so an erase clears it.
  [[nodiscard]] std::optional<rp2040::boot::FaultReport> fault_report() const noexcept {
    return rp2040::boot::peek_fault(rp2040::boot::__fault_slot);
  }
  void clear_fault() const noexcept { rp2040::boot::clear_fault(rp2040::boot::__fault_slot); }
};

template <typename TimerT, typename LedT, typename ForcePinT, typename SelectPinT, typename EngineT>
struct BootloaderStateMachine {
  struct Startup {};
  struct AutoBootWait {};
  struct FlashMode {};

  struct Start {};
  struct UsbByte {
    std::uint8_t byte = 0u;
  };
  struct UartByte {
    std::uint8_t byte = 0u;
  };
  struct Tick {
    std::uint64_t now_us = 0u;
  };

  struct Context {
    rp2040::usb::UsbSerial& usb;
    DualSerialTransport<TimerT>& transport;
    EngineT& engine;
    BootloaderActions<LedT>& actions;
    LedT& led;
    ForcePinT& force_pin;
    SelectPinT& select_pin;
    std::uint64_t boot_deadline_us = 0u;
    std::uint64_t last_blink_us = 0u;
  };

  auto operator()() const noexcept {
    using namespace boost::sml;

    constexpr auto startup = state<Startup>;
    constexpr auto auto_boot_wait = state<AutoBootWait>;
    constexpr auto flash_mode = state<FlashMode>;

    constexpr auto stay_requested = [](const Context& ctx) noexcept {
      return !ctx.force_pin.read_in() || !ctx.engine.auto_boot_ready();
    };
    constexpr auto enter_flash_requested = [](const Context& ctx) noexcept {
      return ctx.usb.connected() || !ctx.force_pin.read_in() || ctx.engine.host_synced();
    };
    // GP15 low at any point of the window selects the other slot, like GP14 holding the bootloader: the engine latches
    // it.
    constexpr auto other_slot_requested = [](const Context& ctx) noexcept {
      return !ctx.select_pin.read_in() && !ctx.engine.other_slot_selected();
    };
    // The other slot has nothing to boot: stay in the bootloader, as when GP15 is held at power-up.
    constexpr auto nothing_to_boot = [](const Context& ctx) noexcept { return !ctx.engine.auto_boot_ready(); };
    constexpr auto boot_window_expired = [](const Context& ctx, const Tick& ev) noexcept {
      return ev.now_us >= ctx.boot_deadline_us;
    };
    constexpr auto blink_due = [](const Context& ctx, const Tick& ev) noexcept {
      return (ev.now_us - ctx.last_blink_us) >= 100'000u;
    };
    constexpr auto host_synced = [](const Context& ctx) noexcept { return ctx.engine.host_synced(); };

    constexpr auto feed_usb = [](Context& ctx, const UsbByte& ev) noexcept {
      ctx.transport.set_active(ActiveChannel::Usb);
      ctx.engine.feed_byte(ev.byte);
    };
    constexpr auto feed_uart = [](Context& ctx, const UartByte& ev) noexcept {
      ctx.transport.set_active(ActiveChannel::Uart);
      ctx.engine.feed_byte(ev.byte);
    };
    // The LED goes dark for the rest of the window (it is solid ON before) to show the override was taken.
    constexpr auto use_other_slot = [](Context& ctx) noexcept {
      ctx.engine.use_other_slot();
      ctx.led.off();
    };
    // Spends a trial boot or records a rollback in the slot table, then starts the slot the table chose.
    constexpr auto boot_app = [](Context& ctx) noexcept { ctx.actions.boot_app(ctx.engine.commit_auto_boot()); };
    constexpr auto toggle_led = [](Context& ctx, const Tick& ev) noexcept {
      ctx.last_blink_us = ev.now_us;
      ctx.led.toggle();
    };

    // clang-format off
    return make_transition_table(
        *startup       + event<Start>    [stay_requested]                         = flash_mode,
         startup       + event<Start>                                             = auto_boot_wait,

        auto_boot_wait + event<UsbByte>                         / feed_usb,
        auto_boot_wait + event<UartByte>                        / feed_uart,
        auto_boot_wait + event<Tick>     [enter_flash_requested]                  = flash_mode,
        auto_boot_wait + event<Tick>     [other_slot_requested] / use_other_slot,
        auto_boot_wait + event<Tick>     [nothing_to_boot]                        = flash_mode,
        auto_boot_wait + event<Tick>     [boot_window_expired]  / boot_app,
        auto_boot_wait                   [host_synced]                            = flash_mode,

        flash_mode     + event<UsbByte>                         / feed_usb,
        flash_mode     + event<UartByte>                        / feed_uart,
        flash_mode     + event<Tick>     [blink_due]            / toggle_led
    );
    // clang-format on
  }
};

}  // namespace

static_assert(rp2040::hal::pins_are_exclusive<BootLedPin, BootUart, rp2040::hal::GpioPin<kForceBootPin>,
                                              rp2040::hal::GpioPin<kSlotSelectPin>>());

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.consulate")]]
constexpr auto kInfo =
    info::entries<info::Description<"Installs and boots applications in two flash slots, over USB or UART">,
                  info::Pins<"LED", BootLedPin>, info::Port<BootUart>,
                  info::Pins<"GND: stay in the bootloader", rp2040::hal::GpioPin<kForceBootPin>>,
                  info::Pins<"GND: boot the other slot", rp2040::hal::GpioPin<kSlotSelectPin>>>;

int main() {
  // Double tap on RUN: the boot before this one was reset while the marker was still armed. A watchdog reboot is not a
  // tap. The window is closed from the main loop, so it costs no boot time.
  if (rp2040::hal::take_double_tap(rp2040::hal::__double_tap_slot) && !rp2040::hal::Watchdog{}.caused_reboot()) {
    rp2040::hal::bootrom::reset_usb_boot(1u << kBootLedPin);
  }
  rp2040::hal::arm_double_tap(rp2040::hal::__double_tap_slot);
  const auto tap_deadline_us = rp2040::hal::Timer{}.now_us() + rp2040::hal::kDoubleTapWindowUs;
  auto tap_window_open = true;

  auto led = BootLed{};
  led.init(/*initial_on=*/true);

  // GP14 with internal pull-up: short to GND to hold in bootloader mode indefinitely.
  auto force_pin = rp2040::hal::GpioPin<kForceBootPin>{};
  force_pin.init_input(rp2040::hal::Pull::Up).set_hysteresis(true);

  // GP15 with internal pull-up: short to GND to boot the inactive slot instead of the active one, at any point of the
  // boot window (read here once for a pin held from power-up, and again on every tick of the window).
  auto select_pin = rp2040::hal::GpioPin<kSlotSelectPin>{};
  select_pin.init_input(rp2040::hal::Pull::Up).set_hysteresis(true);
  rp2040::hal::Timer{}.busy_wait_us(1'000u);  // let the pull-up settle before reading
  const auto boot_other_slot = !select_pin.read_in();

  // Bring up USB CDC-ACM (enumerates as cafe:1011 -> /dev/ttyACM0 over normal USB cable).
  auto usb = rp2040::usb::UsbSerial{};

  // Also configure hardware UART0 on GP0 (TX) / GP1 (RX) at 115200 8N1.
  auto uart = BootUart{};
  (void)uart.init({.baudrate = kBaudRate, .rx_pull_up = true});

  auto timer = rp2040::hal::Timer{};
  auto transport = DualSerialTransport{usb, uart, timer};
  auto flash = rp2040::hal::Flash{};
  auto actions = BootloaderActions{led};
  // The slot table decides what boots (and is created on the very first boot). If flash is too broken to hold a table
  // there are no slots: nothing auto-boots and the host can only reach BOOTSEL (power-cycling retries the format).
  auto table = rp2040::boot::SlotTableStore{flash};
  (void)table.load_or_format(rp2040::boot::kDefaultSlots);
  auto engine = rp2040::boot::UartBootloaderEngine{transport, flash, actions, table, boot_other_slot};
#if defined(CONSULATE_BOOT_SIGNING)
  engine.set_signing_key(kBootPublicKey, CONSULATE_BOOT_REQUIRE_SIGNED != 0);
#endif

  if (engine.other_slot_selected()) {
    led.off();  // GP15 held from power-up: the same sign that the override was taken as when it is shorted later
  }

  const auto boot_deadline_us = timer.now_us() + kAutoBootWindowUs;
  const auto now_us = timer.now_us();

  using SmDef = BootloaderStateMachine<decltype(timer), decltype(led), decltype(force_pin), decltype(select_pin),
                                       decltype(engine)>;
  auto ctx = SmDef::Context{usb, transport, engine, actions, led, force_pin, select_pin, boot_deadline_us, now_us};
  auto sm = boost::sml::sm<SmDef>{ctx};
  sm.process_event(SmDef::Start{});

  while (true) {
    usb.poll();

    while (const auto byte = usb.read_byte()) {
      sm.process_event(SmDef::UsbByte{*byte});
    }

    while (uart.is_readable()) {
      const auto frame = uart.read_frame_blocking();
      if (!frame.has_error()) {
        sm.process_event(SmDef::UartByte{frame.data});
      }
    }

    if (tap_window_open && timer.now_us() >= tap_deadline_us) {
      rp2040::hal::disarm_double_tap(rp2040::hal::__double_tap_slot);
      tap_window_open = false;
    }

    sm.process_event(SmDef::Tick{timer.now_us()});
  }
}
