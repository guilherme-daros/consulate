#ifndef CONSULATE_RP2040_WIFI_CYW43_HPP
#define CONSULATE_RP2040_WIFI_CYW43_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "drivers/Concepts.hpp"
#include "rp2040/wifi/ScanResults.hpp"

// The CYW43439 wireless chip of the Pico W, driven by the upstream cyw43-driver (libs/rp2040/wifi/). Link
// rp2040_cyw43 to use it, or rp2040_cyw43_bt for Bluetooth too (wifi/Bluetooth.hpp). This is power-up, the chip's own
// GPIOs, scanning, joining a network and raw Ethernet frames. wifi/Station.hpp stays joined, and net/Net.hpp puts
// TCP/IP on top.
//
//   if (Cyw43::start() && Cyw43::enable_station() && Cyw43::start_scan(results)) {
//     while (Cyw43::scan_finished() == false) {  // an error ends the loop too
//       Cyw43::poll();
//     }
//   }
//
// - The driver keeps one global state, so everything here is static.
// - It takes PIO1 state machine 0 with the first 6 words of PIO1's program memory, DMA channels 10 and 11, and GP23,
//   GP24, GP25 and GP29. Do not reset PIO1 or the DMA after start().
// - Call it from one core, and never from an interrupt handler. Every call blocks until the chip has answered.

namespace rp2040::wifi {

enum class Cyw43Error : std::uint8_t {
  InvalidArg,
  NotStarted,
  NoResponse,  // no chip on the bus (not a Pico W?), or it did not take the firmware
  Timeout,     // the firmware did not answer a request, or a scan did not end
  Busy,        // a scan is running, or the Bluetooth side has not taken earlier packets
};

[[nodiscard]] constexpr const char* name(Cyw43Error err) noexcept {
  switch (err) {
    case Cyw43Error::InvalidArg:
      return "InvalidArg";
    case Cyw43Error::NotStarted:
      return "NotStarted";
    case Cyw43Error::NoResponse:
      return "NoResponse";
    case Cyw43Error::Timeout:
      return "Timeout";
    case Cyw43Error::Busy:
      return "Busy";
  }
  return "Unknown";
}

// The RP2040 pins wired to the chip on the Pico W, none of which reach the header.
inline constexpr unsigned kCyw43PowerPin = 23u;  // WL_REG_ON
inline constexpr unsigned kCyw43DataPin = 24u;   // gSPI data both ways, and the chip's interrupt request
inline constexpr unsigned kCyw43CsPin = 25u;
inline constexpr unsigned kCyw43ClkPin = 29u;  // also VSYS/3 for the ADC, while the bus is idle

// Two capital letters (ISO 3166-1): which channels may be used, and how. XX is what is allowed everywhere.
// The chip does not say if it knows a code.
struct Country {
  char first = 'X';
  char second = 'X';
};

enum class JoinStatus : std::uint8_t {
  Idle,     // not joined: never asked to, left, or the access point went away
  Joining,  // also while the chip tries to get back to a network it has lost
  Joined,
  NetworkNotFound,
  NoAnswer,       // the access point does not hear us: likely too far away, though a scan shows it
  WrongPassword,  // or another refusal while the keys were agreed on
  Failed,
};

[[nodiscard]] constexpr const char* name(JoinStatus status) noexcept {
  switch (status) {
    case JoinStatus::Idle:
      return "not joined";
    case JoinStatus::Joining:
      return "joining";
    case JoinStatus::Joined:
      return "joined";
    case JoinStatus::NetworkNotFound:
      return "network not found";
    case JoinStatus::NoAnswer:
      return "the access point does not answer, it may be too far away";
    case JoinStatus::WrongPassword:
      return "wrong password";
    case JoinStatus::Failed:
      return "failed";
  }
  return "unknown";
}

inline constexpr std::size_t kMinPasswordLength = 8u;
inline constexpr std::size_t kMaxPasswordLength = 64u;  // 63 characters, or a key as 64 hexadecimal digits

struct Cyw43 {
  static constexpr auto kPins = std::array{kCyw43PowerPin, kCyw43DataPin, kCyw43CsPin, kCyw43ClkPin};  // PinPlan.hpp
  static constexpr unsigned kGpioCount = 3u;

  // Powers the chip up and loads its firmware, which takes a good part of a second. Does nothing if it already runs;
  // after an error the chip is off again and start() may be repeated.
  [[nodiscard]] static std::expected<void, Cyw43Error> start() noexcept;
  [[nodiscard]] static bool started() noexcept;
  // Powers the chip down, which forgets everything, its GPIOs included. A scan that runs is given up.
  // Bluetooth goes down with it: not for a program that runs a Bluetooth stack.
  static void stop() noexcept;

  // The chip's own GPIOs, WL_GPIO0..2. A write that the chip does not confirm is not reported.
  [[nodiscard]] static std::expected<void, Cyw43Error> write_gpio(unsigned gpio, bool high) noexcept;
  [[nodiscard]] static std::expected<bool, Cyw43Error> read_gpio(unsigned gpio) noexcept;

  // Handles what the chip has to report. Call it regularly from the main loop once the chip has started; it returns at
  // once if there is nothing. Requests handle waiting reports too, so results may also arrive during those.
  static void poll() noexcept;

  // Turns the radio on as a station. Takes a quarter of a second the first time, and then does nothing: the country
  // stays the one given first, until stop().
  [[nodiscard]] static std::expected<void, Cyw43Error> enable_station(Country country = {}) noexcept;
  // On after enable_station(): the radio sleeps between the access point's beacons when little happens, so what others
  // send arrives later. Off suits a server, for more current.
  [[nodiscard]] static std::expected<void, Cyw43Error> set_power_save(bool enabled) noexcept;

  // Empties `results` and fills it while poll() is called, for some 2 seconds. It must live until scan_finished() is no
  // longer false.
  [[nodiscard]] static std::expected<void, Cyw43Error> start_scan(ScanResults& results) noexcept;
  // False while a scan runs. Timeout if it has not ended after 10 seconds; it is given up then.
  [[nodiscard]] static std::expected<bool, Cyw43Error> scan_finished() noexcept;

  // Starts joining a network, open if `password` is empty and otherwise WPA2 (a network that is WPA3 or WPA only cannot
  // be joined). The outcome shows in join_status() while poll() is called. Neither text is kept.
  [[nodiscard]] static std::expected<void, Cyw43Error> join(std::string_view ssid, std::string_view password) noexcept;
  // Its effect may come a moment later, so give poll() some time before the next join().
  static void leave() noexcept;
  [[nodiscard]] static JoinStatus join_status() noexcept;

  // Ethernet frames, without their checksum. `receiver` runs inside poll() or any request: it must copy the frame and
  // call nothing here.
  using FrameReceiver = void (*)(std::span<const std::uint8_t> frame) noexcept;
  static void set_receiver(FrameReceiver receiver) noexcept;
  [[nodiscard]] static std::expected<void, Cyw43Error> send_frame(std::span<const std::uint8_t> frame) noexcept;

  // The chip's address, all zeros before start().
  [[nodiscard]] static std::array<std::uint8_t, 6> mac_address() noexcept;
};

// One of the chip's GPIOs as a drivers::OutputPin. init_output() starts the chip. OutputPin has no way to report that
// this failed: writes then do nothing (call Cyw43::start() first to find out why). Each write that changes the level
// is a request to the chip's firmware, not a register access.
template <unsigned Gpio, typename Radio = Cyw43>
class Cyw43GpioPin {
  static_assert(Gpio < Radio::kGpioCount, "The CYW43439 of the Pico W has WL_GPIO0..2");

 public:
  Cyw43GpioPin() noexcept = default;
  Cyw43GpioPin(const Cyw43GpioPin&) = delete;
  Cyw43GpioPin& operator=(const Cyw43GpioPin&) = delete;

  void init_output(bool initial_high = false) noexcept {
    static_cast<void>(Radio::start());
    set(initial_high);
  }

  void write(bool high) noexcept {
    if (high != high_) {
      set(high);
    }
  }
  void toggle() noexcept { set(!high_); }

  // The level last asked for.
  [[nodiscard]] bool read_out() const noexcept { return high_; }

 private:
  void set(bool high) noexcept {
    high_ = high;
    if (Radio::started()) {
      static_cast<void>(Radio::write_gpio(Gpio, high));
    }
  }

  bool high_{false};
};

static_assert(drivers::OutputPin<Cyw43GpioPin<0>>);

}  // namespace rp2040::wifi

#endif
