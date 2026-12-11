#include <cstddef>
#include <cstdint>
#include <span>

#include "mmio/AtomicOps.hpp"
#include "rp2040/board/Pico.hpp"
#include "rp2040/boot/UartBootProtocol.hpp"
#include "rp2040/hal/Clocks.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/Uart.hpp"
#include "rp2040/usb/UsbSerial.hpp"

// Standalone bare-metal RP2040 Serial Bootloader (zero pico-sdk, zero newlib).
//
// Lives in the first 32 KB of Flash (0x10000000..0x10007FFF) and programs/boots
// applications in the remaining 2,016 KB App Slot (0x10008000..0x101FFFFF).
//
// Accepts the framed CRC32 protocol over EITHER:
//   - Built-in USB CDC-ACM (2e8a:000a -> /dev/ttyACM0 via regular USB cable)
//   - Hardware UART0 (GP0 TX / GP1 RX @ 115200 8N1)
//
// Controls & LED:
//   GP14 (Pin 19) -> Optional: pull LOW to force bootloader mode indefinitely
//   GP25 (LED)    -> Solid ON during 3s auto-boot window; fast 5 Hz blink in flash mode
//
// Host flasher:
//   ./scripts/attach-serial --wait
//   ./scripts/flash-uart /dev/ttyACM0 output/BlinkApp.bin --wait

namespace {

inline constexpr std::uint32_t kBaudRate = 115200u;
inline constexpr std::uint64_t kAutoBootWindowUs = 3'000'000u;  // 3 seconds
inline constexpr unsigned kForceBootPin = 14u;

struct BootUartPlatform {
  std::uint32_t clock_hz() const noexcept { return rp2040::hal::Clocks{}.peri_clock_hz(); }
  void reset() const noexcept { rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::Uart0>(); }
  void unreset() const noexcept { rp2040::hal::Resets{}.unreset_block_blocking<rp2040::hal::ResetBlock::Uart0>(); }
  void busy_wait_us(std::uint32_t us) const noexcept { rp2040::hal::Timer{}.busy_wait_us(us); }
  void tight_loop() const noexcept { asm volatile("" ::: "memory"); }
};

using BootUart = rp2040::hal::Uart<mmio::Rp2040AtomicOps, BootUartPlatform>;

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
    const std::span<const std::byte> bytes{reinterpret_cast<const std::byte*>(data.data()), data.size()};
    std::size_t offset = 0u;
    const std::uint64_t deadline = timer_.now_us() + 250'000u;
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
    const std::uint64_t deadline = timer_.now_us() + 30'000u;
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

  [[noreturn]] void boot_app() const noexcept {
    led.off();
    // Cleanly tear down USB and UART0 so the loaded app sees a fresh hardware state
    // and the host observes a clean USB detach before the app re-enumerates (if it uses USB).
    rp2040::hal::Nvic{}.disable<rp2040::hal::Irq::UsbCtrl>();
    rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::UsbCtrl, rp2040::hal::ResetBlock::Uart0>();
    rp2040::boot::chainload_app(rp2040::boot::kAppXipBase);
  }

  [[noreturn]] void enter_bootsel() const noexcept {
    led.off();
    rp2040::hal::Nvic{}.disable<rp2040::hal::Irq::UsbCtrl>();
    rp2040::hal::Resets{}.reset_block<rp2040::hal::ResetBlock::UsbCtrl, rp2040::hal::ResetBlock::Uart0>();
    rp2040::hal::bootrom::reset_usb_boot();
  }
};

}  // namespace

int main() {
  rp2040::board::pico::OnboardLed led;
  led.init(/*initial_on=*/true);

  // GP14 with internal pull-up: short to GND to hold in bootloader mode indefinitely.
  rp2040::hal::GpioPin<kForceBootPin> force_pin;
  force_pin.init_input(rp2040::hal::Pull::Up);
  force_pin.set_hysteresis(true);

  // Bring up USB CDC-ACM (enumerates as 2e8a:000a -> /dev/ttyACM0 over normal USB cable).
  rp2040::usb::UsbSerial usb;

  // Also configure hardware UART0 on GP0 (TX) / GP1 (RX) at 115200 8N1.
  rp2040::board::pico::Uart0TxPin uart0_tx;
  rp2040::board::pico::Uart0RxPin uart0_rx;
  uart0_tx.set_function(rp2040::hal::GpioFunction::Uart);
  uart0_rx.set_function(rp2040::hal::GpioFunction::Uart);
  uart0_rx.set_pulls(rp2040::hal::Pull::Up);

  BootUartPlatform platform{};
  BootUart uart(rp2040::regs::uart<0>(), platform);
  (void)uart.init({.baudrate = kBaudRate});

  rp2040::hal::Timer timer;
  DualSerialTransport transport(usb, uart, timer);
  rp2040::hal::Flash flash;
  BootloaderActions actions{led};
  rp2040::boot::UartBootloaderEngine engine(transport, flash, actions);

  const std::uint64_t boot_deadline_us = timer.now_us() + kAutoBootWindowUs;
  const bool forced_by_pin = !force_pin.read_in();
  const bool valid_app_at_start = engine.has_valid_app();
  bool stay_in_bootloader = forced_by_pin || !valid_app_at_start;

  std::uint64_t last_blink_us = timer.now_us();

  while (true) {
    usb.poll();

    // If a host terminal/flasher opens the USB CDC port during the boot window or 
    // the force pin is not pulled, stay in bootloader.
    if (usb.connected() || !force_pin.read_in()) {
      stay_in_bootloader = true;
    }

    // Drain incoming USB CDC bytes.
    while (const auto byte = usb.read_byte()) {
      
      transport.set_active(ActiveChannel::Usb);
      engine.feed_byte(*byte);
      
      if (engine.host_synced()) {
        stay_in_bootloader = true;
      }
    }

    // Drain incoming hardware UART0 bytes.
    while (uart.is_readable()) {
      const rp2040::hal::RxFrame frame = uart.read_frame_blocking();
      
      if (!frame.has_error()) {
        
        transport.set_active(ActiveChannel::Uart);
        engine.feed_byte(frame.data);
        
        if (engine.host_synced()) {
          stay_in_bootloader = true;
        }
      }
    }

    const std::uint64_t now_us = timer.now_us();

    // Auto-boot into the application once the boot window expires without host contact.
    if (!stay_in_bootloader && now_us >= boot_deadline_us) {
      actions.boot_app();
    }

    // Visual status: solid ON during the initial auto-boot window, fast 5 Hz blink in flash mode.
    if (stay_in_bootloader && (now_us - last_blink_us) >= 100'000u) {
      last_blink_us = now_us;
      led.toggle();
    }
  }
}
