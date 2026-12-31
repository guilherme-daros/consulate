# `consulate::wifi`

Joining a Wi-Fi network and staying on it, with any radio. Header-only; names no chip and no radio.

- `wifi/Radio.hpp` — what this library knows of a radio: `Error`, `Country`, `JoinStatus`, and the `StationRadio` concept, which a radio's library implements.
- `wifi/Station.hpp` — `Station<Radio>`: joins a WPA2 or open network, and joins it again when it is lost. A `boost::sml` state machine.
- `wifi/ScanResults.hpp` — `ScanResults`: the networks that a scan finds, one entry for each access point.
