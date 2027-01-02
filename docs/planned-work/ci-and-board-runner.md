# Plan: CI and board tests on a machine of our own

Status: **planned, not started.** It waits for the machine. Indexed in [README.md](README.md).

## Goal

A Linux machine that builds and tests pull requests, probably sooner than GitHub's free machines, and that has a Pico W
and a debug probe connected day and night for the tests on a board. Everything runs in Docker, so that it can be moved:
another machine needs Linux, Docker and this repository.

## One image, two containers

One image has the tools: g++-14, the ARM compiler, Ninja, CMake, Python, OpenOCD and what the radio tests need. It is
published to GitHub's registry, for GitHub's machines and for use by hand too. A `compose.yaml` starts two containers:

| Container | Runs | When | Reaches |
|-----------|------|------|---------|
| `ci` | the builds and the host tests | our own pushes and pull requests | nothing special |
| `board` | `hwtest`, `radiotest`, flashing, the console | every night on `master`, or started by hand | the probe, the Pico's USB, Bluetooth, Wi-Fi |

The runner's token and the name and password of the Wi-Fi network are in a `.env` file that git ignores.

Docker does not bring the drivers and firmware of the Wi-Fi and Bluetooth chips: they are the host's. The Bluetooth
service runs in `board`, so the host's own has to be off. A probe that is plugged in again gets another device name, so
`board` needs all of `/dev`.

## Who may run code on it

The repository is public, and a pull request from a fork can change the workflow, so an `if:` in there protects nothing.
Before the machine is connected:

1. Set GitHub to ask for approval of the workflows of **all** external contributors. Today it asks for first-time
   contributors only.
2. Give the runner a script that it calls before each job (`ACTIONS_RUNNER_HOOK_JOB_STARTED`), which ends the job unless
   the author is on a list. Check that it really stops a job, also one that runs in a container.
3. Send pull requests from forks to GitHub's machines.
4. Do not give `ci` the Docker socket, and never let a pull request run on `board`.

The key that signs the demos is public too: a board that is left running a demo with updates over Wi-Fi needs another.

## What has to be written

- The image, `compose.yaml`, the job script and the changes to `.github/workflows/ci.yml`. This needs no machine. Both
  checks are required for a merge, and jobs for a machine that is off just wait, so one repository setting has to send
  everything back to GitHub's machines. There, compare the image with the cached compiler first: it may be slower.
- A lock, so that two board tests never run at once: each overwrites both slots.
- `scripts/monitor` without a terminal, such as `--send s --until joined --timeout 30`, with `PosixSerial` and the
  `Console` of `radiotest`. Today it only opens `tio` or a similar program.
- The computer's side of the Bluetooth checks for Linux, with BlueZ. `WindowsBle.cs` is the only one there is, so they are
  skipped on Linux. `radiotest` talks to it in lines of text, which can stay.
- New checks with the machine's own Wi-Fi, while a cable connects it to the network: join `demo/wifi_ap` and switch the
  LED; turn a network off and on, and see `demo/wifi_station` come back; join a network that is WPA3 only. The last two
  need a Wi-Fi chip that can be an access point at 2.4 GHz, and the last one SAE too (`iw list` tells).

## Hardware

- The probe's USB and the Pico's own, both connected. If the probe also feeds the Pico's VBUS, take that wire off.
- The antennas of the machine's Wi-Fi and Bluetooth, with the Pico about a metre away.
- Useful: a USB hub that can switch its ports off, to cut the board's power from afar.

## Order of work

1. The image, the workflow and the job script, tried with the host tests and both builds.
2. Ubuntu Server 24.04 and Docker on the machine; GitHub's approval setting; connect `ci` and compare the times.
3. Move the Pico W and the probe there, and run `hwtest` and `radiotest --wifi` in `board`.
4. The nightly run, with a message when it fails.
5. Bluetooth on Linux, then the new Wi-Fi checks.

## Done when

- Our pull requests are checked on the machine, and those from forks are not.
- A night's run on `master` tests the board, Wi-Fi and Bluetooth included, and says when something fails.
- The whole setup starts on another Linux machine from the repository and a `.env` file.
