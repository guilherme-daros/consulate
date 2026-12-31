#ifndef CONSULATE_BLE_PAIRING_HPP
#define CONSULATE_BLE_PAIRING_HPP

#include <cstdint>

namespace ble {

// How two devices agree on a key. Both ways are LE Secure Connections.
enum class Pairing : std::uint8_t {
  Refused,
  // Encrypts, without knowing who is on the other side: it keeps out who only listens.
  JustWorks,
  // One side shows six digits and the other types them in: that also keeps out who has not seen them. A Peripheral
  // shows them, a Central types them in.
  Passkey,
};

}  // namespace ble

#endif
