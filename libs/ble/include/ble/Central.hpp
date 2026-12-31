#ifndef CONSULATE_BLE_CENTRAL_HPP
#define CONSULATE_BLE_CENTRAL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "ble/BondStorage.hpp"
#include "ble/Controller.hpp"
#include "ble/Pairing.hpp"

// The other side of Peripheral: it connects to a Bluetooth LE device and uses its GATT services. Link
// the library of Peripheral to use it. A program is a Central or a Peripheral, not both.
//
//   Central::init(controller, "my-board");  // of the chip's library, once the chip runs
//   Central::on_value(show);
//   Central::start();
//   while (true) {
//     Central::poll(now_ms);
//     // when Idle: Central::scan(), later Central::connect(Central::devices()[n]);
//     // when Connected and not busy(): Central::read(n), Central::write(n, bytes), Central::subscribe(n)
//   }
//
// - Everything is static and runs inside poll(), as in Peripheral.
// - One connection, and one request at a time: the next one when busy() is false.
// - A device's name and address are what it says they are. Pairing with a passkey is what tells who it is.
// - The first kMaxServices services and kMaxCharacteristics characteristics are listed; truncated() says if there are
//   more.
// - A device that asks for pairing does not get it: pair() is what starts it.
// - A device that fails to list its services, or leaves a request unanswered for 30 seconds, is disconnected.
// - The last four bonds are kept, in RAM, or with keep_bonds() where a reset leaves them.
// - The link to a bonded device is encrypted before the services are asked for. CONNECTED DOES NOT MEAN ENCRYPTED: a
//   stranger can take the device's address and refuse. Ask encrypted() before sending or believing what matters.
// - If only one side has kept the newest pairing (the power went while it was saved), the keys differ and every
//   connection ends at once. forget_bonds() and pairing again help.

namespace ble {

struct Central {
  static constexpr std::size_t kMaxDevices = 16u;
  static constexpr std::size_t kMaxServices = 16u;
  static constexpr std::size_t kMaxCharacteristics = 64u;
  static constexpr std::size_t kMaxWriteLength = 20u;
  static constexpr std::size_t kMaxNameLength = 29u;

  enum class State : std::uint8_t {
    Off,
    Starting,
    Idle,
    Scanning,
    Connecting,
    Discovering,  // connected, encrypting if the device is bonded, and asking for the services
    Connected,    // characteristics() is complete
    Failed,       // the controller cannot be reached; a reset of the board is the way out
  };

  // One that a scan has heard.
  struct Device {
    std::array<std::uint8_t, 6> address{};  // most significant byte first
    bool random_address = false;
    std::int8_t rssi = 0;
    std::array<char, kMaxNameLength> name_chars{};
    std::uint8_t name_length = 0u;
    std::array<std::uint16_t, 4> services{};  // the first 16-bit ones that it advertises
    std::uint8_t service_count = 0u;

    [[nodiscard]] std::string_view name() const noexcept { return {name_chars.data(), name_length}; }
    [[nodiscard]] bool offers(std::uint16_t service) const noexcept;
  };

  struct Characteristic {
    std::uint16_t service = 0u;              // 0: a 128-bit service
    std::uint16_t uuid = 0u;                 // 0: a 128-bit characteristic, in uuid128
    std::array<std::uint8_t, 16> uuid128{};  // most significant byte first
    bool read = false;
    bool write = false;
    bool notify = false;  // or indicate
  };

  // A value that was read or notified, of characteristics()[characteristic]. Called from poll().
  using ValueHandler = void (*)(std::size_t characteristic, std::span<const std::uint8_t> value) noexcept;

  // As Peripheral's; `name` is the Device Name that the other side may ask for.
  [[nodiscard]] static bool init(const Controller& controller, std::string_view name) noexcept;
  static void on_value(ValueHandler handler) noexcept;
  // Before start(). Without it pairing is refused. With Passkey, pair with enter_passkey().
  [[nodiscard]] static bool allow_pairing(Pairing pairing) noexcept;
  // Between init() and start(). Keeps the bonds in `storage`, which must outlive the program, and start() takes up
  // those that are in it. If allow_pairing() wants a passkey, those that were made without one are left out, and the
  // next pairing removes them from the storage too.
  [[nodiscard]] static bool keep_bonds(const BondStorage& storage) noexcept;
  // False if the storage failed to save the last pairing, which is lost at a reset then. Without keep_bonds() all are.
  [[nodiscard]] static bool bonds_kept() noexcept;
  // After start(), and not from a handler that is called by poll(). A link that is encrypted stays so until it ends,
  // and a pairing that is under way goes on and is kept. False before start(), or if
  // the storage failed: the bonds may be back after a reset then.
  [[nodiscard]] static bool forget_bonds() noexcept;
  [[nodiscard]] static std::size_t bond_count() noexcept;
  [[nodiscard]] static bool start() noexcept;
  static void poll(std::uint32_t now_ms) noexcept;

  [[nodiscard]] static State state() noexcept;

  // From Idle. Forgets the last scan's devices.
  [[nodiscard]] static bool scan() noexcept;
  static void stop_scan() noexcept;
  [[nodiscard]] static std::span<const Device> devices() noexcept;

  // From Idle or Scanning. Back to Idle if the device does not answer within 10 seconds.
  [[nodiscard]] static bool connect(const Device& device) noexcept;
  static void disconnect() noexcept;
  [[nodiscard]] static std::span<const Characteristic> characteristics() noexcept;
  [[nodiscard]] static bool truncated() noexcept;  // the device has more than characteristics() lists

  // Requests, on characteristics()[n]. False if one is running, or the characteristic does not allow it.
  [[nodiscard]] static bool read(std::size_t n) noexcept;  // to on_value(): up to 246 bytes, a longer one is cut
  [[nodiscard]] static bool write(std::size_t n, std::span<const std::uint8_t> value) noexcept;
  [[nodiscard]] static bool subscribe(std::size_t n) noexcept;  // values go to on_value()
  [[nodiscard]] static bool busy() noexcept;
  // How the last request ended: 0 if it went well, otherwise the ATT error. 0x05 and 0x0f ask for pairing.
  [[nodiscard]] static std::uint8_t error() noexcept;

  // Asks the device to pair. False on a link that is encrypted, or may become so by itself in a moment (Discovering).
  [[nodiscard]] static bool pair() noexcept;
  [[nodiscard]] static bool pairing() noexcept;  // under way
  // While the other side shows a passkey that is wanted here.
  [[nodiscard]] static bool passkey_wanted() noexcept;
  [[nodiscard]] static bool enter_passkey(std::uint32_t passkey) noexcept;
  [[nodiscard]] static bool encrypted() noexcept;
  // Connected to a device that was bonded when it connected, and not encrypted: it has refused. It may have forgotten
  // this side. pair() makes a new bond then, if need be at the second try. Until that, subscribe() is refused.
  [[nodiscard]] static bool lost_bond() noexcept;
};

}  // namespace ble

#endif
