#ifndef CONSULATE_CYW43_CYW43_HPP
#define CONSULATE_CYW43_CYW43_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "drivers/Concepts.hpp"
#include "net/Link.hpp"
#include "wifi/Radio.hpp"
#include "wifi/Rsn.hpp"
#include "wifi/ScanResults.hpp"

// The CYW43439 wireless chip, driven by the upstream cyw43-driver (libs/cyw43/). Link
// its library to use it, or the one with Bluetooth (cyw43/Bluetooth.hpp). This is power-up, the chip's own
// GPIOs, scanning, joining a network, being an access point, and raw Ethernet frames. wifi/Station.hpp stays joined,
// and net/Net.hpp puts TCP/IP on top.
//
//   if (Cyw43::start() && Cyw43::enable_station() && Cyw43::start_scan(results)) {
//     while (Cyw43::scan_finished() == false) {  // an error ends the loop too
//       Cyw43::poll();
//     }
//   }
//
// - The driver keeps one global state, so everything here is static.
// - The bus and the pins come from the library of the processor, whose board header says what they take. Do not reset
//   any of that after start().
// - Call it from one core, and never from an interrupt handler. Every call blocks until the chip has answered.

namespace cyw43 {

struct Cyw43 {
  static constexpr unsigned kGpioCount = 3u;

  // Powers the chip up and loads its firmware, which takes a good part of a second. Does nothing if it already runs;
  // after an error the chip is off again and start() may be repeated.
  [[nodiscard]] static std::expected<void, wifi::Error> start() noexcept;
  [[nodiscard]] static bool started() noexcept;
  // Powers the chip down, which forgets everything, its GPIOs included. A scan that runs is given up.
  // Bluetooth goes down with it: not for a program that runs a Bluetooth stack.
  static void stop() noexcept;

  // The chip's own GPIOs, WL_GPIO0..2. A write that the chip does not confirm is not reported.
  [[nodiscard]] static std::expected<void, wifi::Error> write_gpio(unsigned gpio, bool high) noexcept;
  [[nodiscard]] static std::expected<bool, wifi::Error> read_gpio(unsigned gpio) noexcept;

  // Handles what the chip has to report. Call it regularly from the main loop once the chip has started; it returns at
  // once if there is nothing. Requests handle waiting reports too, so results may also arrive during those.
  static void poll() noexcept;

  // For the end of the main loop: the processor sleeps until the chip has something to report, an interrupt comes that
  // the program has enabled, or `max_us` have passed. What the loop only looks at from time to time, such as the timers
  // of net::Net and of Bluetooth, waits that long: keep it to a millisecond or so. Returns at once while the chip does
  // not run, and while there is something that only the next poll() handles: a loop that does not call poll(), or whose
  // Bluetooth stack has failed and no longer does, may not sleep any more.
  static void wait(std::uint32_t max_us) noexcept;

  // Turns the radio on as a station. Takes a quarter of a second the first time, and then does nothing: the country
  // stays the one given first, here or to start_access_point(), until nothing uses the radio any more. The chip does
  // not say if it knows the country.
  [[nodiscard]] static std::expected<void, wifi::Error> enable_station(wifi::Country country = {}) noexcept;
  // On after enable_station(): the radio sleeps between the access point's beacons when little happens, so what others
  // send arrives later. Off suits a server, for more current.
  [[nodiscard]] static std::expected<void, wifi::Error> set_power_save(bool enabled) noexcept;

  // Empties `results` and fills it while poll() is called, for some 2 seconds. It must live until scan_finished() is no
  // longer false.
  [[nodiscard]] static std::expected<void, wifi::Error> start_scan(wifi::ScanResults& results) noexcept;
  // False while a scan runs. Timeout if it has not ended after 10 seconds; it is given up then.
  [[nodiscard]] static std::expected<bool, wifi::Error> scan_finished() noexcept;

  // Starts joining a network, open if `password` is empty. One that is WPA only cannot be joined. The outcome shows in
  // join_status() while poll() is called. Neither text is kept.
  [[nodiscard]] static std::expected<void, wifi::Error> join(
      std::string_view ssid, std::string_view password, wifi::Protection protection = wifi::Protection::Wpa2) noexcept;
  // Its effect may come a moment later, so give poll() some time before the next join().
  static void leave() noexcept;
  [[nodiscard]] static wifi::JoinStatus join_status() noexcept;

  // Makes a network of its own, on a channel from 1 to 11: open if `password` is empty, and otherwise for devices with
  // WPA2, or WPA with AES. Neither text is kept. While it runs this is refused as Busy, and it is NoResponse if the
  // chip does not say afterwards that the network is up and protected as asked. net::Net serves either this network or
  // a joined one. That the chip can do both at once has not been tried.
  static constexpr std::uint8_t kLastChannel = 11u;
  [[nodiscard]] static std::expected<void, wifi::Error> start_access_point(std::string_view ssid,
                                                                           std::string_view password,
                                                                           std::uint8_t channel = 6u,
                                                                           wifi::Country country = {}) noexcept;
  static void stop_access_point() noexcept;
  [[nodiscard]] static bool access_point_runs() noexcept;
  // How many devices have joined it: 8 are counted at most.
  [[nodiscard]] static std::expected<std::size_t, wifi::Error> access_point_clients() noexcept;

  // Ethernet frames, without their checksum. `receiver` runs inside poll() or any request: it must copy the frame and
  // call nothing here.
  using FrameReceiver = net::Link::Receiver;
  static void set_receiver(FrameReceiver receiver) noexcept;
  [[nodiscard]] static std::expected<void, wifi::Error> send_frame(std::span<const std::uint8_t> frame) noexcept;
  // The same for the access point's network.
  static void set_access_point_receiver(FrameReceiver receiver) noexcept;
  [[nodiscard]] static std::expected<void, wifi::Error> send_access_point_frame(
      std::span<const std::uint8_t> frame) noexcept;

  // The chip's address, all zeros while it does not run.
  [[nodiscard]] static std::array<std::uint8_t, 6> mac_address() noexcept;
};

static_assert(wifi::StationRadio<Cyw43>);

// The network that the chip has joined, for net::Net::start().
inline constexpr auto kLink = net::Link{
    .address = Cyw43::mac_address,
    .up =
        []() noexcept {
          return Cyw43::join_status() == wifi::JoinStatus::Joined;
        },
    .send =
        [](std::span<const std::uint8_t> frame) noexcept {
          return Cyw43::send_frame(frame).has_value();
        },
    .set_receiver = Cyw43::set_receiver,
    .poll = Cyw43::poll,
};

// The chip's own network, for net::Net::serve().
inline constexpr auto kAccessPointLink = net::Link{
    .address = Cyw43::mac_address,
    .up = Cyw43::access_point_runs,
    .send =
        [](std::span<const std::uint8_t> frame) noexcept {
          return Cyw43::send_access_point_frame(frame).has_value();
        },
    .set_receiver = Cyw43::set_access_point_receiver,
    .poll = Cyw43::poll,
};

// The driver's flags for a network: 1 needs a key, 2 announces WPA, 4 announces WPA2 or later.
[[nodiscard]] constexpr wifi::Security security_from_flags(std::uint32_t flags) noexcept {
  switch (flags & 6u) {
    case 6u:
      return wifi::Security::WpaWpa2;
    case 4u:
      return wifi::Security::Wpa2;
    case 2u:
      return wifi::Security::Wpa;
    default:
      return (flags & 1u) != 0u ? wifi::Security::Wep : wifi::Security::Open;
  }
}
// The same with the elements of the beacon, which say what "or later" is, and if a password is enough.
[[nodiscard]] constexpr wifi::Security security_of(std::uint8_t flags,
                                                   std::span<const std::uint8_t> elements) noexcept {
  const auto roughly = security_from_flags(flags);
  if (roughly != wifi::Security::Wpa2 && roughly != wifi::Security::WpaWpa2) {
    return roughly;
  }
  const auto exactly = wifi::security_from_elements(elements).value_or(roughly);
  const auto takes_wpa2 = exactly == wifi::Security::Wpa2 || exactly == wifi::Security::Wpa2Wpa3;
  return roughly == wifi::Security::WpaWpa2 && takes_wpa2 ? roughly : exactly;
}

// One of the chip's GPIOs as a drivers::OutputPin. init_output() starts the chip. OutputPin has no way to report that
// this failed: writes then do nothing (call Cyw43::start() first to find out why). Each write that changes the level
// is a request to the chip's firmware, not a register access.
template <unsigned Gpio, typename Radio = Cyw43>
class Cyw43GpioPin {
  static_assert(Gpio < Radio::kGpioCount, "The CYW43439 has WL_GPIO0..2");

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

}  // namespace cyw43

#endif
