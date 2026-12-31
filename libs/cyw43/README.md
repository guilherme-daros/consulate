# `consulate::cyw43`

The Infineon CYW43439, a Wi-Fi and Bluetooth chip, for `consulate::wifi`, `consulate::net` and `consulate::ble`, on any processor. Built on the upstream `cyw43-driver`.

- `cyw43/Cyw43.hpp` — `Cyw43`: starts the chip, reaches its GPIOs, scans, joins networks (a `wifi::StationRadio`), and can be an access point. `Cyw43::wait()` lets the processor sleep until the chip has something to report. `Cyw43GpioPin<N>` is one of its GPIOs as a `drivers::OutputPin`. `cyw43::kLink` and `cyw43::kAccessPointLink` are its `net::Link`s.
- `cyw43/Bluetooth.hpp` — `Bluetooth`: starts the Bluetooth side. `cyw43::kController` is its `ble::Controller`.
- `cyw43/BtBus.hpp` — how HCI packets travel over the bus that Wi-Fi uses too.

`Cyw43.cpp` is compiled together with `cyw43-driver`, configured by `config/`. The processor's library gives the driver the rest: the bus, the power pin, the wait for the chip's interrupt line, a clock and the MAC address. Its build also has to link with `-Wl,--wrap=cyw43_cb_process_async_event`. Without that the linker says nothing, but an access point that does not answer is reported as another error.

`cyw43-driver` and the firmware it carries have a licence of their own: non-commercial use only, except with the processors that its `LICENSE.RP` names.
