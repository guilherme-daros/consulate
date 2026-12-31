#ifndef CONSULATE_BLE_PERIPHERAL_HPP
#define CONSULATE_BLE_PERIPHERAL_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "ble/BondStorage.hpp"
#include "ble/Controller.hpp"
#include "ble/Pairing.hpp"

// A Bluetooth LE peripheral: it advertises, takes one connection at a time, and offers GATT services that
// the other side reads, writes and subscribes to. The stack is the upstream BTstack (cmake/btstack.cmake). Link its
// library to use it.
//
//   Peripheral::init(controller, "my-board");  // of the chip's library, once the chip runs
//   Peripheral::add_service(0x181a);
//   const auto temperature = Peripheral::add_characteristic(0x2a6e, {.read = true, .notify = true}, first);
//   Peripheral::start(advertisement.bytes());
//   while (true) {
//     Peripheral::poll(now_ms);  // calls the controller's poll() too
//     Peripheral::set_value(*temperature, latest);
//   }
//
// - BTstack keeps one global state, so everything here is static, and nothing can be taken back.
// - Everything runs inside poll(), from one core: never call it from an interrupt handler.
// - Anyone in range may connect. A characteristic is open to all of them unless its Access says `secure`, which takes
//   an encrypted link: allow_pairing() says how the other side gets one. Pairing is LE Secure Connections only.
// - The last four bonds are kept, in RAM, or with keep_bonds() where a reset leaves them. Without keep_bonds(), the
//   other side has to forget the device after a reset and pair again.
// - If only one side has kept the newest pairing (the power went while it was saved), the keys differ and every
//   connection ends at once. Both have to forget each other then, and pair again.
// - A subscription ends with the connection, also that of a bonded device.
// - Without a passkey, a stranger can claim the address of a bonded device, pair, and take its bond's place.

namespace ble {

struct Peripheral {
  static constexpr std::size_t kMaxCharacteristics = 8u;
  static constexpr std::size_t kMaxValueLength = 20u;  // what fits the smallest packet
  static constexpr std::size_t kMaxNameLength = 20u;

  enum class State : std::uint8_t {
    Off,
    Starting,
    Advertising,
    Connected,
    Failed,  // the controller cannot be reached, so nobody is subscribed; a reset of the board is the way out
  };

  struct Access {
    bool read = false;
    bool write = false;
    bool notify = false;
    bool secure = false;  // reading, writing and subscribing take a paired, encrypted link
  };

  using Pairing = ble::Pairing;

  struct Characteristic {
    std::uint8_t index = 0u;
  };

  // What the other side wrote; it is the characteristic's value already. Called from poll().
  using WriteHandler = void (*)(std::span<const std::uint8_t> value) noexcept;

  // Sets the stack up on a controller that runs; `name` is the Device Name. Once. False if it was done before, `name`
  // is empty or too long, or the controller takes only packets that are too short.
  [[nodiscard]] static bool init(const Controller& controller, std::string_view name) noexcept;

  // Between init() and start(), and before the secure characteristics, after which it is false. Without it pairing is
  // refused.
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

  // Between init() and start(). Characteristics belong to the service added last. UUIDs are the 16-bit ones that the
  // Bluetooth SIG assigns. False, or nothing, if there is no room or the arguments make no sense.
  [[nodiscard]] static bool add_service(std::uint16_t uuid) noexcept;
  [[nodiscard]] static std::optional<Characteristic> add_characteristic(std::uint16_t uuid, Access access,
                                                                        std::span<const std::uint8_t> value,
                                                                        WriteHandler on_write = nullptr) noexcept;

  // Sets the server up; the first poll() powers the stack on. It advertises `advertisement`, at most 31 bytes
  // (ble/Advertiser.hpp's AdvertisingData builds one). It goes on advertising after a connection ends.
  [[nodiscard]] static bool start(std::span<const std::uint8_t> advertisement) noexcept;

  // Runs the stack. `now_ms` is a millisecond clock that may wrap around.
  static void poll(std::uint32_t now_ms) noexcept;

  // The new value, told to the other side if it has subscribed. False if it is too long.
  static bool set_value(Characteristic characteristic, std::span<const std::uint8_t> value) noexcept;
  [[nodiscard]] static bool subscribed(Characteristic characteristic) noexcept;

  [[nodiscard]] static State state() noexcept;

  // The number to show, 0 to 999999, while a pairing waits for it to be typed in.
  [[nodiscard]] static std::optional<std::uint32_t> passkey() noexcept;
  // Whether the connection there is, if any, is encrypted.
  [[nodiscard]] static bool encrypted() noexcept;
};

}  // namespace ble

#endif
