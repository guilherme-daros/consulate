# A/B application slots, the slot table and rollback

The bootloader keeps two application slots and a small table in flash that says which one boots and in which state each
slot is. An update is written to the *inactive* slot and activated as a **trial**; if the new application does not
confirm itself, the bootloader boots the previous slot again. Nothing is copied: both images stay in place and rollback
is one table record.

Code: `libs/rp2040/include/rp2040/boot/` — `Layout.hpp` (addresses), `SlotTable.hpp` (records, state machine, flash
journal), `UartBootProtocol.hpp` (host commands; `BootSlots.hpp` picks the slot to boot, `SlotRecords.hpp` changes the table,
`SlotInstaller.hpp` and `SignatureCheck.hpp` install an image), `AppSlot.hpp` (what an application calls),
`SavedRecord.hpp` (an application's own data in the spare flash). Host tool: `scripts/flash`.

## Flash layout

| Region | Address | Size |
| --- | --- | --- |
| Bootloader (boot2 + code) | `0x10000000` | 48 KB (about 28 KB used, 8 KB of it the signature check) |
| Slot table (two sectors) | `0x1000C000` | 8 KB |
| Spare: an application's own data (`demo/ota_wifi` keeps its network and its update server in the first sector, the Bluetooth demos their bonds in the second). Not there for a `.uf2` that runs without the bootloader: that one has its own code here (`has_spare_flash()`) | `0x1000E000` | 8 KB |
| Slot A (`<Name>App`) | `0x10010000` | 992 KB |
| Slot B (`<Name>AppB`) | `0x10108000` | 992 KB |

The addresses are the *defaults a blank table is formatted with*; the table stores each slot's offset and size, so the
bootloader code does not depend on them. Applications are not position-independent, so a plain `.bin` only runs in the
slot it was linked for (`flash` picks that slot from its reset vector); a `.rpimg` installs into either (below).
How much of a slot the applications take: [app-size.md](app-size.md).

## Slot states

`Empty` (no image) → `Written` (CRC verified, not activated) → `Trial` (activated, up to 3 boots to confirm) →
`Confirmed`; a trial that never confirms, or an invalid image, becomes `Bad`.

- **Erasing or writing a slot** makes it `Empty` first (so a power cut never leaves a `Written` slot holding half an
  image). The running slot, and the fallback while a trial runs, are protected: the bootloader answers `SlotBusy` unless
  the host passes the force flag (`flash --force`).
- **`Verify`** marks a slot `Written` (with the image size and CRC32).
- **`Activate(slot, trial)`** makes a `Written` or `Confirmed` slot the one to boot. Without `trial` it is `Confirmed` at
  once (the development workflow); with `trial` it gets `boots_left = 3`, and the slot that was active becomes the
  `fallback`.
- **Boot** (power-up): a `Confirmed` active slot boots as is. A `Trial` slot spends one of its boots and boots; with no
  boots left, or with an invalid vector table, it is marked `Bad` and the `Confirmed` fallback becomes active. If nothing
  is bootable the bootloader stays up for the host.
- **`confirm()`** (called by the application): `Trial → Confirmed`. A HardFault in a trial reboots through the watchdog
  (`FAULT_REPORT`), which spends a trial boot, so a crashing update rolls back by itself.
- **`Rollback`**: the `Confirmed` fallback becomes active; a `Trial` slot becomes `Bad`, a `Confirmed` one becomes the new
  fallback (so rolling back twice returns to the update).

## The journal

The table is a journal of 128-byte records (magic, sequence number, active, fallback, the highest confirmed version,
per-slot geometry / state / image size / CRC / version, CRC32) in two 4 KB sectors. The newest record with a valid CRC wins.
A record goes into the next blank cell; when a sector is full the other one is erased and the journal continues there. A
power cut therefore leaves the previous record or the new one. A table that cannot be read (blank, or damaged) is reformatted
on the next boot: both slots come back `Empty`, so the host has to flash again (the images themselves are not touched).

A record is only accepted if its geometry is sane (sector aligned, inside flash, above the table, slots not overlapping),
so a corrupt record cannot make the bootloader erase or boot the wrong place.

## Using it

```sh
./scripts/flash --attach --wait output/ShellApp.rpimg                    # first install
./scripts/flash --attach --wait output/ShellApp.rpimg --trial            # update: the other slot, as a trial
./scripts/slot /dev/ttyACM0 status                                  # states, active / fallback, boots left
./scripts/slot /dev/ttyACM0 confirm | rollback | activate a
./scripts/slot /dev/ttyACM0 erase b --force                               # empty a slot (refuses without --force; the running slot too)
```

In the Shell demo `slot status | confirm | rollback` do the same from the device, and it confirms itself after the first
command that succeeds on its UART0 console (GP0 / GP1). An application that never calls `rp2040::boot::confirm()` can
only be flashed without `--trial`.
A `.rpimg` goes to the slot that is not running. To overwrite the *running* one (the development loop), name it and force
it: `--slot <running> --force`. A `.bin` linked for the running slot needs only `--force`.

Manual overrides, both with an internal pull-up and both usable at any moment of the 3 s boot window (or held from
power-up): GP14 low keeps the bootloader running; GP15 low boots the slot that is **not** active, once, without changing
the table (no trial boot is spent, nothing is rolled back; the LED goes dark to show it was taken). If that slot holds no
image the bootloader stays running instead.

Two resets on RUN within half a second enter the ROM's BOOTSEL (UF2) mode.

The LED is GP25 on a Pico. A Pico W's own LED hangs off the wireless chip, which the bootloader does not start, so a
`--board pico_w` build drives an external LED on GP16 (pin 21, through a resistor to GND) at 10 % duty instead. The
pin is left driven low when the app starts; keep anything that drives it (GP16 is also an SPI0 RX pin) off it.

## One image for either slot (`.rpimg`)

Applications run in place from flash and are not position-independent, so a plain `.bin` only runs in the slot it was
linked for. A relocatable image fixes that, and is the only application file the build puts in `output/` (the per-slot `.bin`
files are in `build/baremetal/bin/`): `<Name>App.rpimg` holds the slot A build plus the list of words that contain
absolute flash addresses (vector table entries, function pointers, literal pools, linker-made veneers). The bootloader
adds `slot base - link base` to those words in the 256-byte page buffer it already fills before programming, so there is
nothing to copy afterwards and the OTA server can serve a single file.

- **How the list is made.** Every application is linked twice from the same objects, for slot A and slot B
  (`<Name>App` and `<Name>AppB`), and `scripts/rpimg build` takes as relocations the words that differ by exactly the
  distance between the slots; any other difference fails the build, so an address the two builds disagree on in any other way cannot
  ship.
  The method is exact for the two real slot bases only (both 32 KB aligned; the linker script's largest alignment is
  256 B), and `rpimg build` re-runs the `rpimg inspect` checks on what it writes. (The
  obvious alternative, `--emit-relocs`, is not enough: the linker writes absolute addresses of its own, such as the veneers
  RAM-resident code uses to call flash functions, and gives them no relocation record.)
- **File format**: see `scripts/internal/rpimg.py` — a 160-byte header (magic, hash and signature ids, key id, link base, sizes,
  version, build id, SHA-256 digest, 64-byte signature field), the image, the sorted relocation list. The header is final.
  The digest is `SHA-256(header[0:64] || SHA-256(image) || SHA-256(relocation offsets))`: the image and the offsets are hashed
  separately so a device can check them while they stream in, page by page, with each page's offsets interleaved.
- **Protocol**: `Relocs` (0x0D) sends the in-page offsets for the next `Write`; `Verify` takes an optional link base and
  build id, which the table keeps. The CRC the table stores is that of the *relocated* image as it sits in flash.
- **`flash app.rpimg`** installs into the slot that is not running (or `--slot`); `rpimg inspect` prints and checks a
  file, with the program's name, version, description and pins (`rp2040/BinaryInfo.hpp`; `--verify-only` for CI, `--json`, `--dump-relocs`, `--rebase ADDR -o out.bin`).
- **Tests**: `tests/scripts/` (format and inspector; `flash` against the real engine over a pty) and the
  `Relocate*` / `Relocs` engine tests. The strongest check is in the build itself: both slot builds must agree.

## Signed images

`rpimg build --key K` signs the digest with Ed25519 (RFC 8032; `scripts/internal/ed25519.py` is a pure-Python implementation,
checked against the RFC vectors and the `cryptography` package). The bootloader carries the matching public key and
checks it before a slot can become Written.

- **Keys.** `scripts/rpimg keygen NAME` writes `NAME.key` (private, mode 600) and `NAME.pub`. The key id stored in the image
  is the first four bytes of SHA-256(public key). The repository holds a development pair, `scripts/keys/dev.key` and
  `libs/rp2040/boot/keys/dev.pub`, **marked INSECURE: the private half is public.** CMake signs every application with it
  and builds it into the bootloader by default (`CONSULATE_SIGNING_KEY`, `CONSULATE_BOOT_PUBLIC_KEY`; an empty value
  leaves signing out). Use your own pair for anything that matters.
- **Install flow.** `flash` sends `SignedBegin` (the 64 header bytes the digest covers) to learn whether the bootloader takes
  this image, erases the slot, and sends `SignedBegin` again to start. Then come the pages as usual (each page's `Relocs` too,
  even when the slot is the link base), then `Signature`, then `Verify`. The bootloader hashes what it receives (the page as
  sent, before relocation; the relocation offsets as absolute image offsets), insists on pages in order, whole except the
  last, the link base and counts the header named, and only a good signature lets `Verify` make the slot Written, with the
  size, link base and build id of the signed header. Any `Write`, `Erase` or slot change after the signature ends the session.
- **`CONSULATE_BOOT_REQUIRE_SIGNED`** (default off) makes the bootloader refuse every `Write` that is not part of a signed
  install. Without it, unsigned images still install (the development loop), but a signed image that does not verify is
  rejected with `BadSignature`.
- **What it protects.** The UART/USB (and later OTA) channel: nobody without the private key can put code in a slot through the
  bootloader. It does not stop someone with physical access: the RP2040 has no secure boot, so BOOTSEL and the SWD pins
  can still write flash. The RP2350 has a hardware root of trust for that (see `rp2350-notes.md`).
  Also open to someone on the UART: `Erase`, `Activate` and `Rollback` (an attacker can wipe the inactive slot, or switch
  back to an older image that is still in the other slot), and slots that were installed before
  `CONSULATE_BOOT_REQUIRE_SIGNED` was turned on stay bootable (the table does not record whether a slot was signed).
  With signatures required, `Boot` only starts a slot the table calls installed, and every signed page is read back from
  flash, so what runs is exactly the relocated bytes that were signed.
- **Cost.** About 8 KB of bootloader code and a verification of 2.7 s at 125 MHz, measured on a Pico W (two 256-bit scalar
  multiplications on a core with no 64-bit multiply; the size of the image does not matter). `Signature`
  waits that long for its reply, and the install is not complete before it.
- `rpimg inspect --pubkey K file.rpimg` verifies a file against a public key; the exit status says whether it does.

### Versions: no way back to an old image

An old image with a known hole still has a good signature. So every signed image carries a version, a whole number, and the
slot table remembers the highest one that was ever `Confirmed`. A signed image below it is refused with `TooOld`.

```bash
./scripts/build --baremetal --app-version 7      # all the .rpimg files of this build are version 7
./scripts/slot /dev/ttyACM0 status               # each slot's version, and the highest confirmed one
```

- **The default is 0**, and the same version can be installed again. So nothing changes for anyone who does not set
  versions, and development does not need a new number for every build. With `--target` only the images of that target get
  the version; the others keep the one they were built with.
- **A trial does not count until it is confirmed.** If version 7 fails its trial, a repaired 6 still installs.
- **`Rollback` still works.** It goes to the image in the other slot, which may be an older one: its version is not checked.
  The highest confirmed version stays as it is.
- **An application refuses always, the bootloader only with `CONSULATE_BOOT_REQUIRE_SIGNED`.** Without that, anybody at the
  cable can install unsigned images, so refusing an old one would protect nothing.
- **An image that is too old when the install starts is refused before anything is erased.** Over the cable that needs the
  `scripts/flash` that came with the versions: an older one erases first and asks then.
- **It is one number for the board, not one per application.** After version 7 of one application, version 3 of another is
  refused.
- **Count up in small steps.** After a version like 20261231, or 4294967295 by mistake, every smaller one is refused, and
  only somebody at the board can change that.
- **To go below it on purpose**, take the table away: erase its two sectors with a debug probe or in BOOTSEL mode, and install
  again over the cable. Anybody with that access can do the same: the RP2040 has nowhere to keep a number that cannot be
  erased.

**On a board from before the versions**, everything that writes the table has to be new: the bootloader, and the application
too, which writes it when it confirms, rolls back or takes an update. An old one writes zeros in place of the versions, and
an old application takes any signed image.

1. Install the new bootloader. Through a debug probe this empties the slot table too, and the spare flash after it: OpenOCD
   0.12 erases 64 KB at a time. Both applications have to be installed again then.
2. Install the new application over the cable, built with `--app-version`. If you can only send it over the air, send it
   twice: the first time the old application writes the table. It must have confirmed itself before the second time.
3. Install it once more after it has confirmed itself, so that the other slot does not hold the old application either: a
   rollback would start that.
4. Look at `./scripts/slot status`: both slots and the highest confirmed version must show your number.

## Over-the-air updates (the application side)

`rp2040/boot/OtaUpdate.hpp` lets the running application install a signed update into the slot that is not running, with
the same guarantees as a signed UART install. The library takes bytes from whatever fetches them: two demos (below) feed it
over USB serial (`demo/ota`) and over Wi-Fi (`demo/ota_wifi`). Whatever else fetches an update only has to call:

```cpp
auto update = rp2040::boot::OtaUpdater{flash, public_key, rp2040::boot::running_image_address()};
update.begin(header_prefix, relocs);   // first 64 bytes of the .rpimg, and its relocation offsets
update.write(chunk);                   // the image, any chunk size, in order
update.finish(signature, /*trial=*/true);  // verify, mark Written, make it the one to boot; then reboot
```

- **Order of the file.** An `.rpimg` is header, image, relocation offsets, but each page is relocated as it is programmed,
  so the offsets are needed first. The server serves them separately (or the client fetches them with a range request:
  `160 + image size`, 4 bytes each) and the caller keeps them alive until `finish` or `abort`. They are re-checked and
  hashed as pages are written, so a list the caller overwrites is caught (`BadRelocs` or `BadSignature`).
- **Same rules as the bootloader.** The key id must match; the target is the slot that is not running and not protected
  (`SlotBusy` otherwise); the slot is Empty in the table before the first erase; pages are programmed in order and read back;
  the signature is over `SHA-256(header prefix || SHA-256(image) || SHA-256(offsets))`; only a good signature lets the table
  call the slot Written and active (as a Trial by default, so the new image must `confirm()` itself). A power cut or lost
  connection leaves the running image and the active slot alone; the target slot stays Empty (an older image it held is
  gone, and with it that way back), and the next `begin` starts over. An update started while running a slot that is not
  the active one (the GP15 override) is refused.
- **Things the caller must know.** `begin` erases the whole image area (about 45 ms per 4 KB sector); `finish` spends 2.7 s
  verifying and does not yield; the object is about 0.7 KB
  and `finish` needs about 3 KB of stack; flash writes mask interrupts, and the second core must be held with
  `hal::CoreLockout` first, as for `confirm()`. Updates are not rate-limited.
- **Versions.** An image below the highest confirmed version is refused (`TooOld`, see "Versions").
- **Fetching** an update from a server is `rp2040/boot/OtaFetcher.hpp`, below.


### Fetched from a server by the board

`OtaFetcher` looks at a file on a web server, and installs it if it is another image than the one that runs. The bytes come
from `net::HttpGet`, or from anything else that can give a part of the file. `demo/ota_wifi` has it behind `u`:

```bash
python3 -m http.server --directory output   # then "u" on the console, and http://<PC>:8000/WifiOtaApp.rpimg
```

- **When.** At every start and every hour, or with `c`. Not while the running image is on trial: the other slot is the way
  back then.
- **What.** Whatever the server has, if its build id is not that of the running image. The server decides, so it can also go
  back to an older image, and it undoes an update that was sent from the PC: take the server out first (`u`, then `-`).
  Not taken is an image that failed its trial here, for as long as the slot table remembers it: until something else is
  written to that slot, which a download that is broken off does too.
- **How.** The header first (160 bytes), then the relocation offsets, then the image, each as an HTTP range. A server that
  does not know ranges sends the file from its beginning each time; what is not needed is dropped.
- **Retries.** After 5 seconds, then twice as long each time, up to 5 minutes. The image goes on where it stopped. After
  eight tries in a row that brought less than a sixteenth of it, the next look is an hour later. So it is after an image
  that was refused. If the file changes in the middle and its size with it, the board starts over, once in each look. One of the same
  size is refused for its signature, and fetched an hour later.
- **Nobody is there.** An image that starts but never gets on the network does not confirm itself, and nothing restarts the
  board: it is off the network until somebody does. Three restarts bring the old image back. Try an image on a board at hand
  before putting it on the server.
- **Safety.** There is no encryption and nobody checks who the server is. The signature is what counts: whoever is in
  between can keep updates away, or offer another image that was signed with the same key, but not one of their own. They
  also see what is fetched. Each image that is refused or given up costs the slot's flash an erase: one or two an
  hour, and one more at every restart, `c` or `u`.
- **An update from the PC** (`scripts/flash --host`) that begins ends one that is being fetched. Other connections to its
  port leave it alone.
- **In flash.** The address is in the same sector as the network. Changing one writes both anew, and without power at that
  moment both are lost. A `WifiOtaApp` from before this feature erases the address when it saves or forgets a network.

### Trying it: the `Ota` demo over USB

`OtaApp` (`demo/ota/Main.cpp`) is an application whose only job is to take an update. `OtaReceiver`
(`rp2040/boot/OtaReceiver.hpp`) turns a byte stream into `OtaUpdater` calls, so any transport can reuse it: frames of
`tag | u16 length | payload` (`P` header prefix, `R` relocation offsets, `S` start, `W` image bytes, `F` signature, `A`
abort), each answered by one status byte (`OtaStatus`, 0 = Ok). `scripts/flash` is the host end.

```bash
./scripts/flash --attach --wait --monitor output/OtaApp.rpimg          # install the OTA app itself, once
./scripts/flash --attach --wait output/ShellApp.rpimg                    # then update it over USB with another app
```

The LED shows the running slot (one flash every 2.4 s for A, two for B; steady while an update is being received). The
update is a trial: the new app has three boots to confirm itself, which the `Ota` demo does once a terminal is
connected and the Shell demo after a command succeeds on UART0. The key the app trusts is the bootloader's
(`CONSULATE_BOOT_PUBLIC_KEY`).

### Trying it: the `WifiOta` demo over Wi-Fi

`WifiOtaApp` (`demo/ota_wifi/Main.cpp`, Pico W only) takes the same frames on TCP port 4243, and `scripts/flash --host` sends
them:

```bash
./scripts/build --baremetal --board pico_w --target WifiOtaAppImage
./scripts/flash --attach --wait --monitor output/WifiOtaApp.rpimg        # install it over the cable, once; "j" joins a network
./scripts/flash --host 192.168.0.57 output/WifiOtaApp.rpimg              # from then on; the console says the address
```

- **It comes back by itself.** A network that gave an address is kept in the spare flash, which updates leave alone. The new
  image confirms itself once it has an address and takes updates again. One that cannot get there is given up after three
  restarts, but nothing restarts it: somebody has to do that. **The password is stored unencrypted**: whoever has the board,
  or can install code on it, can read it. `f` in the console forgets it.
- **Who can send.** Anyone on the network can connect, and only the signature decides what is installed. So:
  - **Use a key of your own.** The default is the development key of this repository, which is public: with it anyone on
    the network can install anything. Make a pair with `./scripts/rpimg keygen`, set `CONSULATE_SIGNING_KEY` and
    `CONSULATE_BOOT_PUBLIC_KEY` to it, then build the bootloader and the application again and install both over the
    cable (see "Signed images").
  - The signature does not cover how an image is installed. The sender chooses between trial and confirmed.
  - An older signed image is refused only if you give your images versions (see "Versions").
  - An update that is started and left empties the other slot, and with it the way back. The slot is erased before the
    signature can be checked, so somebody who keeps starting updates also wears the flash out (some 100,000 erases).
  - Somebody can keep everybody else from updating: by holding the one connection that is served, or by filling the few
    receive buffers, which also breaks an update that is running.
  - For use outside a network you trust, that needs more than this demo.
- **Another application** can be sent as well (`output/ShellApp.rpimg`). It takes no updates over Wi-Fi then; if it never
  confirms itself, three restarts bring `WifiOtaApp` back.
- One connection is served at a time. It is dropped after 10 s without a whole frame, and at once if it sends a frame before
  it has the reply to the last. An update ends with its connection.

`./scripts/radiotest --only ota --wifi "My network"` checks an update on a board with a debug probe: from one slot to the
other, back on the network, confirmed. It has passed on a Pico W.

## Notes

- Flash writes from an application (`confirm()`, later the OTA writer) mask interrupts for a few milliseconds per
  erase/program, and the second core must not be executing from flash meanwhile: hold it with
  `hal::CoreLockout` first.
- The table counts trial boots with one record per boot; flash endurance (100k cycles per sector, spread over 2 sectors of
  32 records) is not a concern for this.
