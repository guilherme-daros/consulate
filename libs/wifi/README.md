# `consulate::wifi`

Joining a Wi-Fi network and staying on it, with any radio. Header-only; names no chip and no radio.

- `wifi/Radio.hpp` — what this library knows of a radio: `Error`, `Country`, `JoinStatus`, and the `StationRadio` concept, which a radio's library implements.
- `wifi/Station.hpp` — `Station<Radio>`: joins a WPA2, WPA3 or open network, and joins it again when it is lost. No WPA3 network has been joined yet, only asked for. A `boost::sml` state machine.
- `wifi/ScanResults.hpp` — `ScanResults`: the networks that a scan finds, one entry for each access point.
- `wifi/Rsn.hpp` — tells WPA2 from WPA3 in what an access point announces, for radios whose driver does not.
