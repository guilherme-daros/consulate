# `consulate::ble`

Bluetooth LE on any controller that takes HCI packets. Names no chip and no radio.

- `ble/Controller.hpp` — `Controller`: what a controller has to offer, as a table of functions for HCI packets. All of it is called from the main loop only.
- `ble/Advertiser.hpp` — `Advertiser`: a beacon, without connections, and `AdvertisingData`, which builds what it says. Header-only.
- `ble/Peripheral.hpp` — `Peripheral`: takes a connection and offers GATT services. They are declared at run time, up to 8 characteristics of 20 bytes, read, written and notified.
- `ble/Central.hpp` — `Central`: the other side. It scans, connects to one device, lists its services' characteristics (up to 16 services and 64 characteristics), reads, writes and subscribes, one request at a time. The connection to a bonded device is encrypted before the services are asked for, as it may give no answer otherwise. If the device refuses, the connection stays open: ask `encrypted()`.
- `ble/Pairing.hpp` — what both share for pairing: LE Secure Connections only, with a passkey or without one. The last four bonds are kept.
- `ble/BondStorage.hpp` — `BondStorage`: where the bonds are while the board is off, as a table of functions for one block of bytes. Without one they are in RAM only, so after a reset the devices have to pair again.

The advertiser's setup, the peripheral's connection, and the central's connection, request and pairing (side by side in one machine) are `boost::sml` state machines; `scripts/sml2uml` draws them.

A program is a `Central` or a `Peripheral`, not both. The `.cpp` files are compiled together with the upstream BTstack by `cmake/btstack.cmake`, configured by `config/`. BTstack has a licence of its own, for non-commercial use unless a chip maker grants more: see its `LICENSE`.
