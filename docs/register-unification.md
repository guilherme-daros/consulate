# Plan: one register set (`regs/svd/` only)

Status: **planned, not started.** Indexed in [planned-work.md](planned-work.md).

## Why

`libs/rp2040/include/rp2040/regs/` holds two register sets for the same silicon:

- 13 hand-written headers (`Adc`, `Clocks`, `IoBank0`, `Nvic`, `PadsBank0`, `Pll`, `Pwm`, `Resets`, `Sio`, `Timer`,
  `Uart`, `Watchdog`, `Xosc`; about 1,600 lines), written first.
- `regs/svd/`: 31 headers generated from `RP2040.svd` by `scripts/internal/svd2mmio` (about 13,700 lines), covering
  every peripheral instance.

For eleven peripherals both exist and describe the same registers (compare `regs/Resets.hpp` with
`regs/svd/Resets.hpp`: same `Reset`, `Wdsel` and `Done` registers, same bits). Nothing but review keeps them in step, and
a HAL author has to know which of the two a given HAL uses. The HALs for Adc, Clocks, Gpio, Pwm, Resets, Timer, Uart
and Watchdog, `Nvic`, the boot code and some tests use the hand-written set (18 files include it); about a dozen other
HALs and demos already use only `svd/`.

## What the hand-written files hold besides layouts

The generated headers have raw `FlagField`s and bit fields. The hand-written ones also carry the typed vocabulary the
HALs are written against, and that must not be lost:

- `Resets.hpp`: `ResetBlock`, `reset_bit()`, `kResetMask<...>`, `kAllResetsMask`.
- `Clocks.hpp`: `ClockId`, `kClockCount`, `ClkRefSrc`, `ClkSysSrc` and the aux source enums.
- `IoBank0.hpp`: `GpioFunction`, `SignalOverride`, `kNumBank0Gpios`.
- `PadsBank0.hpp`: `PadVoltage`, `DriveStrength`, `SlewRate`.
- `Uart.hpp`: `WordLength`, `StopBits`, `ParitySelect`, `FifoLevel`.
- `Adc.hpp`, `Pwm.hpp`, `Timer.hpp`, `Xosc.hpp`: `AdcInput`, `PwmDivMode`, `kNumPwmSlices`, `kNumTimerAlarms`,
  `XoscEnable`, `XoscFreqRange`, `XoscDormantMode`.

## Target

1. `regs/svd/` is the only place register structs are defined.
2. The typed enums and constants move out of the hand-written register files into small headers that describe meaning
   and not layout, next to the HAL that uses them (or under a `regs/types/` directory).
3. The hand-written register headers are deleted, one peripheral at a time, as their users move.

## Open questions (not checked yet)

- **Typed fields.** Does `svd2mmio` emit enum-typed fields? If not, `Uart` and `Clocks` lose type safety on fields such
  as `WordLength` unless the generator gets an override file mapping SVD fields to enums. That override file is probably
  the main piece of work.
- **Names.** Generated names differ from hand-written ones (`Busctrl` and `Syscfg` against `ResetBlock::BusCtrl` and
  `SysCfg`), so call sites change and so does anything that mentions them in docs.
- **`Nvic.hpp` and `Scb`.** Hand-written, used in 5 places; the generated `Ppb.hpp` covers the same block. Needs a closer
  look, including the non-APB access rules (never use the APB atomic aliases on `SIO`, `PPB`, `SSI` or
  `USB_DEVICE_DPRAM`).
- **Layout checks.** The hand-written files carry `sizeof`/`offsetof` `static_assert`s; the generated ones have their
  own. Confirm nothing is lost when a hand-written file goes.

## Order of work

1. **First slice, to prove the approach:** `Watchdog`, `Xosc`, and `Resets` with its `ResetBlock` vocabulary.
2. The overrides mechanism in `svd2mmio`, if the open question on typed fields needs it.
3. The larger blocks: `Timer`, `Sio`, `Uart`, `Clocks`, `Adc`, `Pwm`, `IoBank0`, `PadsBank0`, `Pll`.
4. `Nvic` and `Scb` against `Ppb.hpp`.
5. Delete the empty hand-written headers; update `docs/architecture.md` (it describes the two layers) and the README
   tree.

## Done when

- `regs/` contains no hand-written register structs, only `svd/` and the vocabulary headers.
- The host tests and the bare-metal build pass at every step (0 warnings), and the generated headers are reproducible
  with `scripts/internal/svd2mmio` from `RP2040.svd`.
- Behaviour is checked on a board at least for clocks, UART, timer and reset, since those are the paths that a wrong
  field mapping would break first.
