# Compile times

Two measurements from December 2026: what the typed registers cost next to bare pointers, and what the real firmware
files spend their time on. The first found a cost that hardly shows in real files. The second found one that did:
`<chrono>`, now replaced by `consulate/time/Chrono.hpp`, which took **41%** off the CPU time of the firmware files.

## How it was measured

- `arm-none-eabi-g++` 14.2.1 with the flags of `cmake/toolchains/rp2040.cmake` and C++23, on WSL2 with 16 threads.
- Times are CPU seconds (user + system) of the compiler, with several compilers running at once.
- The machine was busy with other work. The same file varied by a factor of two or more between sessions, so **compare
  numbers within one table, never between tables**, and ignore small differences.

## 1. Typed registers against bare pointers

The same 4947 accesses to 1198 registers, on every RP2040 peripheral, written twice: with the typed registers, and with
literal addresses, shifts and masks (no include, no type of its own). Both are generated from the register headers. The
code is only compiled, never run. It lives in a separate repository, `consulate-compile-bench`, which is not published.

Everything in one file, consulate c6e3db8, lowest of 3 runs:

| Level | Headers only | Bare | Consulate | Ratio | Identical functions |
| --- | --- | --- | --- | --- | --- |
| `-O0` | 0.43 s | 0.47 s | 16.29 s | 35x | 0 of 38 |
| `-Os` | 0.40 s | 1.21 s | 11.47 s | 9.5x | 24 of 38 |
| `-O2` | 0.45 s | 1.20 s | 10.32 s | 8.6x | 38 of 38 |

One file per peripheral (33 files), lowest of 2 runs:

| Level | Bare | Consulate | Ratio |
| --- | --- | --- | --- |
| `-O0` | 4.08 s | 39.19 s | 9.6x |
| `-Os` | 4.14 s | 32.88 s | 7.9x |
| `-O2` | 3.21 s | 16.33 s | 5.1x |

Code size of the single file:

| Level | Bare | Consulate |
| --- | --- | --- |
| `-O0` | 74276 bytes | 638524 bytes |
| `-Os` | 47560 bytes | 52404 bytes |
| `-O2` | 49720 bytes | 49720 bytes |

- At `-O2` the abstraction costs nothing at run time: every function is byte-identical.
- At `-Os` GCC keeps some `write()` and `modify()` calls out of line: 14 functions differ, and the code is 10% larger.
- At `-O0` nothing is inlined, and the object has over 13000 extra sections, one for each small function.
- The register headers are not the problem: all of them together take under half a second.

### Where the time goes

Cost of each kind of access, after taking off the headers (lowest of 3 runs):

| Access | Count | Front end only | `-O0` | `-O2` |
| --- | --- | --- | --- | --- |
| `write()` | 885 | 6.87 ms | 14.35 ms | 8.45 ms |
| `modify()` | 565 | 1.47 ms | 4.18 ms | 2.98 ms |
| `set()`, `toggle()`, `clear()`, `clear_flags()` | 1046 | 0.36 ms | 0.78 ms | 0.64 ms |
| `read()` | 2451 | 0.46 ms | 1.77 ms | 1.23 ms |

`write()` grows with the number of fields (front end only):

| Fields | Calls | Each |
| --- | --- | --- |
| 1 | 456 | 1.3 ms |
| 2 to 4 | 127 | 2.6 ms |
| 5 to 8 | 162 | 3.0 ms |
| 9 to 16 | 78 | 9.9 ms |
| 17 to 32 | 18 | 15.1 ms |

Taking `write()` apart, for a file with only the `write()` calls (front end only, 5.86 s complete, 0.45 s of it headers):

| Body of `write()` | Time |
| --- | --- |
| Empty: only the field arguments are built | 2.55 s |
| Only the same-register assert | 2.55 s |
| Only the overlapping-fields assert | 2.79 s |
| Only the "value fits" check | 3.92 s |
| Only combining the values | 4.15 s |
| Everything | 5.86 s |

So the compile-time safety checks are nearly free. The cost is in building the arguments, in the "value fits" check
and in combining the values: each of these instantiates something for every field.

### What was tried, and not adopted

Rewrites of `libs/mmio`, on the single file. First set, lowest of 2 runs:

| Variant | `-O0` | `-Os` | `-O2` | `-O2` size |
| --- | --- | --- | --- | --- |
| Unchanged | 24.66 s | 17.25 s | 17.05 s | 49720 bytes |
| `__is_same` instead of `std::is_same_v` | 25.10 s | 17.09 s | 16.75 s | 49720 bytes |
| Overlap check as a sum compared with an OR | 25.31 s | 16.47 s | 16.35 s | 49720 bytes |
| One plain function for the "value fits" check | 22.69 s | 16.87 s | 15.99 s | 58924 bytes |
| The three above together | 23.47 s | 17.77 s | 16.32 s | 58924 bytes |
| One value type per register | 23.85 s | 23.47 s | 18.32 s | 275412 bytes |

Second set, with forced inlining, a single run:

| Variant | Front end only | `-O0` | `-Os` | `-O2` | Same as bare, `-Os` / `-O2` |
| --- | --- | --- | --- | --- | --- |
| Unchanged | 9.28 s | 18.87 s | 13.66 s | 14.84 s | 24 / 38 of 38 |
| Forced inlining | 9.72 s | 38.20 s | 12.84 s | 12.71 s | 38 / 38 |
| Forced inlining, check and combine in one step | 8.93 s | 57.28 s | 13.30 s | 11.57 s | 32 / 32 |
| Forced inlining, one value type per register | 6.22 s | 24.81 s | 12.87 s | 10.98 s | 38 / 38 |

- One value type per register is the only one that helps the front end much, but as tried it finds overlapping fields at
  run time instead of compile time. That check is worth more than the time, and on three real demos the gain was within
  the noise (8.6 s against 8.3 s).
- Forced inlining makes `-Os` code the same as bare pointers (47560 bytes, 9% smaller than now), but makes `-O0` twice as
  slow to compile and four times as large (2492722 bytes). It would be worth a look for code size, in optimised builds only.

## 2. The real firmware files

A real file makes few register accesses. Most of its time went to one standard header. Front end only, each header alone:

| Header | Time |
| --- | --- |
| `rp2040/board/Pico.hpp` (includes `<chrono>`) | 2.36 s |
| `<chrono>` | 1.70 s |
| `rp2040/hal/Timer.hpp` (includes `<chrono>`) | 1.66 s |
| `rp2040/regs/svd/All.hpp` (every register) | 0.48 s |
| `<functional>` | 0.44 s |
| `<algorithm>` | 0.30 s |
| `<string_view>` | 0.22 s |
| `<tuple>` | 0.18 s |
| `<span>` | 0.17 s |
| `<array>` | 0.13 s |
| `<optional>` | 0.10 s |

The whole of `demo/blink` took 2.31 s in the same session. `Timer.hpp`, `Watchdog.hpp`, `Periodic.hpp` and `TimerQueue.hpp`
all included `<chrono>`, so nearly every demo paid for it.

### Why `<chrono>` is slow

In C++20 it grew from a small duration library into calendars, time zones and text formatting. The same include:

| Header | Standard | Time | Headers | Lines |
| --- | --- | --- | --- | --- |
| `<chrono>` | C++17 | 0.07 s | 39 | 5288 |
| `<chrono>` | C++20 | 1.21 s | 187 | 61582 |
| `<chrono>` | C++23 | 1.22 s | 187 | 63100 |
| `<bits/chrono.h>` | C++17 | 0.07 s | 37 | 5278 |
| `<bits/chrono.h>` | C++20 | 0.10 s | 39 | 6754 |
| `<bits/chrono.h>` | C++23 | 0.09 s | 39 | 6806 |
| `<sstream>` | C++23 | 0.93 s | 169 | 48524 |
| `<format>` | C++23 | 0.88 s | 160 | 45440 |

- Formatting and parsing dates needs `<format>` and `<sstream>`, which bring strings and locales. The two overlap.
- The time zone database needs strings, vectors and smart pointers.
- About three quarters of the time is parsing. Most of the rest is templates that the headers instantiate themselves.

consulate uses durations, `duration_cast`, `time_point`, a clock and literals such as `10ms`, and none of the rest.

### The fix

`<bits/chrono.h>` is the part of libstdc++ that has only those; `<chrono>` itself starts by including it, so the types are the
same. It is an internal header, so only `consulate/time/Chrono.hpp` names it, and falls back to `<chrono>` where it does
not exist. What decides is the standard library, not the compiler:

- GCC, and clang with libstdc++ (the default on Linux): the light header. With clang 21, 0.11 s instead of 1.58 s.
- clang with libc++: the fallback, as fast or slow as before. Only the choice of the fallback was checked, as libc++ was not
  installed.

`tests/scripts/test_library_boundaries.py` fails if another file in `libs/` includes either header.

### Result

The 40 firmware files, each compiled once before and once after with the commands of the bare-metal build (`-Os`):

| | CPU time |
| --- | --- |
| Before | 179.6 s |
| After | 105.5 s (**41% less**) |

39 of the 40 object files are byte-identical. `demo/shell` has the same code and data; only the number GCC gave to an internal
table and the order of its sections differ.

Per file, from the trial before the change was made (light header put in front of `<chrono>`, a single run, 140.7 s against
83.8 s in total, 40% less):

| File | Before | After |
| --- | --- | --- |
| `demo/shell/Main.cpp` | 6.76 s | 4.43 s |
| `demo/usb_host_hid/Main.cpp` | 5.85 s | 3.07 s |
| `demo/sensors/Main.cpp` | 5.69 s | 4.09 s |
| `demo/uart_bootloader/Main.cpp` | 5.67 s | 4.91 s |
| `demo/async_console/Main.cpp` | 5.41 s | 2.75 s |
| `demo/adc_dma/Main.cpp` | 5.17 s | 2.79 s |
| `demo/async_multicore/Main.cpp` | 5.17 s | 3.28 s |
| `demo/multicore/BareMetalMain.cpp` | 4.89 s | 2.65 s |
| `demo/i2c_bus_scan/BareMetalMain.cpp` | 4.81 s | 3.07 s |
| `demo/usb_msc_midi/Main.cpp` | 4.71 s | 2.78 s |
| `demo/usb_serial/BareMetalMain.cpp` | 4.57 s | 2.59 s |
| `demo/i2s/Main.cpp` | 4.35 s | 2.83 s |
| `demo/ota/Main.cpp` | 4.26 s | 2.93 s |
| `demo/system/Main.cpp` | 4.25 s | 2.22 s |
| `demo/low_power/Main.cpp` | 4.24 s | 2.95 s |
| `demo/dma/Main.cpp` | 4.13 s | 2.71 s |
| `demo/watchdog/BareMetalMain.cpp` | 3.84 s | 2.44 s |
| `demo/usb_hid/Main.cpp` | 3.82 s | 2.12 s |
| `demo/rtc/BareMetalMain.cpp` | 3.80 s | 2.16 s |
| `demo/blink/Main.cpp` | 3.75 s | 2.28 s |
| `demo/adc/BareMetalMain.cpp` | 3.73 s | 1.96 s |
| `demo/pwm/Main.cpp` | 3.70 s | 1.45 s |
| `libs/rp2040/usb/TinyUsbHcd.cpp` | 3.65 s | 1.68 s |
| `demo/interp/Main.cpp` | 3.65 s | 2.16 s |
| `demo/pio_blink/Main.cpp` | 3.60 s | 2.06 s |
| `demo/uart/BareMetalMain.cpp` | 3.59 s | 2.11 s |
| `demo/ws2812/Main.cpp` | 3.59 s | 2.09 s |
| `demo/irq/BareMetalMain.cpp` | 3.58 s | 2.02 s |
| `demo/async_blink/Main.cpp` | 3.53 s | 1.91 s |
| `libs/rp2040/usb/TinyUsbDcd.cpp` | 3.23 s | 1.04 s |
| `libs/rp2040/boot/FaultHandler.cpp` | 2.71 s | 0.57 s |
| `libs/rp2040/usb/UsbHost.cpp` | 2.70 s | 1.03 s |
| `libs/rp2040/usb/AsyncUsbSerial.cpp` | 0.83 s | 0.90 s |
| `libs/rp2040/boot/Startup.cpp` | 0.80 s | 0.85 s |
| `libs/rp2040/usb/UsbCdcHidDescriptors.cpp` | 0.75 s | 0.69 s |
| `libs/rp2040/usb/UsbCdcDescriptors.cpp` | 0.60 s | 0.77 s |
| `libs/rp2040/usb/UsbCdcMscMidiDescriptors.cpp` | 0.56 s | 0.69 s |
| `libs/rp2040/usb/UsbMsc.cpp` | 0.40 s | 0.48 s |
| `libs/rp2040/usb/UsbHid.cpp` | 0.29 s | 0.25 s |
| `libs/rp2040/runtime/Freestanding.cpp` | 0.10 s | 0.10 s |

The last eight never included `<chrono>`: their differences show how large the noise is.

## Not done

- **A precompiled header for the demos.** With the old `<chrono>`, `demo/blink` went from 2.31 s to 0.70 s, but the precompiled
  header took 5.83 s to build. The gain overlaps with the change above, so measure again first.
- **`ccache`.** It does nothing for a first build, but makes unchanged files nearly free after a clean or a branch switch.
