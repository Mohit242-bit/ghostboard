# GhostBoard

[![ci](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml/badge.svg)](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml)
[![QNX samples: 28 of 28](https://img.shields.io/badge/QNX%20samples-28%20of%2028%20unmodified-0a7d6e)](docs/conformance.md)
[![QNX samples in development: 3 of 3](https://img.shields.io/badge/QNX%20samples%20in%20development-3%20of%203-0a7d6e)](docs/findings.md#samples-qnx-has-in-development-found-before-they-ship)
[![Defects found in QNX samples: 14](https://img.shields.io/badge/defects%20found%20in%20QNX%20samples-14%2C%20with%20fixes-c62828)](docs/findings.md)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
[![QNX SDP 8.0](https://img.shields.io/badge/QNX%20SDP-8.0-0a7d6e)](#quick-start)

**Virtual Raspberry Pi hardware for QNX 8.0. Run every one of QNX's hardware samples with no board. Then break the hardware on purpose and see what the code does.**

GhostBoard is a set of virtual hardware drivers for QNX 8.0. They answer on the same device paths, with the same messages, as the real drivers on the QNX Raspberry Pi images. A program written for a real board runs against GhostBoard in QEMU without being changed. A browser bench shows the parts, and fault injection breaks them.

**[▶ Watch it run in your browser](https://mohit242-bit.github.io/ghostboard/demo/)**: replays of real sessions recorded on QNX 8.0, with no QNX needed. The scenes are electrical noise against QNX's SHT3x sample, a driver killed and restarted by SLM, the relay latch, the rover, and three of QNX's samples that are not released yet: [a servo channel stuck on](https://mohit242-bit.github.io/ghostboard/demo/?replay=servo-pr1), [a motor that runs at 90 % when asked for 10 % reverse](https://mohit242-bit.github.io/ghostboard/demo/?replay=motor-reverse), and [a stepper that lurches forwards while stepping back](https://mohit242-bit.github.io/ghostboard/demo/?replay=stepper-backwards).

- **All 28 of QNX's official hardware sample programs run unmodified**: GPIO, I2C and SPI, from an LED to an LCD, two IMUs and a WS281x strip. Each is checked automatically, by what it printed and by what the virtual parts did ([conformance.md](docs/conformance.md)).
- **It runs QNX's samples before QNX releases them.** QNX has three in development, for a PCA9685 servo controller ([pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1)) and the Adafruit DC & Stepper Motor HAT (a development branch). With a register-level PCA9685 and HAT model, all three run unmodified, and servos, DC motors and a stepper move on the bench.
- **It found 14 defects in QNX's own sample code**, 7 of them in those unreleased samples, each reproduced on QNX 8.0. Twelve have a fix ([findings.md](docs/findings.md), [`docs/upstream/`](docs/upstream)).
- **When a driver crashes, QNX's SLM restarts it**, and the programs carry on.

> Category: **Low-level Software**. Target: QNX SDP 8.0, QEMU x86_64 (`mkqnximage`), toolchain `qcc -Vgcc_ntox86_64`.

## For judges

| Criterion | Where to look |
|---|---|
| **Technological implementation** | Three QNX processes replace the hardware: a resource manager speaking the `rpi_gpio` `_IO_MSG` protocol ([`io_msg`](src/ghostd/gpio.c#L78), [`resmgr_attach`](src/ghostd/gpio.c#L171)), with edges delivered as pulses ([`MsgDeliverEvent`](src/ghostd/gpio.c#L48)), and DDK I2C and SPI drivers ([`i2c_master_getfuncs`](src/i2c-ghost/i2c_ghost.c#L155), [`spi_init`](src/spi-ghost/spi_ghost.c#L107)). They forward each transfer by native message passing ([`MsgReceive`](src/ghostd/ipc.c#L30)) and reconnect when the server restarts ([`reconnect`](src/i2c-ghost/i2c_ghost.c#L76)). SLM supervises all three ([`slm_config`](tools/ghost#L112)). There are 25 part types at register level, written from datasheets, down to the PCA9685's auto-increment, sleep-gated prescaler and I2C general-call reset ([`pca9685.c`](src/parts/pca9685.c)). Tests: 268 host unit checks under ASan/UBSan, libFuzzer, and 28 released and 3 in-development sample programs plus 8 feature tests run on QNX 8.0. |
| **Design** | One command per step ([Quick start](#quick-start)). The bench is served from QNX itself: parts light up, sliders set sensor values, a fault menu breaks any part, and the log explains every bus transfer in words. A [codelab](docs/codelab/ghostboard-no-hardware.md) takes a newcomer from clone to "break the hardware". |
| **Potential impact** | QNX teaches embedded development to students through QNX Everywhere, but every hardware sample needs a Raspberry Pi and parts. Every lab and CI pipeline needs hardware too. GhostBoard removes both requirements, and lets QNX's own sample authors test a new sample before the hardware is on the desk: it ran three of QNX's unreleased motor samples and found seven defects in them. Its [fault injection](docs/faults.md) is the testing ISO 26262 asks for in the automotive market QNX serves, which normally means a lab and broken parts. |
| **Innovation** | It works because on QNX a driver is just a process: on Linux the same needs kernel modules. GhostBoard turns that into a finding machine. Crashing its own drivers found two lock and descriptor bugs in QNX's I2C/SPI client libraries. A [graded fault campaign](docs/robustness.md) found silent data corruption and hangs in the samples. A 40 ms button tap latches the relay sample's electromagnet on. In QNX's unreleased motor library, a 10 % reverse throttle runs the motor at 90 %, and backward steps lurch forwards: porting bugs from Python (`abs()` dropped, `//` rounds down where C's `/` does not) that only a moving motor shows. |
| **Evidence** | Generated on the target: [conformance.md](docs/conformance.md), [robustness.md](docs/robustness.md). Reproducer: [`tests/target/i2c_lock_repro.c`](tests/target/i2c_lock_repro.c). Fixes: [`docs/upstream/`](docs/upstream). |

### What it found in QNX's samples

| | Sample | Defect | Fix | Sent to QNX |
|---|---|---|---|---|
| A | I2C/SPI client libraries | a mutex stays locked after `open()` fails while a driver restarts, so other threads freeze | [0001](docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch) | [PR #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3) |
| B | I2C/SPI client libraries | a dead descriptor is never released after a driver restart | [0001](docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch) | [PR #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3) |
| C | `temp-humidity-sht3x` | never checks the sensor's CRC, so a corrupted reading prints as valid | [0002](docs/upstream/0002-sht3x-check-crc.patch) | [PR #4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4) |
| D | `light-sensor-bh1750`, `pcf8591-10kpot` | exit on their first failed read | described | [issue #7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7) |
| E | `mcp3008-joystick` | a missing chip reads as a valid stick position | [0003](docs/upstream/0003-mcp3008-check-null-bit.patch) | [PR #5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5) |
| F | `ultrasonic` | blocks for an echo with no timeout, so one lost echo hangs it | described | [issue #8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8) |
| G | `eletromagnet-relay` | a tap under 100 ms leaves the 12 V magnet energized | [0004](docs/upstream/0004-relay-follow-button.patch) | [PR #6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6) |
| H | `pca9685-servo-controller` (unreleased) | without `-f`, a channel write lands in one register: the output stays off, or sticks at 99.98 % | [0005](docs/upstream/in-development/0005-pca9685-start-from-power-up-state.patch) | [review on PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214) |
| I | `pca9685-servo-controller` (unreleased) | `-a 0x41` is read as address 0, the general call address | [0005](docs/upstream/in-development/0005-pca9685-start-from-power-up-state.patch) | [review on PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214) |
| J | `pca9685-servo-controller` (unreleased) | `-f 20` runs at 124.6 Hz and reports success | [0005](docs/upstream/in-development/0005-pca9685-start-from-power-up-state.patch) | [review on PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214) |
| K | `pca9685-servo-controller` (unreleased) | the soft reset writes LED0_ON_L and resets nothing | [0005](docs/upstream/in-development/0005-pca9685-start-from-power-up-state.patch) | [review on PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214) |
| L | `pca9685-servo-controller` (unreleased) | every channel is left with equal ON and OFF counts, which the datasheet forbids | [0005](docs/upstream/in-development/0005-pca9685-start-from-power-up-state.patch) | [review on PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214) |
| M | motor HAT library | reverse throttle wraps: -10 runs at 90 %, -100 stops the motor | [0006](docs/upstream/in-development/0006-motor-kit-reverse-and-backward-steps.patch) | [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9); **fixed by QNX** in [PR #10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10) the same day |
| N | motor HAT library (unreleased) | stepping backwards past the start lurches forwards and loses a step | [0006](docs/upstream/in-development/0006-motor-kit-reverse-and-backward-steps.patch) | [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9) |

QNX merged the PCA9685 sample ([PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1)) on Dec 10; its author thanked us for the review and asked for the fixes as a separate pull request. The motor library was merged the same day ([PR #10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)) with the `abs()` fix for finding M.

These are findings in sample code, not in the QNX OS. Each fix was verified on QNX 8.0 in QEMU with GhostBoard; none has been tested on a physical Raspberry Pi yet.

The codelab is submitted to QNX as [qnx/codelabs#121](https://github.com/qnx/codelabs/pull/121).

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
                      └─ part models: 24 built in + any .chip file
```

## What is in it

- **`ghostd`**: the board model, the GPIO resource manager (levels, pulls, edge events as pulses, PWM), and the bench web page.
- **`i2c-ghost`**: an I2C controller driver built on the QNX DDK I2C framework (`libi2c-master`).
- **`spi-ghost`**: an SPI controller driver built on the QNX DDK SPI framework (`libio-spi`).
- **25 part types** at register level (24 chips and components, plus the declarative `chip`): LED, RGB LED, relay, button, PIR, 7-segment (single and 4-digit), keypad, rotary encoder, HC-SR04, servo, DRV8833, BH1750, SHT3x, PCF8591, LCD1602, SN3218, BNO055, ICM-20948, MAX7219, MCP3008, WS281x, PCA9685 with hobby servos, and the Adafruit DC & Stepper Motor HAT (a PCA9685 and two TB6612 H-bridges driving DC motors and a stepper).
- **Phone mode**: open `http://localhost:8080/?phone` on an Android phone connected with `adb reverse tcp:8080 tcp:8080`. Tilting the phone drives the virtual IMU, and covering its camera drives the light sensor. QNX's unmodified samples read your phone's real motion and light. Board: `boards/phone.conf`.
- **For AI coding agents**: `tools/ghost_mcp.py` is an MCP server. It lets an agent such as Claude Code start boards, run its own QNX programs, change sensor inputs, inject faults and read the bus log, testing hardware code it writes against parts it is free to break. See [docs/ai-agent.md](docs/ai-agent.md).
- **Recorded demos**: `tools/record_session.py` records a session on QNX (board state, bus log, program output). `?replay=` plays it back in the bench with no QNX. `tools/build-demo.sh` builds the static page in `docs/demo/`. The demo video is rendered from the same recordings, frame by frame, with headless Chrome and ffmpeg (`tools/video/build.sh`): every frame shows a real QNX 8.0 session.
- **The bench**: a web page served from the QNX target. Parts light up, sliders set sensor values, a log explains each bus transfer in words.
- **The Rover**: a virtual two-wheel robot in an arena, wired to the motor, sonar and IMU parts. `examples/rover` is a QNX control program that drives it using only QNX's client libraries.
- **Chips from text files**: a register-mapped I2C chip is a ten-line `.chip` file, not C code. See [docs/adding-a-chip.md](docs/adding-a-chip.md).
- **Hardware tests as scripts**: `tests/conformance/scenario.py scenarios/*.scn` runs a test like "press the button, expect the LED on within 2 s" against a program on QNX. See `scenarios/`.
- **Crash recovery under SLM**: GhostBoard runs under QNX's System Launch and Monitor. Kill a driver with `tools/ghost crash i2c-ghost` and SLM restarts it; the I2C and SPI drivers reconnect to a restarted `ghostd` by themselves. A program built on the patched client library recovers on its next read (see `crash-recovery` in [docs/conformance.md](docs/conformance.md)).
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
python3 tests/chaos/campaign.py --self-test   # the campaign's grading, no target needed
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

## Third-party code

QNX SDK files are not included; `sys/rpi_gpio.h` and QNX's sample programs are fetched from QNX's repository at build time. See [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

Apache-2.0.
