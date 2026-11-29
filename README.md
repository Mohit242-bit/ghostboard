# GhostBoard

**The hardware-emulation layer for QNX 8.0. Every QNX hardware tutorial, with zero hardware.**

GhostBoard is a set of virtual hardware drivers for QNX 8.0. They answer on the same device paths, with the same messages, as the real drivers on the QNX Raspberry Pi images. An application written for a real board runs against GhostBoard in QEMU without being changed.

**27 of 27 official QNX hardware sample programs run unmodified.** See [docs/conformance.md](docs/conformance.md).

> Status: work in progress for the QNX Global Hackathon (Developer Tooling / Low-level Software). Built with AI assistance (Claude); see "How this was built".

## Why it works

On QNX a driver is a normal process that answers messages. An application cannot tell whether the process on the other end is talking to a chip or pretending to. So GhostBoard builds the hardware out of processes. On Linux the same idea needs kernel modules (`gpio-sim`, `i2c-stub`).

| On a Raspberry Pi | Device path | GhostBoard |
|---|---|---|
| `rpi_gpio` resource manager | `/dev/gpio/msg` | `ghostd` |
| I2C controller driver | `/dev/i2c1` | `i2c-ghost` |
| SPI controller driver (`io-spi`) | `/dev/io-spi/spi0/dev0` | `spi-ghost` |

```
 browser ── HTTP ──► ghostd ◄── MsgSend ── i2c-ghost  ◄── devctl ── your app
 (the bench)          │  ▲ ◄── MsgSend ── spi-ghost  ◄── devctl ── your app
                      │  └──── _IO_MSG on /dev/gpio/msg ◄────────── your app
                      └─ part models: 21 built in + any .chip file
```

## What is in it

- **`ghostd`**: the board model, the GPIO resource manager (levels, pulls, edge events as pulses, PWM), and the bench web page.
- **`i2c-ghost`**: an I2C controller driver built on the QNX DDK I2C framework (`libi2c-master`).
- **`spi-ghost`**: an SPI controller driver built on the QNX DDK SPI framework (`libio-spi`).
- **22 part types** at register level (21 chips and components, plus the declarative `chip`): LED, RGB LED, button, PIR, 7-segment (single and 4-digit), keypad, rotary encoder, HC-SR04, servo, DRV8833, BH1750, SHT3x, PCF8591, LCD1602, SN3218, BNO055, ICM-20948, MAX7219, MCP3008, WS281x.
- **The bench**: a web page served from the QNX target. Parts light up, sliders set sensor values, a log explains each bus transfer in words.
- **The Rover**: a virtual two-wheel robot in an arena, wired to the motor, sonar and IMU parts. `examples/rover` is a QNX control program that drives it using only QNX's client libraries.
- **Chips from text files**: a register-mapped I2C chip is a ten-line `.chip` file, not C code. See [docs/adding-a-chip.md](docs/adding-a-chip.md).
- **Hardware tests as scripts**: `tests/conformance/scenario.py scenarios/*.scn` runs a test like "press the button, expect the LED on within 2 s" against a program on QNX. See `scenarios/`.
- **Crash recovery under SLM**: GhostBoard runs under QNX's System Launch and Monitor. Kill a driver with `tools/ghost crash i2c-ghost` and SLM restarts it; the I2C and SPI drivers reconnect to a restarted `ghostd` by themselves. A program built on the patched client library recovers on its next read (see `crash-recovery` in [docs/conformance.md](docs/conformance.md)).
- **Two bugs found in QNX's sample client libraries** by crashing the virtual drivers, with a reproducer and a fix: see [docs/findings.md](docs/findings.md).
- **Fault injection**: break any part on purpose while the program runs unmodified on QNX. The faults are a loose wire (NACKs), a flipped bit, a stuck sensor, input glitches, or the part unplugged. `tests/chaos/campaign.py` runs each program against each fault and grades the result, from *tolerated* down to *silent corruption*. That is the fault-injection testing that safety standards such as ISO 26262 ask for, with no lab. See [docs/faults.md](docs/faults.md) and the generated [docs/robustness.md](docs/robustness.md).

## Quick start

Requirements: a Linux x86_64 host, QNX SDP 8.0 (free with QNX Everywhere), QEMU, Python 3.

```bash
source ~/qnx800/qnxsdp-env.sh
tools/fetch-third-party.sh      # QNX's samples and GPIO header (not redistributed here)
make && make samples
tools/ghost up                  # builds a QNX 8.0 image and boots it in QEMU
tools/ghost deploy
tools/ghost start lcd-1602      # pick a board from boards/
tools/ghost tty /data/ghostboard/samples/lcd-1602
```

Open `http://127.0.0.1:8080/` to see the bench.

- QNX version: SDP 8.0. Target: QEMU x86_64 (`mkqnximage --type=qemu`). Toolchain: `qcc -Vgcc_ntox86_64` from the SDP.
- The VM's SSH and bench ports are forwarded to `127.0.0.1` only.

## Tests

```bash
make test                       # host unit tests, plain gcc with ASan/UBSan, no QNX needed
make fuzz                       # libFuzzer with ASan/UBSan over every part model (needs clang)
tests/conformance/run.py        # official samples on the QNX target
tests/chaos/campaign.py         # fault-injection campaign on the QNX target
```

## Evidence of QNX use

| Claim | Where |
|---|---|
| Resource manager speaking the `rpi_gpio` `_IO_MSG` protocol | `src/ghostd/gpio.c` (`io_msg`, `resmgr_attach`) |
| GPIO edges delivered as pulses with `MsgDeliverEvent` | `src/ghostd/gpio.c` (`gbd_gpio_edge`) |
| Driver built on the DDK I2C framework | `src/i2c-ghost/i2c_ghost.c` (`i2c_master_getfuncs`) |
| Driver built on the DDK SPI framework | `src/spi-ghost/spi_ghost.c` (`spi_init`) |
| Native message passing between drivers and daemon | `src/ghostd/ipc.c` (`name_attach`, `MsgReceive`), `include/gb_ipc.h` |
| Supervision and restart with QNX SLM | `tools/ghost` (`slm_config`), `tests/conformance/run.py` (`t_crash_recovery`) |
| Drivers reconnect after the server restarts (`EBADF`/`ESRCH` on `MsgSend`) | `src/i2c-ghost/i2c_ghost.c` (`reconnect`), `src/spi-ghost/spi_ghost.c` (`ghost_xfer`) |
| Faults injected under unmodified QNX programs | `src/core/board.c` (`set_fault`, `gb_app_i2c`), `tests/chaos/campaign.py` |
| Runs on QNX 8.0 | `docs/conformance.md` and `docs/robustness.md`, generated on the target |

## Limits

- **Licence note:** QNX's non-commercial licence restricts publishing performance evaluations of the SDK without approval. This repository publishes functional pass/fail results and no latency or throughput figures for QNX.

- Timing is as good as QEMU allows. This project makes no real-time timing claims.
- Not yet compared against a physical Raspberry Pi. Models follow datasheets; QNX's own samples are the test.
- The Python versions of the samples are not covered. QNX's Trilobot library maps GPIO registers directly and bypasses the driver, so it does not run unmodified.
- See [docs/findings.md](docs/findings.md) for things the simulation showed about the samples.

## How this was built

Written by Mohit Rawat with heavy AI assistance (Claude). QNX SDK files are not included; `sys/rpi_gpio.h` is fetched from QNX's repository at build time.

## Licence

Apache-2.0.
