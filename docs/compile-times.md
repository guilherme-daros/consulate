# Compile times

Two measurements from December 2026: what the typed registers cost next to bare pointers, and what the real firmware
files spend their time on. The first found a cost that hardly shows in real files. The second found one that did:
`<chrono>`, now replaced by `consulate/time/Chrono.hpp`, which took **40%** off the CPU time of the firmware files.

## How it was measured

- `arm-none-eabi-g++` 14.2.1 with the flags of `cmake/toolchains/rp2040.cmake` and C++23, on WSL2 with 16 threads.
- Times are CPU seconds (user + system) of the compiler, on an AMD Ryzen AI 7 350. Every number is the lowest of several
  runs, with nothing else running and one compiler at a time.
- One file was compiled between the stages of the main runs to see that the CPU kept its speed: 3.71 s to 3.88 s.
- Differences below about 5% are noise, and below about 10% at `-O0`.

## 1. Typed registers against bare pointers

The same 4947 accesses to 1198 registers, on every RP2040 peripheral, written twice: with the typed registers, and with
literal addresses, shifts and masks (no include, no type of its own). Both are generated from the register headers. The
code is only compiled, never run. `scripts/compile-bench` does all of it:

```bash
./scripts/compile-bench --runs 5 --jobs 1           # everything in one file
./scripts/compile-bench --runs 5 --jobs 1 --split   # one file per peripheral
./scripts/compile-bench --check                     # only: is the machine code the same at -O2?
```

CI runs the check, so that a change to `libs/mmio` cannot make these accesses cost more than bare pointers without
anyone noticing. It covers `-O2` only, not the `-Os` that the firmware is built with, and values that are constants. A
value known only at run time does cost more, because it is checked to fit its field. The check also compiles the mask
functions (`set_mask()` and so on), which are not in the times. CI does not measure times, which vary too much on shared
machines.

Everything in one file, lowest of 5 runs:

| Level | Headers only | Bare | Consulate | Ratio | Identical functions |
| --- | --- | --- | --- | --- | --- |
| `-O0` | 0.16 s | 0.18 s | 5.84 s | 32x | 0 of 38 |
| `-Os` | 0.14 s | 0.46 s | 3.84 s | 8.4x | 24 of 38 |
| `-O2` | 0.14 s | 0.48 s | 3.84 s | 7.9x | 38 of 38 |

One file per peripheral (33 files), lowest of 5 runs:

| Level | Bare | Consulate | Ratio |
| --- | --- | --- | --- |
| `-O0` | 0.46 s | 4.72 s | 10.4x |
| `-Os` | 0.78 s | 3.07 s | 3.9x |
| `-O2` | 0.79 s | 3.08 s | 3.9x |

Code size of the single file:

| Level | Bare | Consulate |
| --- | --- | --- |
| `-O0` | 74276 bytes | 638524 bytes |
| `-Os` | 47560 bytes | 52404 bytes |
| `-O2` | 49720 bytes | 49720 bytes |

- At `-O2` the abstraction costs nothing at run time: every function is byte-identical.
- At `-Os` GCC keeps some `write()` and `modify()` calls out of line: 14 functions differ, and the code is 10% larger.
- At `-O0` nothing is inlined, and the object has over 13000 extra sections, one for each small function.
- The register headers are not the problem: all of them together take 0.14 s.

### Where the time goes

Cost of each kind of access, after taking off the headers (lowest of 3 runs):

| Access | Count | Front end only | `-O0` | `-O2` |
| --- | --- | --- | --- | --- |
| `write()` | 885 | 1.28 ms | 3.63 ms | 2.05 ms |
| `modify()` | 565 | 0.39 ms | 1.37 ms | 0.89 ms |
| `set()`, `toggle()`, `clear()`, `clear_flags()` | 1046 | 0.12 ms | 0.26 ms | 0.22 ms |
| `read()` | 2451 | 0.16 ms | 0.46 ms | 0.35 ms |

`write()` grows with the number of fields (front end only, lowest of 5 runs):

| Fields | Calls | Each |
| --- | --- | --- |
| 1 | 456 | 0.26 ms |
| 2 to 4 | 127 | 0.44 ms |
| 5 to 8 | 162 | 0.73 ms |
| 9 to 16 | 78 | 2.27 ms |
| 17 to 32 | 18 | 3.91 ms |

Taking `write()` apart, for a file with only the `write()` calls (front end only, lowest of 5 runs, 0.15 s of it
headers):

| Body of `write()` | Time |
| --- | --- |
| Empty: only the field arguments are built | 0.63 s |
| Only the same-register assert | 0.65 s |
| Only the overlapping-fields assert | 0.81 s |
| Only the "value fits" check | 0.90 s |
| Only combining the values | 0.95 s |
| Everything | 1.26 s |

The same-register check is free, and the overlap check costs little when it is there with the rest (removing its loop in
the next section gains nothing). The cost is in building the arguments, in the "value fits" check and in combining the
values: each of these instantiates something for every field.

### What was tried, and not adopted

Rewrites of `libs/mmio`, on the single file, lowest of 2 runs:

| Variant | Front end only | `-O0` | `-Os` | `-O2` |
| --- | --- | --- | --- | --- |
| Unchanged | 1.97 s | 5.85 s | 3.83 s | 3.74 s |
| `__is_same` instead of `std::is_same_v` | 1.95 s | 5.58 s | 3.86 s | 3.86 s |
| Overlap check as a sum compared with an OR | 1.95 s | 5.40 s | 3.90 s | 3.83 s |
| One plain function for the "value fits" check | 1.84 s | 5.18 s | 4.25 s | 3.90 s |
| The three above together | 1.85 s | 5.01 s | 4.28 s | 3.80 s |
| One value type per register | 1.47 s | 6.22 s | 6.56 s | 6.37 s |
| Forced inlining | 2.03 s | 12.45 s | 3.62 s | 3.62 s |
| Forced inlining, check and combine in one step | 1.75 s | 21.08 s | 3.50 s | 3.51 s |
| Forced inlining, one value type per register | 1.50 s | 8.13 s | 3.52 s | 3.51 s |

Their code size in bytes, and how many of the 38 functions are identical to the bare version:

| Variant | `-O0` | `-Os` | `-O2` |
| --- | --- | --- | --- |
| Unchanged | 638524 | 52404 (24) | 49720 (38) |
| `__is_same` instead of `std::is_same_v` | 638524 | 52404 (24) | 49720 (38) |
| Overlap check as a sum compared with an OR | 638524 | 52404 (24) | 49720 (38) |
| One plain function for the "value fits" check | 620804 | 101954 (12) | 58924 (37) |
| The three above together | 620804 | 101954 (12) | 58924 (37) |
| One value type per register | 1486374 | 294336 (20) | 275412 (25) |
| Forced inlining | 2492722 | 47560 (38) | 49720 (38) |
| Forced inlining, check and combine in one step | 4441778 | 46044 (32) | 47736 (32) |
| Forced inlining, one value type per register | 2247702 | 47560 (38) | 49720 (38) |

- No variant saves more than 9% at `-Os` or `-O2`, even in this file made of nothing but register accesses.
- One value type per register helps the front end most (25%), but without forced inlining GCC leaves it out of line, and the
  code is five times larger. As tried, it also finds overlapping fields at run time instead of compile time. That
  check is worth more than the time.
- Forced inlining makes `-Os` code the same as bare pointers (47560 bytes, 9% smaller than now), but makes `-O0` twice as
  slow to compile and four times as large (2492722 bytes). It would be worth a look for code size, in optimised builds only.

## 2. The real firmware files

A real file makes few register accesses. Much of its time went to one standard header. Front end only, each header alone,
lowest of 5 runs:

| Header | Time |
| --- | --- |
| `rp2040/board/Pico.hpp` (includes `<chrono>`) | 0.83 s |
| `rp2040/hal/Timer.hpp` (includes `<chrono>`) | 0.58 s |
| `<chrono>` | 0.56 s |
| `<functional>` | 0.15 s |
| `rp2040/regs/svd/All.hpp` (every register) | 0.14 s |
| `<algorithm>` | 0.10 s |
| `<string_view>` | 0.07 s |
| `<tuple>` | 0.06 s |
| `<span>` | 0.06 s |
| `<array>` | 0.05 s |
| `<optional>` | 0.04 s |

The whole of `demo/blink` took 0.85 s in the same session. `Timer.hpp`, `Watchdog.hpp`, `Periodic.hpp` and `TimerQueue.hpp`
all included `<chrono>`, so nearly every demo paid for it.

### Why `<chrono>` is slow

In C++20 it grew from a small duration library into calendars, time zones and text formatting. The same include:

| Header | Standard | Time | Headers | Lines |
| --- | --- | --- | --- | --- |
| `<chrono>` | C++17 | 0.04 s | 39 | 5288 |
| `<chrono>` | C++20 | 0.55 s | 187 | 61582 |
| `<chrono>` | C++23 | 0.56 s | 187 | 63100 |
| `<bits/chrono.h>` | C++17 | 0.03 s | 37 | 5278 |
| `<bits/chrono.h>` | C++20 | 0.04 s | 39 | 6754 |
| `<bits/chrono.h>` | C++23 | 0.04 s | 39 | 6806 |
| `<sstream>` | C++23 | 0.41 s | 169 | 48524 |
| `<format>` | C++23 | 0.40 s | 160 | 45440 |

- Formatting and parsing dates needs `<format>` and `<sstream>`, which bring strings and locales. The two overlap.
- The time zone database needs strings, vectors and smart pointers.
- About three quarters of the time is parsing. Most of the rest is templates that the headers instantiate themselves.

consulate uses durations, `duration_cast`, `time_point`, a clock and literals such as `10ms`, and none of the rest.

### The fix

`<bits/chrono.h>` is the part of libstdc++ that has only those; `<chrono>` itself starts by including it, so the types are the
same. It is an internal header, so only `consulate/time/Chrono.hpp` names it, and falls back to `<chrono>` where it does
not exist. What decides is the standard library, not the compiler:

- GCC, and clang with libstdc++ (the default on Linux): the light header. With clang 21, 0.05 s instead of 0.66 s.
- clang with libc++: the fallback, as fast or slow as before. Only the choice of the fallback was checked, as libc++ was not
  installed.

`tests/scripts/test_library_boundaries.py` fails if another file in `libs/` includes either header.

### Result

The 40 firmware files, before and after in turn, lowest of 3 runs, with the commands of the bare-metal build (`-Os`):

| | CPU time |
| --- | --- |
| Before | 39.3 s |
| After | 23.4 s (**40% less**) |

39 of the 40 object files are byte-identical. `demo/shell` has the same code and data; only the number GCC gave to an internal
table and the order of its sections differ.

Per file:

| File | Before | After |
| --- | --- | --- |
| `demo/shell/Main.cpp` | 1.91 s | 1.40 s |
| `demo/uart_bootloader/Main.cpp` | 1.71 s | 1.16 s |
| `demo/sensors/Main.cpp` | 1.53 s | 1.06 s |
| `demo/i2c_bus_scan/BareMetalMain.cpp` | 1.47 s | 0.92 s |
| `demo/low_power/Main.cpp` | 1.39 s | 0.86 s |
| `demo/ota/Main.cpp` | 1.38 s | 0.86 s |
| `demo/i2s/Main.cpp` | 1.37 s | 0.87 s |
| `demo/async_multicore/Main.cpp` | 1.37 s | 0.86 s |
| `demo/usb_host_hid/Main.cpp` | 1.35 s | 0.86 s |
| `demo/usb_msc_midi/Main.cpp` | 1.33 s | 0.83 s |
| `demo/async_console/Main.cpp` | 1.30 s | 0.80 s |
| `demo/dma/Main.cpp` | 1.22 s | 0.75 s |
| `demo/system/Main.cpp` | 1.20 s | 0.71 s |
| `demo/rtc/BareMetalMain.cpp` | 1.18 s | 0.69 s |
| `demo/adc_dma/Main.cpp` | 1.18 s | 0.69 s |
| `demo/multicore/BareMetalMain.cpp` | 1.16 s | 0.68 s |
| `demo/usb_serial/BareMetalMain.cpp` | 1.15 s | 0.67 s |
| `demo/usb_hid/Main.cpp` | 1.14 s | 0.66 s |
| `demo/pio_blink/Main.cpp` | 1.13 s | 0.63 s |
| `demo/irq/BareMetalMain.cpp` | 1.12 s | 0.63 s |
| `demo/ws2812/Main.cpp` | 1.12 s | 0.66 s |
| `demo/uart/BareMetalMain.cpp` | 1.12 s | 0.62 s |
| `demo/watchdog/BareMetalMain.cpp` | 1.10 s | 0.63 s |
| `demo/interp/Main.cpp` | 1.10 s | 0.63 s |
| `demo/adc/BareMetalMain.cpp` | 1.04 s | 0.54 s |
| `libs/rp2040/usb/TinyUsbHcd.cpp` | 0.97 s | 0.47 s |
| `demo/async_blink/Main.cpp` | 0.95 s | 0.47 s |
| `demo/pwm/Main.cpp` | 0.92 s | 0.41 s |
| `demo/blink/Main.cpp` | 0.90 s | 0.41 s |
| `libs/rp2040/usb/TinyUsbDcd.cpp` | 0.83 s | 0.30 s |
| `libs/rp2040/usb/UsbHost.cpp` | 0.80 s | 0.30 s |
| `libs/rp2040/boot/FaultHandler.cpp` | 0.65 s | 0.14 s |
| `libs/rp2040/usb/UsbCdcHidDescriptors.cpp` | 0.21 s | 0.21 s |
| `libs/rp2040/usb/UsbCdcMscMidiDescriptors.cpp` | 0.19 s | 0.19 s |
| `libs/rp2040/usb/AsyncUsbSerial.cpp` | 0.19 s | 0.20 s |
| `libs/rp2040/usb/UsbCdcDescriptors.cpp` | 0.18 s | 0.18 s |
| `libs/rp2040/boot/Startup.cpp` | 0.18 s | 0.18 s |
| `libs/rp2040/usb/UsbMsc.cpp` | 0.13 s | 0.13 s |
| `libs/rp2040/usb/UsbHid.cpp` | 0.10 s | 0.09 s |
| `libs/rp2040/runtime/Freestanding.cpp` | 0.03 s | 0.02 s |

The last eight never included `<chrono>`: they did not change.

## Not done

- **A precompiled header for the demos.** `demo/blink` would go from 0.40 s to 0.06 s, on top of the change above (before
  it, from 0.87 s to 0.26 s). The precompiled header takes 1.37 s to build, so it pays when a few files share it.
- **`ccache`.** It does nothing for a first build, but makes unchanged files nearly free after a clean or a branch switch.
