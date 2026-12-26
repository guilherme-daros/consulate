# Pin ownership: no two ports on one pin

Status: **implemented and verified on a Pico**, in two checks that work together. `pins twice` in the shell demo is
reported on the next boot, and the demos that share a pin on purpose (`irq`, `rtc`, `multicore`, `low_power`) run without a
conflict.

- **At compile time, for what is listed** (option A below): `static_assert(rp2040::hal::pins_are_exclusive<...>())` in
  `rp2040/hal/PinPlan.hpp`. It is a function rather than the alias sketched below, as a `using` alias instantiates
  nothing and so would check nothing. The board checks its own defaults with it, and the demos that use several pins
  list them.
- **At run time, for every pin** (`rp2040/hal/PinClaims.hpp`): a `GpioPin` claims its GPIO when it is made and gives it
  back when it is destroyed. A second owner stops the CPU, and the next boot says which GPIO it was. This was chosen
  over option B: it catches a stray `GpioPin<N>` just the same, in any file and on either core, without turning `main`
  into a chain of `Pins` values. The price is that a conflict shows when the code runs instead of when it is built.

How the open questions at the end turned out: a pin is free again once its owner is destroyed; there is no type-level
set; GPIOs used outside `GpioPin` (`GpioPort` masks, the boot ROM) are not claimed. An interrupt handler or the other core
uses a pin it does not own with `hal::kUnowned`, for example `GpioPin<14>{hal::kUnowned}`.

The rest of this page is the outline as written.

## Where things stood (before option A)

- **Pins are checked per block.** `NativeUart`, `NativeI2c` and `NativeSpi` take their pins as template arguments and a
  `static_assert` rejects a pin the chip cannot route to that block (`rp2040::pinmap`). `PwmOutput<Pin>` and `Adc` do the same.
- **Nothing links two ports.** `NativeUart<0, 0, 1>` and another port on GP0 compile side by side, and a bare `GpioPin<0>`
  can be created any number of times (the constructor is public). A conflict shows up on the bench, not in the build.
- **The board checks its own defaults only.** `rp2040/board/Pico.hpp` has a `static_assert` that no two default ports,
  and no port and the LED, share a pin. It does not cover pins a program picks itself.

## Option A: `PinPlan` (declare the ports in one place)

Built as `pins_are_exclusive` in `PinPlan.hpp`; there is no `PinPlan` type.

```cpp
using Plan = rp2040::hal::PinPlan<board::pico::Uart0, board::pico::I2c0, board::pico::Uart1>;
```

- A `PinPlan<Ports...>` collects the pins of every listed port and fails to compile on a duplicate. Each port type
  would expose its pins as a constexpr list (`Port::kPins`).
- No change to the HAL types or to `GpioPin`; demos can adopt it one at a time.
- It only checks what is listed, so a stray `GpioPin<0>` elsewhere is not caught.

## Option B: claim (pins as owned values, the way Embassy does it)

```cpp
auto pins = rp2040::board::pico::Pins{};                 // every free pin, in the type
auto [uart0, pins1] = std::move(pins).claim<Uart0>();    // GP0, GP1 -> removed from the free set
auto [i2c0,  pins2] = std::move(pins1).claim<I2c0>();
auto [uart1, pins3] = std::move(pins2).claim<Uart1>();
// std::move(pins3).claim<Uart0>()  -> compile error: GP0 is already claimed
```

- `Pins<FreeMask>` carries the set of still-free pins as a template parameter (a 30-bit mask). `claim<Port>()` requires
  that all of the port's pins are in the set, and returns the built port plus a `Pins` with those bits cleared.
- `GpioPin<N>` gets a private constructor so only `Pins` can make one.
- A conflict is a compile error at the second `claim`, with a message that can name the pin.

### How Embassy (Rust) does it

- `embassy_rp::init()` returns a `Peripherals` struct whose fields (`PIN_0`, `PIN_1`, `UART0`, ...) are each their own type.
  `init` runs once (a run-time flag; a second call panics).
- Drivers take the pins by value: `Uart::new(p.UART0, p.PIN_0, p.PIN_1, ...)`. Moving `p.PIN_0` out of the struct means a
  second use is "use of moved value", checked by the compiler.
- Which pin fits which block is a trait (`TxPin<UART0>` is implemented for `PIN_0`), the same job as our `pinmap`
  `static_assert`s.
- Dropping a driver puts its pins back to a disabled state; newer versions wrap pins in `Peri<'d, T>` so a driver can
  borrow one and give it back.
- Interrupt handlers get a handle without owning the pin through `unsafe { T::steal() }`.

### What C++ lacks, and what that changes

- Rust rejects use of a moved-from value. C++ does not, so a moved-from `Pins` variable stays usable. The design relies on
  the returned `Pins` (the typestate) being the one used from then on. `clang-tidy`'s use-after-move check can back that up.
- Interrupt handlers need an explicit, unsafe, non-owning `pin_view<N>()`. The `irq` demo builds `GpioPin<kButtonPin>`
  inside its handler today.

## What option B touches

- Every user of a pin: `PwmOutput<Pin>`, `Adc`, `OnboardLed`, `GpioPort`, and the demos that use `GpioPin<N>` directly (the
  `sensors` bus-clear code, button and select pins in `irq` and `uart_bootloader`).
- `GpioPin` construction in the host tests (they use the simulated-registers constructor, so this would need a test-only
  way in; `tests/support/PinBoard.hpp` and `SimulatedBoard.hpp` are the natural place).
- `main` becomes a chain of `pins`, `pins1`, `pins2`, which reads less simply than `auto uart = Uart0{}`.
- A simulated `Pins` for `tests/support/SimulatedBoard.hpp`, so tests keep parity with firmware.

## Choosing

| | `PinPlan` | claim |
|---|---|---|
| Catches two listed ports on one pin | yes | yes |
| Catches a stray `GpioPin<N>` elsewhere | no | yes (cannot be built any other way) |
| Changes to HAL types | small (`kPins` per port) | large (every pin user) |
| Adoption | one demo at a time | all at once |
| Reading of `main` | one extra declaration | a chain of `Pins` values |

Starting with `PinPlan` loses nothing: its `kPins` lists are what `claim` would need, so it can grow into option B.

## Open questions

- How should `claim` handle pins that a port releases when it is destroyed (`deinit`, or a destructor), so a pin can be
  reused later in the program?
- Should the type-level free set be a bitmask or a parameter pack of pin numbers? A mask is shorter to write and compile;
  a pack gives better error messages.
- Pins used by something outside the HAL (the USB stack, the bootloader's fixed `kForceBootPin` and `kSlotSelectPin`):
  are they claimed up front by `Pins`, or left out of the free set?
