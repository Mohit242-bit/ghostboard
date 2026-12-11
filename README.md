# GhostBoard

[![ci](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml/badge.svg)](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml)
[![QNX samples: 31 of 31](https://img.shields.io/badge/QNX%20samples-31%20of%2031%20unmodified-0a7d6e)](docs/conformance.md)
[![Defects found in QNX samples: 14](https://img.shields.io/badge/defects%20found%20in%20QNX%20samples-14-c62828)](docs/findings.md)
[![Pull requests to QNX: 6](https://img.shields.io/badge/pull%20requests%20to%20QNX-6-8250df)](#sent-to-qnx)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
[![QNX SDP 8.0](https://img.shields.io/badge/QNX%20SDP-8.0-0a7d6e)](#quick-start)

**Virtual Raspberry Pi hardware for QNX 8.0, real enough to find real bugs.**

[![Watch the GhostBoard demo video (2:49)](docs/media/video.jpg)](https://youtu.be/OPfp5BLXDxw)

**[▶ Watch the demo video (2:49)](https://youtu.be/OPfp5BLXDxw)** · **[Watch real QNX sessions in your browser](https://mohit242-bit.github.io/ghostboard/demo/)** · **[Codelab: run QNX's hardware samples with no hardware](https://mohit242-bit.github.io/ghostboard/codelab/)** ([submitted to QNX](https://github.com/qnx/codelabs/pull/121), [Markdown](docs/codelab/ghostboard-no-hardware.md))

GhostBoard replaces the Raspberry Pi's GPIO, I2C and SPI drivers on QNX 8.0 with virtual ones. They answer on the same device paths, with the same messages, so QNX's own hardware samples run unmodified in QEMU, against parts modelled register by register from their datasheets. Because the hardware is software, it can be broken on purpose: unplug a sensor, put noise on the wire, freeze a reading, kill a driver. Then you watch what the code does.

That is how GhostBoard found **14 defects in QNX's own sample code**, 7 of them in samples QNX had not released yet. Every one is reproduced on QNX 8.0, and the fixes are sent to QNX as 6 pull requests and 3 issues.

![The GhostBoard bench: QNX's motor library, asked for 10 % reverse, runs the motor at 90 %](docs/media/bench.png)

> Category: **Low-level Software**. QNX SDP 8.0, target QEMU x86_64 (`mkqnximage`), toolchain `qcc -Vgcc_ntox86_64`.

## Results

- **31 of 31** of QNX's official hardware sample programs run unmodified, from an LED to an LCD, two IMUs, an LED strip, servos and motors. Each is checked automatically, by what it printed and by what the virtual parts did ([conformance.md](docs/conformance.md)).
- **14 defects** found in QNX's sample code ([findings.md](docs/findings.md)): a lock that freezes every I2C user after a driver restart, readings corrupted by noise that print as valid, a sample that hangs forever after one lost echo, a 12 V magnet left on by a short tap, a motor that runs at 90 % when asked for 10 % in reverse.
- **Sent to QNX**: 6 pull requests, 3 issues and a review ([below](#sent-to-qnx)). QNX's engineer answered the review, *"Thanks for the review"*, and asked for the fixes as a separate pull request, which is now [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11). The motor library QNX merged the same day has the reverse-throttle line fixed, which we had reported in [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9).
- **Drivers can crash**, and QNX's SLM restarts them while the programs carry on.

## The problem, and what changes

![Before: a real board, faults that happen by accident. With GhostBoard: QNX in QEMU, faults on purpose, replayed exactly](docs/media/before-after.png)

Hardware code fails when the hardware misbehaves, and that is the hardest case to test. On a real board, a loose wire or a burst of noise happens by accident, can't be repeated, and breaking a real motor or relay to see what the code does costs money and can be unsafe. So most hardware code is only ever tested on the good path, on a bench, by whoever has the parts.

With GhostBoard, the board is part of the software. Any laptop or CI machine runs QNX 8.0 with every part a sample needs, and any part can fail on command, from a seed, so every failure replays exactly.

## Why it matters

![Cars and robots: test drivers and apps on the real QNX before the boards exist, and inject the faults ISO 26262 asks for without a lab. QNX itself: every hardware sample tested on every change with no board farm, and new samples before they ship. Learners: QNX's hardware tutorials with no Raspberry Pi to buy](docs/media/impact.png)

## How GhostBoard finds bugs

![Run QNX's sample, break a part on purpose, watch every transfer, grade the program, send the fix to QNX](docs/media/bug-hunt.png)

Each defect came from one of four ways of breaking things that only virtual hardware allows:

| Method | What it found |
|---|---|
| **Fault injection** while the program runs: unplugged part, loose wire (NACKs), bit flips, stuck sensor, glitches. `tests/chaos/campaign.py` grades every program against every fault ([robustness.md](docs/robustness.md)) | C: the SHT3x sample prints corrupted readings as valid · D: two samples exit on their first failed read · E: a missing MCP3008 reads as a joystick position · F: one lost echo hangs the ultrasonic sample |
| **Killing driver processes** while programs use them, with SLM restarting them | A and B: QNX's I2C and SPI client libraries never recover from a driver restart |
| **Exact input timing**: a 40 ms button tap, a 15 ms tap | G: the relay sample leaves a 12 V electromagnet energized |
| **Running unreleased samples** against register-level models (PCA9685 from NXP's datasheet, the motor HAT's H-bridges, a 200-step stepper) | H to L: the PCA9685 sample's channel writes, address parsing, frequency range, reset and channel states · M: reverse throttle inverted · N: backward steps lurch forwards |

For example: GhostBoard flips one bit on the I2C bus while QNX's temperature sample runs. The sample prints `Temp: 8.12°C` while the sensor is at 30 °C, because it never checks the CRC the sensor sends. The bench's bus log says *CHECKSUM WRONG: this reading is damaged*. A 12-line check fixes it, and the same seeded fault then gets caught every time. The fix is [pull request #4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4).

## For judges

| Criterion | Where to look |
|---|---|
| **Technological Implementation** | Three QNX processes replace the hardware. `ghostd` is a resource manager speaking the `rpi_gpio` `_IO_MSG` protocol ([`io_msg`](src/ghostd/gpio.c#L78), [`resmgr_attach`](src/ghostd/gpio.c#L173)) and delivers GPIO edges as pulses ([`MsgDeliverEvent`](src/ghostd/gpio.c#L48)). `i2c-ghost` and `spi-ghost` are DDK drivers ([`i2c_master_getfuncs`](src/i2c-ghost/i2c_ghost.c#L155), [`spi_init`](src/spi-ghost/spi_ghost.c#L107)) that forward each transfer to `ghostd` by native message passing ([`MsgReceive`](src/ghostd/ipc.c#L30)) and reconnect when it restarts ([`reconnect`](src/i2c-ghost/i2c_ghost.c#L76)). SLM supervises all three ([`slm_config`](tools/ghost#L120)), and `ghostd`, the one process that talks to the network, gives up root once its names are registered, with root's abilities locked by `procmgr_ability()` ([`gbd_drop_root`](src/ghostd/sandbox.c#L40)). 25 part types are modelled at register level from datasheets, down to the PCA9685's auto-increment, sleep-gated prescaler and I2C general-call reset ([`pca9685.c`](src/parts/pca9685.c)). Tests: 268 host unit checks under ASan/UBSan, libFuzzer over every part model, and on QNX 8.0 all 31 sample programs plus 9 feature and finding tests. |
| **Design** | One command per step ([Quick start](#quick-start)). The bench is a web page served by QNX itself: parts light up and move, sliders set what sensors read, a menu breaks any part, and the log explains every bus transfer in words. Recorded sessions [replay in any browser](https://mohit242-bit.github.io/ghostboard/demo/) with no QNX. A phone can be the hardware: tilt it, and QNX's IMU sample reads it. A [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) takes a newcomer from clone to breaking the hardware, fixing a real defect in a QNX sample, and following a hung driver through `pidin`. |
| **Potential Impact** | In automotive and robotics, software is written before the boards exist, and safety standards such as ISO 26262 ask for fault-injection testing, which normally needs a lab and broken parts. GhostBoard runs that testing on the real QNX, on any machine. For QNX itself, every hardware sample can be tested on every change with no board farm, and new samples before they ship: three were, and seven defects were caught before release. For learners, QNX Everywhere's hardware tutorials work with no Raspberry Pi to buy. |
| **Innovation & AI Creativity** | The idea uses what makes QNX different: a driver is an ordinary process answering messages, so the hardware can be replaced without touching the OS or the application. On Linux the same needs kernel modules. GhostBoard turns that into a bug-finding machine for QNX's own code (14 defects, 6 pull requests). For AI coding agents, [`tools/ghost_mcp.py`](tools/ghost_mcp.py) is an MCP server: an agent can start a board, run its own QNX program, change sensor inputs, inject faults and read the bus log, testing hardware code it writes against parts it is free to break ([docs/ai-agent.md](docs/ai-agent.md)). |
| **Evidence** | Generated on the QNX target: [conformance.md](docs/conformance.md), [robustness.md](docs/robustness.md). Reproducer: [`tests/target/i2c_lock_repro.c`](tests/target/i2c_lock_repro.c). Fixes: [`docs/upstream/`](docs/upstream). The demo video is built from sessions recorded on QNX 8.0, plus a phone filmed driving the virtual sensors live ([`tools/video`](tools/video)). |

## What it found in QNX's samples

| | Sample | Defect | Fix | Status at QNX |
|---|---|---|---|---|
| A | I2C/SPI client libraries | a mutex stays locked after `open()` fails while a driver restarts, so other threads freeze | [0001](docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch) | [PR #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3) |
| B | I2C/SPI client libraries | a dead descriptor is never released after a driver restart | [0001](docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch) | [PR #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3) |
| C | `temp-humidity-sht3x` | never checks the sensor's CRC, so a corrupted reading prints as valid | [0002](docs/upstream/0002-sht3x-check-crc.patch) | [PR #4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4) |
| D | `light-sensor-bh1750`, `pcf8591-10kpot` | exit on their first failed read | described | [issue #7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7) |
| E | `mcp3008-joystick` | a missing chip reads as a valid stick position | [0003](docs/upstream/0003-mcp3008-check-null-bit.patch) | [PR #5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5) |
| F | `ultrasonic` | blocks for an echo with no timeout, so one lost echo hangs it | described | [issue #8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8) |
| G | `eletromagnet-relay` | a tap under 100 ms leaves the 12 V magnet energized | [0004](docs/upstream/0004-relay-follow-button.patch) | [PR #6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6) |
| H | `pca9685-servo-controller`, before release | without `-f`, a channel write lands in one register: the output stays off, or sticks at 99.98 % | [0005](docs/upstream/0005-pca9685-follow-up.patch) | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11), as QNX asked |
| I | `pca9685-servo-controller`, before release | `-a 0x41` is read as address 0, the general call address | [0005](docs/upstream/0005-pca9685-follow-up.patch) | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11) |
| J | `pca9685-servo-controller`, before release | `-f 20` runs at 124.6 Hz and reports success | [0005](docs/upstream/0005-pca9685-follow-up.patch) | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11) |
| K | `pca9685-servo-controller`, before release | the soft reset writes LED0_ON_L and resets nothing | [0005](docs/upstream/0005-pca9685-follow-up.patch) | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11) |
| L | `pca9685-servo-controller`, before release | every channel is left with equal ON and OFF counts, which the datasheet forbids | [0005](docs/upstream/0005-pca9685-follow-up.patch) | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11) |
| M | motor HAT library, before release | reverse throttle wrapped: -10 ran at 90 %, -100 stopped the motor | `abs()` | reported in [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9); **fixed** in the merged library ([PR #10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)) |
| N | motor HAT library, before release | stepping backwards past the start lurches forwards and loses a step | [0006](docs/upstream/0006-motor-kit-backward-steps.patch) | [PR #12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) |

These are defects in sample code, not in the QNX OS. Each was reproduced on QNX 8.0 in QEMU with GhostBoard, and each fix was tested the same way; none has been tested on a physical Raspberry Pi yet.

## Sent to QNX

| What | Link | Status |
|---|---|---|
| I2C/SPI libraries: recover when a driver restarts (A, B) | [PR #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3) | open |
| SHT3x: check the CRC of each reading (C) | [PR #4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4) | open |
| MCP3008: detect a missing chip from its null bit (E) | [PR #5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5) | open |
| Relay: release the magnet when the button is released (G) | [PR #6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6) | open |
| PCA9685: the fixes from our review, one commit each (H to L) | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11) | open; requested by the sample's author |
| Motor library: backward steps (N) | [PR #12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) | open; closes issue #9 |
| BH1750 and PCF8591 exit on the first failed read (D) | [issue #7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7) | open |
| Ultrasonic hangs after one lost echo (F) | [issue #8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8) | open |
| Motor library: reverse throttle and backward steps (M, N) | [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9) | M fixed in the merge |
| Review of the PCA9685 sample before it was merged | [PR #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214) | answered by its author |
| Codelab: run QNX's hardware samples with no hardware | [qnx/codelabs#121](https://github.com/qnx/codelabs/pull/121) | open |

## How it works

![QNX's sample talks to /dev/gpio/msg, /dev/i2c1 and /dev/io-spi; ghostd, i2c-ghost and spi-ghost answer; 25 virtual parts inside ghostd](docs/media/architecture.png)

On QNX a driver is a normal process that answers messages. An application cannot tell whether the process on the other end talks to a chip or pretends to. So GhostBoard builds the hardware out of processes:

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

This is what it looks like on the QNX target: the three drivers are QNX processes started by SLM, on the Raspberry Pi's device paths, while QNX's unmodified `led-button` sample runs.

![A QNX 8.0 shell: uname, pidin showing slm, ghostd, i2c-ghost and spi-ghost, the device paths, and QNX's led-button sample with the virtual LED lit](docs/media/qnx-proof.png)

## What is in it

- **`ghostd`**: the board model, the GPIO resource manager (levels, pulls, edge events as pulses, PWM), and the bench web page.
- **`i2c-ghost`**: an I2C controller driver built on the QNX DDK I2C framework (`libi2c-master`).
- **`spi-ghost`**: an SPI controller driver built on the QNX DDK SPI framework (`libio-spi`).
- **25 part types** at register level (24 chips and components, plus the declarative `chip`): LED, RGB LED, relay, button, PIR, 7-segment (single and 4-digit), keypad, rotary encoder, HC-SR04, servo, DRV8833, BH1750, SHT3x, PCF8591, LCD1602, SN3218, BNO055, ICM-20948, MAX7219, MCP3008, WS281x, PCA9685 with hobby servos, and the Adafruit DC & Stepper Motor HAT (a PCA9685 and two TB6612 H-bridges driving DC motors and a stepper).
- **Fault injection**: break any part on purpose while the program runs unmodified on QNX: a loose wire (NACKs), a flipped bit, a stuck sensor, input glitches, or the part unplugged. `tests/chaos/campaign.py` runs each program against each fault and grades the result, from *tolerated* down to *silent corruption* ([faults.md](docs/faults.md), [robustness.md](docs/robustness.md)).
- **Crash recovery under SLM**: kill a driver with `tools/ghost crash i2c-ghost` and SLM restarts it; the I2C and SPI drivers reconnect to a restarted `ghostd` by themselves.
- **Frozen drivers**: `tools/ghost freeze ghostd` stops a process answering without killing it. Every program that needs it waits in QNX's message passing, and `pidin` shows the chain: the sample waits for `i2c-ghost`, which waits for `ghostd`. `tools/ghost why <program>` follows that chain for you, and reports a deadlock if it loops ([`why.py`](tools/why.py)). `tools/ghost thaw ghostd` lets them all go on, with nothing lost.
- **Least privilege**: `ghostd` registers its names as root, then locks spawning, forking, `setuid()`, path registration, I/O and interrupts with `procmgr_ability()`, runs as an unprivileged user, and checks that it cannot get root back before its web server starts ([`src/ghostd/sandbox.c`](src/ghostd/sandbox.c)).
- **The bench**: a web page served from the QNX target. Parts light up and move, sliders set sensor values, and a log explains each bus transfer in words.
- **Phone mode**: open `http://localhost:8080/?phone` on an Android phone connected with `adb reverse tcp:8080 tcp:8080`. Tilting the phone drives the virtual IMU and covering its camera drives the light sensor, so QNX's unmodified samples read the phone's real motion and light. Board: `boards/phone.conf`.
- **For AI coding agents**: `tools/ghost_mcp.py`, an MCP server with nine tools ([docs/ai-agent.md](docs/ai-agent.md)).
- **Recorded demos**: `tools/record_session.py` records a session on QNX (board state, bus log, program output); `?replay=` plays it back in the bench with no QNX; `tools/build-demo.sh` builds the static page in `docs/demo/`. The demo video is rendered from the same recordings, frame by frame, with headless Chrome and ffmpeg (`tools/video/build.sh`).
- **The Rover**: a virtual two-wheel robot in an arena, wired to the motor, sonar and IMU parts. `examples/rover` is a QNX control program that drives it using only QNX's client libraries.
- **Chips from text files**: a register-mapped I2C chip is a ten-line `.chip` file, not C code ([docs/adding-a-chip.md](docs/adding-a-chip.md)).
- **Hardware tests as scripts**: `tests/conformance/scenario.py scenarios/*.scn` runs a test such as "press the button, expect the LED on within 2 s" against a program on QNX.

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
make test                       # host unit tests (gcc with ASan/UBSan) and ghost why's self-test, no QNX needed
make fuzz                       # libFuzzer with ASan/UBSan over every part model (needs clang)
python3 tests/chaos/campaign.py --self-test   # the campaign's grading, no target needed
tests/conformance/run.py        # QNX's samples and the findings, on the QNX target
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
| Synchronous message passing: a frozen driver holds every client, and `pidin` shows the chain | `tools/ghost` (`freeze`, `thaw`, `why`), `tools/why.py`, `tests/conformance/run.py` (`t_freeze`) |
| Least privilege: abilities locked with `procmgr_ability()`, root given up after `resmgr_attach` | `src/ghostd/sandbox.c` (`gbd_drop_root`), `tests/conformance/run.py` (`t_least_privilege`) |
| Drivers reconnect after the server restarts (`EBADF`/`ESRCH` on `MsgSend`) | `src/i2c-ghost/i2c_ghost.c` (`reconnect`), `src/spi-ghost/spi_ghost.c` (`ghost_xfer`) |
| Faults injected under unmodified QNX programs | `src/core/board.c` (`set_fault`, `gb_app_i2c`), `tests/chaos/campaign.py` |
| Runs on QNX 8.0 | `docs/conformance.md` and `docs/robustness.md`, generated on the target; the screenshot above |

## Limits

- **Licence note:** QNX's non-commercial licence restricts publishing performance evaluations of the SDK without approval. This repository publishes functional pass/fail results and no latency or throughput figures for QNX.
- Timing is as good as QEMU allows. This project makes no real-time timing claims.
- Not yet compared against a physical Raspberry Pi. Models follow datasheets; QNX's own samples are the test.
- The Python versions of the samples are not covered. QNX's Trilobot library maps GPIO registers directly and bypasses the driver, so it does not run unmodified.

## Third-party code

QNX SDK files are not included; `sys/rpi_gpio.h` and QNX's sample programs are fetched from QNX's repository at build time. See [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

Apache-2.0.
