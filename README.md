<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/banner-dark.svg">
    <img src="docs/media/banner.svg" alt="GhostBoard" width="900">
  </picture>
</h1>

**Virtual Raspberry Pi hardware for QNX 8.0, down to the Pi's own I2C and SPI controllers. QNX's 31 hardware samples and its own Raspberry Pi 4 drivers run on it unchanged, and every part can fail on command. Breaking parts on purpose found 17 defects in QNX's sample code and Pi 4 drivers, and each one went back to QNX with a fix: 8 pull requests and 3 issues.**

[![ci](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml/badge.svg)](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml) [![QNX SDP 8.0](https://img.shields.io/badge/QNX-SDP%208.0-1C1917)](#qnx-parts-used) [![QNX's Pi 4 I2C and SPI drivers: 19 of 19 samples](https://img.shields.io/badge/QNX%27s%20Pi%204%20I2C%20%2B%20SPI%20drivers-19%20of%2019%20samples-2ea44f)](#qnxs-own-pi-4-drivers-on-virtual-silicon) [![real-chip recordings: 7 of 7 match](https://img.shields.io/badge/real--chip%20recordings-7%20of%207%20match-2ea44f)](#can-a-virtual-board-be-trusted) [![license: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-2ea44f)](LICENSE)

<table>
<tr>
<td width="50%" valign="top"><a href="https://youtu.be/Gm_jJzPqmbQ"><img src="docs/media/film.jpg" alt="The GhostBoard film on YouTube, 2:48: a motor asked for 10 % reverse runs at 90 %, a bug in QNX's own sample code"></a><br><sub><b>The film</b> (2:48): a bug in QNX's motor library, found with no motor</sub></td>
<td width="50%" valign="top"><img src="docs/media/pi4-driver.gif" alt="QNX's Raspberry Pi 4 I2C driver reads the light sensor on GhostBoard: each register access it makes, the interrupt, and the I2C wire, traced on QNX 8.0"><br><sub><b>QNX's own Pi 4 I2C driver</b>, unchanged, on GhostBoard's model of the BCM2711: every register access, the interrupt and the wire</sub></td>
</tr>
</table>

| **31 / 31** | **19 / 19** | **17** | **8 + 3** | **7 / 7** | **17 / 18** |
|:-:|:-:|:-:|:-:|:-:|:-:|
| QNX hardware samples run unmodified | of them also through QNX's own Pi 4 I2C and SPI drivers, 16 byte for byte the same on the wire as through GhostBoard's | defects found in QNX's sample code and Pi 4 drivers, each with a fix | pull requests and issues sent to QNX | recordings of physical chips reproduced | bugs planted in QNX's samples caught by GhostBoard's checks |

**[Film](https://youtu.be/Gm_jJzPqmbQ)** · **[Recorded QNX sessions, in your browser](https://mohit242-bit.github.io/ghostboard/demo/)** · **[Codelab](https://mohit242-bit.github.io/ghostboard/codelab/)** ([sent to QNX](https://github.com/qnx/codelabs/pull/121)) · [Devpost](https://devpost.com/software/ghostboard-t1cngj)

## How it works

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/architecture-dark.svg">
  <img src="docs/media/architecture.svg" alt="How GhostBoard works. On QNX 8.0: QNX's 31 samples, unmodified, open /dev/gpio/msg, /dev/i2c1 and /dev/io-spi/spi0. ghostd answers GPIO. For I2C and SPI either GhostBoard's DDK drivers send each transfer to ghostd with MsgSend, or QNX's own Pi 4 drivers i2c-bcm2711 and spi-bcm2711 run unchanged, their register accesses sent by an included header to GhostBoard's models of the BSC1 and SPI0 controllers. Behind them ghostd holds 25 part models and a seeded fault engine. Around it: a web bench, an AI agent through MCP, the checks and the ghost tool">
</picture>

On QNX a driver is an ordinary process that answers messages on a pathname. A program that opens `/dev/i2c1` cannot tell a Raspberry Pi's driver from GhostBoard's, so QNX's samples run as they are.

<img src="docs/media/film-why-qnx.gif" width="560" alt="From the film: a program sends a message through the QNX microkernel to the I2C driver, which answers; GhostBoard swaps in its own driver on the same device path and the program cannot tell">

- **Everything runs on QNX.** `ghostd`, a QNX resource manager, holds the 25 part models and serves the web bench. QEMU runs with its stock devices only, and the code also builds for aarch64le, the Pi's architecture.
- **Two ways in.** GhostBoard's own I2C and SPI drivers, on QNX's DDK frameworks, hand each transfer to `ghostd` with `MsgSend()`. Or QNX's own Pi 4 drivers run, unchanged, on models of the Pi's controllers.
- **Faults on command, seeded so a run repeats exactly**: in a part (unplug, nack, bitflip, stuck, glitch), in a controller (clock-stretch timeout, a preempted driver thread), or in a process (kill a driver and let SLM restart it, or freeze one and find who waits on it).

## QNX's own Pi 4 drivers, on virtual silicon

Swapping the driver behind a device path runs QNX's samples, but skips the code a Pi's own drivers run: their interrupt threads, FIFOs, DMA, timeouts and error handling. So GhostBoard also models the BCM2711's I2C controller (BSC1) and SPI controller (SPI0) register by register, from Broadcom's datasheet, and the drivers of QNX's [Raspberry Pi 4 board support package](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4) run on them unchanged. Only their register accesses, mappings and interrupt waits reach the models, through a header included before each of their files. QNX's source is fetched at a pinned commit and checked by SHA-256 ([`tools/fetch-bsp.sh`](tools/fetch-bsp.sh)); none of it is stored here.

| | BSC1, the I2C controller: [`src/bsp/bsc.c`](src/bsp/bsc.c) | SPI0, the SPI controller: [`src/bsp/spi.c`](src/bsp/spi.c) |
|---|---|---|
| QNX's driver, built unchanged | `i2c-bcm2711`, on the DDK I2C framework | `spi-bcm2711`, on io-spi |
| Modelled | its 8 registers, the 16-byte FIFO, clock stretching, and the interrupt QNX's thread waits on with `InterruptWait()` | its 6 registers, two 64-byte FIFOs, a level-triggered interrupt, and DMA channels behind QNX's `get_dmafuncs()` |
| How the driver reaches it | [`bsc_shim.h`](src/bsp/bsc_shim.h): `in32()`, `out32()`, `mmap_device_io()`, `InterruptAttachThread()`, `InterruptWait()` | [`spi_shim.h`](src/bsp/spi_shim.h): `in32()`, `out32()`, `mmap()`, `InterruptAttachEvent()`, `InterruptUnmask()` |
| QNX's samples through it | **12 of 12** I2C sample programs | **7 of 7** SPI sample programs, the LED strips by DMA |
| Faults and tools of its own | `ghost bsc preempt <us>`: hold the driver's thread just after it starts a transfer. `ghost bsc clkt`: a sensor stretches the clock past the timeout | `ghost spi trace`: log every register access |

Then GhostBoard breaks the controller under them (`tests/bsp/run.py`, [full results](docs/bsp.md)):

| Fault | QNX's driver as published | With the fix |
|---|---|---|
| `ghost bsc preempt 2000`: the driver's thread is held for 2 ms just after it starts a transfer | the sensor received its command, and the driver reported an I/O error (**O**) | 10 readings of 300 lx, no errors |
| `ghost bsc clkt` while the light goes from 300 to 1234 lx: the sensor holds the clock past the controller's timeout | the sample kept printing `lux: 300`, the last real reading, with no error (**P**) | the sample is told the read failed |
| the MCP3008 on CE0 set up for 1 MHz and the MAX7219 on CE1 for 10 MHz, as QNX's samples set them; then read the MCP3008 ([`spi_rates.c`](tests/target/spi_rates.c)) | `spi0.0 joystick at 10 MHz`, faster than the part is rated for, 3.6 MHz (**Q**) | `spi0.0 joystick at 1 MHz` |

![QNX's Raspberry Pi 4 SPI driver reads the MCP3008, register by register. As published, the last write to CLK is the MAX7219's set-up, so the read moves at 10 MHz; with spi-fixes.patch, the driver writes the MCP3008's own rate, 1 MHz, before the transfer](docs/media/pi4-spi-driver.png)

**Q.** The BCM2711 has one clock register for all its chip selects, and the driver writes it when a device is set up, never when a transfer starts, so each device moves at the rate set last. The fix, [`spi-fixes.patch`](src/bsp/spi-fixes.patch), is sent to QNX as [pull request #3](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/3).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/lost-wakeup-dark.svg">
  <img src="docs/media/lost-wakeup.svg" alt="Sequence of defect O: the thread that starts the transfer writes the controller's C register, then is held 2 ms; the controller finishes and raises the interrupt; the interrupt thread sets the transfer idle and signals the condition variable while nobody waits, so the signal is lost; the first thread then waits for a signal that already came and reports an I/O error. The fix waits only while the transfer is still running">
</picture>

**O.** The interrupt thread signals a condition variable when a transfer ends, and the thread that started the transfer waits on it with no flag to check, so a transfer that ends before that thread reaches the wait is reported as failed. (QNX's SPI driver waits on a semaphore, which keeps an early post, so it does not have O.) **P.** The interrupt thread masks the status register with `0x1FF`, then tests it for `CLKT`, which is bit 9 (`0x200`), so that test is never true. The fix for both, [`fixes.patch`](src/bsp/fixes.patch), is sent to QNX as [pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2).

These three are in the board support package's drivers, not in the QNX OS. Recorded on QNX 8.0 with QNX's drivers, to replay in your browser: [the I2C faults](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-driver) and [the SPI clock](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-spi-driver).

### What the tests run of QNX's drivers

`make bsp-cov` builds the same two drivers with the SDK's gcov counters. [`tests/bsp/cov.py`](tests/bsp/cov.py) runs QNX's samples through them on a healthy board, then GhostBoard's faults and edge cases, and lists [every line](docs/bsp-coverage.md) that ran and every line that did not:

| QNX's driver | Lines with code | Run by QNX's samples on a healthy board | Run once GhostBoard's faults and edge cases are added |
|---|---|---|---|
| `i2c-bcm2711` | 307 | 199 (65 %) | 210 (68 %) |
| `spi-bcm2711` | 435 | 304 (70 %) | 307 (71 %) |

A healthy board never runs the I2C driver's handling of a failing bus: its wait timeout, and its branch for a chip that does not answer. GhostBoard's faults run those 11 lines. What no test reaches is mostly startup options and controllers no board uses, OS calls that fail (a thread, an interrupt or memory the driver cannot get), and the I2C driver's shutdown.

## What it found

17 defects, none of them in the QNX OS: the 3 above in QNX's Pi 4 drivers, and 14 in QNX's hardware samples and the libraries they link, 7 of those in two new samples tested before they were merged, with no servo controller or motor HAT on hand. Each one came from breaking a virtual part or controller on purpose, and each one went to QNX with a fix.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/defects-dark.svg">
  <img src="docs/media/defects.svg" alt="The 17 defects as cards in three rows. QNX's Raspberry Pi 4 BSP drivers: O, a finished transfer reported as failed, and P, a clock-stretch timeout reported as success, both in the I2C driver and in pull request 2; Q, each chip select gets the clock rate set last, in the SPI driver and in pull request 3. The I2C and SPI libraries: A and B, recovery after a driver restart, pull request 3. Sample programs: C to N, with their pull requests and issues">
</picture>

### M. A motor asked for 10 % reverse ran at 90 %

<img src="docs/media/film-motor.gif" width="560" alt="From the film: a motor asked for throttle -10 spins at -90 %, a bug in QNX's own sample code, found with no motor">

QNX's new motor HAT library turned a negative throttle into a `uint16_t` duty cycle, so -10 % became 90 % and full reverse did not move at all. QNX's own sample looked right on a bench: it asks for -75 % and gets 25 % backwards, the same speed as its forward run. Found on a virtual motor HAT and reported as [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9); it is fixed in the library QNX merged.

All 17, how each was found, and each fix: [below](#all-17-defects).

## For judges

**Entry:** Low-level Software. GhostBoard's own I2C and SPI drivers are built on the DDK's frameworks (`libi2c-master`, `libio-spi`), QNX's own Pi 4 board support drivers run unchanged on its models of the BCM2711, and fixes for the defects it found went to QNX: two to that board support package, six to the samples. For the bonus prizes: the [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) (Best Codelab) and [QNX parts used](#qnx-parts-used) (Best Use of QNX-specific Technologies).

**In five minutes:** the driver trace at the top, then [QNX's own Pi 4 drivers on virtual silicon](#qnxs-own-pi-4-drivers-on-virtual-silicon) and the three defects they showed, [why the results can be trusted](#can-a-virtual-board-be-trusted) (the same bytes on the wire as QNX's drivers, 17 of 18 bugs planted in QNX's samples caught), the fixes at QNX ([BSP pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2), [#3](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/3)), one [recorded QNX session](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-driver), and the [codelab](https://mohit242-bit.github.io/ghostboard/codelab/).

| Criterion | Where to look |
|---|---|
| Technological implementation | Register-level models of the BCM2711's I2C and SPI controllers that run QNX's own Pi 4 drivers unchanged: [the I2C registers](src/bsp/bsc.c#L335-L407), [the interrupt QNX's driver waits on](src/bsp/bsc.c#L408-L433), [the SPI registers](src/bsp/spi.c#L501-L573), [its level-triggered interrupt](src/bsp/spi.c#L574-L639) and [DMA behind QNX's `get_dmafuncs()`](src/bsp/spi.c#L640-L789). A [`/dev/gpio/msg` resource manager](src/ghostd/gpio.c#L79-L181) that sends [pin edges as pulses](src/ghostd/gpio.c#L40-L78). 25 [part models](src/parts), checked against [real chips](#can-a-virtual-board-be-trusted). [31 of 31](#every-result) samples on QNX 8.0, [the same bytes on the wire](#the-same-bytes-on-the-wire-as-qnxs-own-drivers) through GhostBoard's drivers as through QNX's, [17 of 18 bugs planted in QNX's samples caught](#would-it-catch-a-broken-sample), and [gcov's count](#what-the-tests-run-of-qnxs-drivers) of the lines the tests run in QNX's two drivers |
| Design | One command for the whole bench ([`tools/ghost`](tools/ghost)), a web bench served from QNX, a phone as the sensors, hardware tests as text files ([`scenarios/`](scenarios)), new I2C chips with no C code ([`chips/`](chips)), a [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) and [recorded sessions](https://mohit242-bit.github.io/ghostboard/demo/) that need nothing installed |
| Potential impact | Failure paths tested before the boards exist, on the code QNX publishes: [17 defects](#all-17-defects) found in its samples and Pi 4 drivers, 8 pull requests and 3 issues sent, and the PCA9685 sample's author asked for the fixes as a pull request. Every step is [dated and public](#timeline). It works because on QNX a driver is a process: virtual hardware needs no change to the kernel |
| Innovation & AI creativity | QNX's own BSP drivers on virtual silicon that can hold their thread at the moment that matters, or stretch the clock past its timeout. A coding agent can run the bench through the MCP server in [`tools/ghost_mcp.py`](tools/ghost_mcp.py): start samples, set inputs, inject faults, read the bus |

## Can a virtual board be trusted?

<img src="docs/media/trust.png" alt="Three checks against things GhostBoard does not control. Against QNX's own drivers: 16 of 16 samples put byte-for-byte the same transfers on the wire through GhostBoard's drivers and through QNX's Pi 4 drivers, 7,887 transfers compared. Against real chips: 7 of 7 recordings of physical BH1750, SHT31 and HD44780 chips replay byte for byte. Against planted bugs: 17 of 18 bugs planted in 17 of QNX's samples were caught, and 6 of 7 planted in GhostBoard's own drivers">

The part models follow the datasheets. `make realchips` checks them against logic-analyzer recordings of physical chips from the [sigrok project's public collection](https://github.com/sigrokproject/sigrok-dumps) (public domain, downloaded at a pinned commit and checked by SHA-256), with no QNX needed.

| Recording | What is compared | Result |
|---|---|---|
| BH1750 light sensor, at measurement time 69 and at 254 | every acknowledge and every reading, byte for byte; 0.83 and 0.11 lx per count, as the recordings' notes say | 15 of 15 transfers |
| SHT31 temperature and humidity sensor, 12 single-shot measurements | every 6-byte reading, including the 24 CRC bytes the chip computed | 24 of 24 transfers |
| HD44780 character display, four recordings of an Arduino driving it | the text left on the screen, through the `lcd1602` model's PCF8574, as the notes say | 4 of 4 |

The first run found a bug in GhostBoard's own BH1750 model, which ignored its measurement-time register. The model now follows the datasheet there, and a host test checks it.

### The same bytes on the wire as QNX's own drivers

GhostBoard's own I2C and SPI drivers hand each transfer to the parts in one message. QNX's Pi 4 drivers move it register by register through the controller models. If GhostBoard's drivers stand in faithfully for the Pi's, a sample puts the same bytes on the wire through either one. [`tests/bsp/diff.py`](tests/bsp/diff.py) runs each of QNX's 19 I2C and SPI samples twice on the same board, once through each driver, and compares every transfer the parts saw. A transfer too long to log in full, such as an LED strip's 8,244-byte frame, is compared by a checksum of every byte.

| QNX's samples | Transfers compared | Result |
|---|---|---|
| 16 whose bytes come only from the program and the parts | 7,887 | **16 of 16 byte for byte the same**, from the BH1750's first command to 108 full frames of the WS281x rainbow |
| 3 that draw from the clock or random numbers: the joystick game and two LED-strip demos | 312 | the same devices and sizes; their bytes change from run to run whichever driver carries them |

The clock rate is left out: GhostBoard's driver does not model one, and QNX's SPI driver sets the wrong one (**Q**). [Every sample](docs/bsp-diff.md).

Would the comparison see a driver that gets a transfer wrong? [`tests/bsp/plant.py`](tests/bsp/plant.py) plants 7 bugs a driver writer could make in GhostBoard's drivers, one at a time: a write that loses its last byte, a read one byte short, an address in 8-bit form, every transfer to chip select 0. **6 of 7 are caught**: 5 by the comparison with QNX's drivers, and the one that changes only what reaches the program, not the wire, by that sample's own check. The other is in `ghost_xfer()`, which QNX's I2C framework did not call: `<hw/i2c.h>` describes `xfer()` for controllers that report `I2C_CAPS_FORCE_STOP`, which GhostBoard's driver does not, so a write-then-read reaches it as a send and a receive. [Each bug](docs/bsp-diff.md#bugs-planted-in-ghostboards-drivers).

### Would it catch a broken sample?

<img src="docs/media/planted-sample-bugs.png" alt="18 bugs planted one at a time in 17 of QNX's samples, each built with qcc and run on QNX 8.0: GhostBoard's conformance checks caught 17. The one missed puts the ultrasonic sensor's readings 0.9 percent short, inside the check's 3 cm tolerance.">

A test bench is worth something only if a wrong program fails on it. [`tests/conformance/plant.py`](tests/conformance/plant.py) plants 18 bugs a person writing these samples could make, one at a time, in 17 of QNX's samples: a part on the wrong pin, two wires swapped, a datasheet factor left out, another sensor's formula, a register at the wrong address. Each sample is built with its bug as [`tools/build-samples.sh`](tools/build-samples.sh) builds it, run on QNX 8.0 in place of the real one, and checked by its conformance test. **17 of 18 are caught.** The one that is not puts the ultrasonic sensor's readings 0.9 % short (the speed of sound at 15 °C, not 20 °C): at 50 and 120 cm that is 0.4 and 1.1 cm, inside the check's 3 cm. [Each bug](docs/planted-sample-bugs.md).

## Break it on purpose

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/campaign-dark.svg">
  <img src="docs/media/campaign.svg" alt="Fault campaign grid: ten programs against five faults. The light sensor and ADC samples exit with no recovery when unplugged or NACKed; a flipped bit is printed as a valid reading by the light, temperature, ADC, IMU and joystick samples; the temperature sample with the CRC fix and the joystick with the null-bit check detect it; every program keeps a stuck value; the ultrasonic sample prints false distances and does not recover. The same results are in a table below">
</picture>

Each program ran on a healthy virtual board; then GhostBoard injected one fault, changed the input, and cleared the fault (`tests/chaos/campaign.py`, [as a table](#fault-campaign)). Defects C to F come from this grid.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/media/film-bitflip.gif" alt="From the film: one bit flipped on the I2C wire, and QNX's temperature sample prints 8 degrees in a 30 degree room; GhostBoard caught it with one command"><br><sub>Flip one bit on the wire: QNX's SHT3x sample prints 8 °C in a 30 °C room, because it never checks the chip's CRC (defect C)</sub></td>
<td width="50%" valign="top"><img src="docs/media/phone.gif" alt="Tilting a phone moves QNX's IMU sample; covering its camera drops the light sensor to 0 lx"><br><sub>A phone as the sensors: tilt it and QNX's IMU sample follows; cover its camera and the light sensor reads 0 lx</sub></td>
</tr>
</table>

- Break a part (unplug, noise, a flipped bit, a frozen reading): `tools/ghost fault <part> <fault>`
- Kill a driver and let SLM restart it: `tools/ghost crash i2c-ghost`. Hang one and find who waits on it: `tools/ghost freeze ghostd`, then `tools/ghost why <program>`
- Break the controller under QNX's own drivers: `make bsp`, `GHOST_I2C=bsp GHOST_SPI=bsp tools/ghost start <board>`, then `tools/ghost bsc clkt` or `tools/ghost bsc preempt <us>`
- Write a hardware test as a text file ([`scenarios/`](scenarios)) and get a JUnit report for CI (`tests/conformance/scenario.py --junit results.xml scenarios/*.scn`), or add a register-based I2C chip with no C code ([`chips/mcp9808.chip`](chips/mcp9808.chip))
- Use an Android phone as the sensors (`adb reverse tcp:8080 tcp:8080`, then `http://localhost:8080/?phone`), or let a coding agent drive the board through MCP ([`tools/ghost_mcp.py`](tools/ghost_mcp.py))

## Who it is for

- **QNX's own samples repository.** Its checks catch [17 of 18 bugs planted in QNX's samples](#would-it-catch-a-broken-sample) with no board attached, so every pull request to the samples could run against it. It has already tested two new samples, the servo controller and the motor HAT, before QNX merged them, and found 7 defects in them.
- **Teams building on QNX before the boards exist**, or while boards are shared: the failure paths get tested early, not last.
- **Safety-critical work.** Safety standards for road vehicles, such as ISO 26262, list fault injection among their test methods, and ask for a measure of how much of the code the tests run. GhostBoard injects faults on demand and repeats them exactly, with no real device at risk, and [counts the lines](#what-the-tests-run-of-qnxs-drivers) its tests run in QNX's own Pi 4 drivers.
- **People learning QNX.** The [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) needs no board: 21 steps, from blinking an LED to QNX's own Pi 4 I2C driver failing on command, with a quiz and a script that checks your work.

## Try it

| | |
|---|---|
| In your browser, nothing to install | [Recorded QNX sessions](https://mohit242-bit.github.io/ghostboard/demo/): real runs on QNX 8.0, replayed with the bench |
| On Linux, without QNX | `make test`: 279 checks of the part models and the fault engine, under AddressSanitizer and UBSan. `make realchips`: the models against recordings of physical chips |
| On QNX 8.0 in QEMU | the quick start below, or the [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) step by step |

### Quick start

You need a Linux x86_64 host, QNX SDP 8.0 (free with QNX Everywhere), QEMU and Python 3.

```bash
source ~/qnx800/qnxsdp-env.sh
tools/fetch-third-party.sh      # QNX's samples and GPIO header, not redistributed here
make && make samples
tools/ghost up                  # builds a QNX 8.0 image and boots it in QEMU
tools/ghost deploy
tools/ghost start lcd-1602      # any board in boards/
tools/ghost tty /data/ghostboard/samples/lcd-1602
```

Open `http://127.0.0.1:8080/` for the bench. `make bsp` builds QNX's own Pi 4 drivers for GhostBoard, and `tests/bsp/run.py` runs the samples through them. `make ARCH=aarch64le` builds the same code for 64-bit Arm, the Raspberry Pi's architecture, also with no warnings under `-Wall -Wextra -Werror`.

## Timeline

Every step is public and dated: commits in this repository, and pull requests and issues on QNX's GitHub.

| Date (2026) | What happened |
|---|---|
| Nov 14 | GhostBoard's first virtual GPIO, I2C and SPI drivers ([`2a45aea`](https://github.com/Mohit242-bit/ghostboard/commit/2a45aea)) and a board file for every QNX sample ([`92208ae`](https://github.com/Mohit242-bit/ghostboard/commit/92208ae)) |
| Nov 29 | Crash recovery under SLM shows defects A and B in the samples' I2C and SPI libraries ([`84d4179`](https://github.com/Mohit242-bit/ghostboard/commit/84d4179)) |
| Dec 10 | Pull requests [#3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3), [#4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4), [#5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5), [#6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6) and issues [#7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7), [#8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8), [#9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9) to QNX's samples; a [review of the new PCA9685 sample](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214); the [codelab](https://github.com/qnx/codelabs/pull/121) to qnx/codelabs |
| Dec 11 | The PCA9685 sample's author asks for the review's fixes as a pull request: [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11). [#12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) for the stepper |
| Dec 13 | The part models checked against recordings of physical chips ([`e0f5deb`](https://github.com/Mohit242-bit/ghostboard/commit/e0f5deb)); QNX's own Pi 4 I2C driver runs on GhostBoard ([`2ea014c`](https://github.com/Mohit242-bit/ghostboard/commit/2ea014c)) and shows O and P ([`7c442ac`](https://github.com/Mohit242-bit/ghostboard/commit/7c442ac)) |
| Dec 15 | The I2C driver fix sent to QNX: [BSP pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2). QNX's own Pi 4 SPI driver runs on GhostBoard and shows Q ([`9a99685`](https://github.com/Mohit242-bit/ghostboard/commit/9a99685)); its fix sent too: [BSP pull request #3](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/3) |

## QNX parts used

| What | Where |
|---|---|
| Resource manager for `/dev/gpio/msg`: `gbd_gpio_attach()` calls `resmgr_attach()`, `io_msg()` answers each message | [`src/ghostd/gpio.c`](src/ghostd/gpio.c) |
| Pin edges delivered as pulses: `gbd_gpio_edge()` calls `MsgDeliverEvent()` | [`src/ghostd/gpio.c`](src/ghostd/gpio.c) |
| DDK I2C and SPI driver frameworks: `i2c_master_getfuncs()`, `spi_init()` | [`src/i2c-ghost`](src/i2c-ghost), [`src/spi-ghost`](src/spi-ghost) |
| Message passing: each transfer is a `MsgSend()` to `ghostd`, and `reconnect()` recovers after a restart | [`src/ghostd/ipc.c`](src/ghostd/ipc.c), [`src/i2c-ghost/i2c_ghost.c`](src/i2c-ghost/i2c_ghost.c) |
| Real-time priority: `start_timer_thread()` fires echo pulses and encoder steps at `SCHED_FIFO` priority 20 | [`src/ghostd/main.c`](src/ghostd/main.c) |
| System Launch and Monitor restarts a driver that dies | [`tools/ghost`](tools/ghost) (`slm_config`) |
| Least privilege: `gbd_drop_root()` locks abilities with `procmgr_ability()`, then drops root | [`src/ghostd/sandbox.c`](src/ghostd/sandbox.c) |
| Priority inheritance through message passing: the `i2c-ghost` thread that idles at priority 30 runs at 42 while it serves a sample started at priority 42, as `pidin` shows | [`tests/conformance/run.py`](tests/conformance/run.py) (`t_priority`) |
| `pidin` chains of blocked processes, followed to the one that is stuck | [`tools/why.py`](tools/why.py) |
| QNX's Pi 4 I2C driver, unchanged: its `InterruptAttachThread()` / `InterruptWait()` interrupt thread runs against the controller model | [`src/bsp/bsc.c`](src/bsp/bsc.c), [`tools/fetch-bsp.sh`](tools/fetch-bsp.sh) |
| QNX's Pi 4 SPI driver, unchanged: `InterruptAttachEvent()` with the bus's semaphore event, `InterruptUnmask()` for a level-triggered line, and its DMA path through `get_dmafuncs()` of `<hw/dma.h>` | [`src/bsp/spi.c`](src/bsp/spi.c), [`src/bsp/spi_shim.h`](src/bsp/spi_shim.h) |
| The SDK's gcov on QNX's two Pi 4 drivers: built with `-fprofile-arcs`, their counters written when GhostBoard stops them, by a thread that takes `SIGTERM` with `sigwait()` | [`src/bsp/cov.c`](src/bsp/cov.c), [`tests/bsp/cov.py`](tests/bsp/cov.py) |

## Check the claims yourself

| Claim | Command | You should see |
|---|---|---|
| It builds clean for both architectures | `make && make ARCH=aarch64le` | no warnings; the build uses `-Wall -Wextra -Werror` |
| The part models and fault engine are tested | `make test` (no QNX needed) | `279 checks, 0 failed` |
| The models answer like real chips | `make realchips` (no QNX needed) | `7 of 7 recordings of physical chips match GhostBoard` |
| QNX's samples run unmodified | `tests/conformance/run.py` | `31 of 31 official sample programs pass` |
| Defect C is real, and the fix works | `tests/chaos/campaign.py sht3x` | `silent corruption` under `bitflip` for QNX's sample; `detected` with the fix |
| QNX's own Pi 4 I2C and SPI drivers run on GhostBoard, and defects O, P and Q are real | `make bsp && tools/ghost deploy && tests/bsp/run.py` | `12 of 12 official I2C sample programs pass through QNX's own Raspberry Pi 4 I2C driver; 6 of 6 fault checks behave as expected` and `7 of 7 official SPI sample programs pass through QNX's own Raspberry Pi 4 SPI driver; 5 of 5 clock checks behave as expected` |
| GhostBoard's drivers put the same bytes on the wire as QNX's Pi 4 drivers | `tests/bsp/diff.py` | `16 of 16 samples put byte-for-byte the same transfers on the wire through both drivers; 3 of 3 samples that draw from the clock or random numbers, the same devices and sizes` |
| The comparison would catch a driver that gets a transfer wrong | `tests/bsp/plant.py` | `6 of 7 bugs planted in GhostBoard's drivers were caught.` |
| GhostBoard's checks catch a broken sample | `make samples && tools/ghost deploy && tests/conformance/plant.py` | `17 of 18 bugs planted in QNX's samples were caught by GhostBoard's conformance checks.` |
| How much of QNX's two drivers the tests run | `make bsp bsp-cov && tests/bsp/cov.py` | each driver's lines of code, and how many ran on a healthy board and with faults, as in [the recorded run](docs/bsp-coverage.md) |
| The QNX calls are where this page says | `grep -n -e resmgr_attach -e MsgDeliverEvent -e "MsgSend(" -e procmgr_ability src/*/*.c` | the files in [QNX parts used](#qnx-parts-used) |

The conformance, campaign and BSP commands need QNX running: `tools/ghost up && tools/ghost deploy` first.

## All 17 defects

These are in QNX's sample code and in its Raspberry Pi 4 board support package's drivers, not in the QNX OS. Samples are written to teach, and most of these are failure paths a tutorial can fairly leave out. They matter once the code is copied into a product, which is why each one went to QNX with a fix.

| | Where | Defect | At QNX |
|---|---|---|---|
| O, P | Pi 4 I2C driver (BSP) | a transfer that worked reported as failed; a clock-stretch timeout reported as success | [BSP PR #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2) |
| Q | Pi 4 SPI driver (BSP) | each chip select gets the clock rate set last | [BSP PR #3](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/3) |
| A, B | I2C/SPI client libraries | no recovery after a driver restart; other threads can freeze | [PR #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3) |
| C | temperature (SHT3x) | corrupted readings printed as valid | [PR #4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4) |
| D | light sensor, ADC | exit on the first failed read | [issue #7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7) |
| E | joystick (MCP3008) | a missing chip reads as a stick position | [PR #5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5) |
| F | ultrasonic | one lost echo hangs it | [issue #8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8) |
| G | electromagnet relay | a short tap leaves the 12 V magnet on | [PR #6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6) |
| H to L | PCA9685 servo, a new sample in review | channel writes, address parsing, frequency range, reset | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11), requested by its author |
| M | motor HAT library, new | 10 % reverse ran at 90 % | [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9); fixed in the merged library |
| N | motor HAT library, new | stepping backwards lurches forwards | [PR #12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) |

<details>
<summary><b>How each sample defect was found, and the fix</b></summary>

#### A and B: the I2C and SPI client libraries cannot recover from a driver restart

Both are in `common/rpi_i2c/rpi_i2c.c` and `common/rpi_spi/rpi_spi.c`, the client libraries every I2C and SPI sample links. Found by killing GhostBoard's own driver processes and letting SLM restart them, the recovery QNX's microkernel design exists to allow. The fix is [`upstream/0001`](docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch), sent as [pull request #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3).

**A. Lock leak.** `open_smbus_fd()` locks `smbus_fd_mutex`, and returns without unlocking when `open()` fails, as it does while the driver restarts. From then on every other thread that uses I2C blocks forever (`tests/target/i2c_lock_repro.c` reproduces it on QNX 8.0). The SPI library has the same code.

**B. Stale descriptor.** When the driver dies, `close()` on the program's descriptor fails with `EBADF`, and `close_smbus_fd()` keeps the dead descriptor, so the program can never open the bus again: it prints `Bad file descriptor` forever. With the patch it recovers on the next read.

#### C to F: found by fault injection

GhostBoard injected faults into the virtual parts while the official samples ran unmodified (`tests/chaos/campaign.py`).

**C. `temp-humidity-sht3x` prints corrupted readings as valid.** The SHT3x sends a CRC-8 after each 16-bit value, and the sample never checks it. With one bit flipped on the bus it printed `Temp: 21.77°C` for a true 24.5 °C. The fix checks the CRC ([`upstream/0002`](docs/upstream/0002-sht3x-check-crc.patch)) and discards every damaged reading.

**D. `light-sensor-bh1750` and `pcf8591-10kpot` exit on their first failed read**, so one NACK, from a loose wire or a driver restart, ends the program. For a tutorial this may be a deliberate simplification; for code copied into a product it turns a glitch into an outage.

**E. `mcp3008-joystick` cannot tell a missing chip from a reading.** SPI has no acknowledge, so a missing MCP3008 reads as `Joystick X: 1023, Y: 1023`. The chip drives a *null bit* low just before its result (datasheet figure 6-1), and checking it catches the missing chip ([`upstream/0003`](docs/upstream/0003-mcp3008-check-null-bit.patch)).

**F. `ultrasonic` hangs forever after one lost echo.** It blocks in `MsgReceivePulse()` with no timeout, and only the echo handler sends the next trigger. QNX's remedy is a kernel timeout, `TimerTimeout()` with `_NTO_TIMEOUT_RECEIVE`, then a new trigger; GhostBoard's rover example (`examples/rover`) does this.

#### G: a short tap latches the electromagnet on

**G. `eletromagnet-relay` can leave a 12 V electromagnet on after the button is released.** The README says the magnet is on while the button is pressed. The code toggles the relay on every edge and ignores edges within 100 ms as debounce, so a shorter tap is seen as a press without a release. The fix ([`upstream/0004`](docs/upstream/0004-relay-follow-button.patch)) reads the button level after each edge and sets the relay to match: off after 400, 40 and 15 ms presses.

#### H to N: QNX's new PCA9685 and motor HAT samples, tested before they were merged

A PCA9685 servo controller ([pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1), at `bec0353`) and a library for the Adafruit DC & Stepper Motor HAT with a DC motor and a stepper program (the `adafruit-motorkit` branch, at `3d53756`) were still in development when I tested them; QNX merged both on Dec 10, 2026 ([#1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1), [#10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)). GhostBoard models the PCA9685 from NXP's datasheet and the HAT's two TB6612 H-bridges with a DC motor, a 200-step stepper and hobby servos ([`src/parts/pca9685.c`](src/parts/pca9685.c)). All three programs run unmodified and do what their READMEs say; running them, and two probes of the library ([`motor_throttle.c`](tests/target/motor_throttle.c), [`stepper_steps.c`](tests/target/stepper_steps.c)), showed seven defects. `pca9685-findings` and `motor-kit-findings` in [Every result](#every-result) run each case with and without the fixes.

**H. Without `-f`, `set_pwm()` does not set the channel.** It writes the channel's four registers in one transfer, which needs the chip's auto-increment, and only `set_frequency()` turns that on.

**I. `-a 0x41` selects I2C address 0**, because `atoi()` reads `0x41` as 0; `strtol(optarg, NULL, 0)` reads both `0x41` and `65`.

**J. `-f` below 24 Hz runs much faster, and reports success**: the prescaler is a `uint8_t`, so for `-f 20` the value 304 wraps to 48 and the chip runs at 124.6 Hz.

**K. The soft reset resets nothing.** It writes register 0x06, which is LED0_ON_L; the chip's reset is the byte 0x06 sent to the general call address (datasheet section 7.6).

**L. Every channel ends with equal ON and OFF counts**, which the datasheet (section 7.3.4) says must never be programmed; the full-OFF bit is the defined way to turn a channel off.

**M. Reverse throttle is inverted.** `0xFFFF * (throttle / 100.0)` is negative for a reverse throttle, and as a `uint16_t` it wraps: -10 became 90 %, -75 became 25 %, and -100 did not move the motor. Adafruit's Python original uses `abs(value)`, which the C port does not.

**N. Steps backwards past the start use the wrong coils.** `update_coils()` divides with C's `/`, which rounds toward zero, where Adafruit's Python `//` rounds down, so backward steps energize the mirror-image coils: 8 half steps back lurched forwards 4 times. QNX's own stepper program never goes below its start, so it is not affected.

**What happened at QNX.** I sent H to L as a [review of pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214), and M and N as [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9). The PCA9685 sample's author answered the review (*"Thanks for the review"*) and asked for the fixes as a separate pull request: [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11). The motor library merged later that day ([#10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)) contains `abs(throttle)`, the change issue #9 proposed; the pull request does not mention the issue, so I claim only that M is fixed. N is still in the merged code, and [#12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) fixes it. The patches as first sent, against the code before the merge, are in [`upstream/in-development/`](docs/upstream/in-development).

#### Not yet confirmed on hardware, so not counted in the 17

These come from the models and the sources alone, and need a physical board to confirm.

- `imu-icm20948` prints rates about twice too large: it selects ±2 g and ±250 dps, then divides by the constants for ±4 g and ±500 dps (a true 10 dps prints as 19.06).
- `rotary-encoder` counts correctly only because real contacts bounce. With clean signals, repeated counter-clockwise steps stop counting after the first.
- `lcd-1602` briefly drives the port to zero on every write. A real HD44780 still works because of its hold time.
- `servo` moves in 1.76 degree steps, so 10 degree requests land on 10, 18, 29, 39.

</details>

<details>
<summary><b>Fault campaign</b>, as a table (10 programs against every fault, run on QNX 8.0)</summary>

### Fault campaign

Each program ran on a healthy virtual board. Then GhostBoard injected one fault and changed the input, and then cleared the fault. Run on 2026-12-12 from a fresh clone with `tests/chaos/campaign.py`; the faults are seeded, so a run can be repeated exactly.

| Program | unplugged | nack | bitflip | stuck | glitch |
|---|---|---|---|---|---|
| `light-sensor-bh1750` | **exits**, no recovery | **exits**, no recovery | **silent corruption** | **stale** |  |
| `temp-humidity-sht3x` | detected | detected | **silent corruption** | **stale** |  |
| `temp-humidity-sht3x-crc` | detected | detected | detected | **stale** |  |
| `pcf8591-10kpot` | **exits**, no recovery | **exits**, no recovery | **silent corruption** | **stale** |  |
| `imu-bno055` | detected | detected | **silent corruption** | **stale** |  |
| `mcp3008-joystick` | **silent corruption** | **silent corruption** | **silent corruption** | **stale** |  |
| `mcp3008-joystick-checked` | detected | detected | **corruption, partly reported** | **stale** |  |
| `mcp9808 (GhostBoard example)` | detected | detected | tolerated | **stale** |  |
| `ultrasonic` | **silent corruption**, no recovery |  |  |  | **silent corruption**, no recovery |
| `pir-sensor` | tolerated |  |  |  | **silent corruption** |

Findings C to F come from this table. Some cells are limits of the part, not defects: the BH1750 and BNO055 send no checksum, so no program can catch a flipped bit from them, and no program here notices a frozen value (*stuck*), GhostBoard's own example included.

Outcomes: *tolerated* (only correct values), *detected* (reported the failure, printed no wrong value), *stale* (kept the old value, reported nothing), *silent corruption* (printed a wrong value as valid), *hang* (stopped and never came back), *exits* (the program ended). "no recovery" means the program did not show the right value within 6 s of the fault being cleared.

</details>

<details>
<summary><b>Every result</b> (31 QNX samples and 9 GhostBoard checks, run on QNX 8.0)</summary>

### Every result

Run on 2026-12-15. Target: QNX 8.0, QEMU x86_64. Samples: `github.com/qnx/Raspberry-Pi-Hardware-Component-Samples` at `4d3db29`, built unmodified.

**31 of 31 official sample programs pass** (25 of 25 sample projects). These are the C programs; the repository's Python samples are not run, and Trilobot, which maps GPIO registers directly, is not among them. Each one is a pass or fail test of what the program printed and of what the virtual parts did.

| Program | QNX sample project | Result | What was checked |
|---|---|---|---|
| `led-blink` | led-blink | pass | LED on GPIO16 toggles every 0.5 s |
| `led-button` | led-button | pass | button edges arrive as pulses; the LED is on while the button is held and off when it is released |
| `eletromagnet-relay` | eletromagnet-relay | pass | button edges toggle the relay; a 0.4 s press energizes then releases it, a 40 ms tap leaves it latched on (finding G) |
| `led-rgb` | led-rgb-4-wire | pass | RGB LED cycles red, green, blue, yellow, white |
| `pir-sensor` | pir-sensor | pass | PIR input read by polling; LED follows motion |
| `7-segment-display` | 7-segment-display | pass | segments decode to the digits 0, 1, 2, 3 in order |
| `4-digit-7-segment` | 4-digit-7-segment-display | pass | multiplexed digits read back as a rising 4-digit counter (0010 then 0023) |
| `keypad-numeric` | keypad-numeric | pass | matrix scan finds the keys 5, * and A |
| `rotary-encoder` | rotary-encoder | pass | quadrature edges count 3 steps clockwise then 2 back; switch press detected |
| `ultrasonic` | hc-sr04_ultrasonic_sensor | pass | echo pulse timing: distances set to 50 cm and 120 cm read back within 3 cm (median of five readings) |
| `servo` | servo | pass | PWM duty decodes to a sweep in 10 degree steps, within the 1.76 degree PWM resolution ([10, 18, 29, 39, 50]...) |
| `motor-driver` | motor-controller | pass | H-bridge inputs and PWM enable decode to 20% drive on both motors |
| `light-sensor-bh1750` | light-sensor-bh-1750 | pass | lux reads 300 then 1234 after the slider moves |
| `temp-humidity-sht3x` | temp-humidity-sht3x | pass | temperature and humidity match the set values to 0.01 (with CRC) |
| `pcf8591-10kpot` | pcf8591 | pass | ADC channel 0 reads 128 then 200 |
| `pcf8591-led-control` | pcf8591 | pass | ADC value is copied to the DAC output |
| `pcf8591-ggboard` | pcf8591 | pass | four channels and the auto-increment block read all correct |
| `lcd-1602` | lcd-1602 | pass | HD44780 4-bit init, 'Hello, world!' on line 1, scrolling 'C on QNX!' on line 2 |
| `sn3218a-rgb-led` | sn3218a-rgb-led | pass | six distinct test colours, then all LEDs cycle red, green, blue |
| `imu-bno055` | adafruit-imu-bno055 | pass | chip id, calibration, Euler angles and gravity vector follow the set pose |
| `imu-icm20948` | imu-icm20948 | pass | WHO_AM_I, bank select, wake-up and raw accel/gyro reads (sample prints 19.06 dps for a true 10) |
| `led-max7219-matrix` | led-max7219-matrix-8x8 | pass | each of the 8 rows lights in turn |
| `mcp3008-joystick` | mcp-3008-joystick | pass | 10-bit ADC returns 512/512 centred, then 1000/20 |
| `joystick-matrix-game` | joystick-matrix-game | pass | two SPI devices on one bus: the stick moves the picture on the matrix |
| `ws281x-rainbow` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (9 colours seen on the first 32 LEDs) |
| `fastled-rgb-set` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (210 colours seen on the first 32 LEDs) |
| `fastled-color-temp` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (210 colours seen on the first 32 LEDs) |
| `fastled-demo-reel` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (253 colours seen on the first 32 LEDs) |
| `pca9685-servo-controller` | pca9685-servo-controller | pass | 50 Hz PWM; servo 0 turns to 89 degrees (305 counts, 1.49 ms), servo 1 to 135 degrees (410 counts, 2.00 ms) |
| `adafruit-dc-motor-test` | adafruit-dc-stepper-hat | pass | motor 3 runs forwards at 25 to 39 % and backwards at 75 to 60 %, as the sample asks |
| `adafruit-stepper-test` | adafruit-dc-stepper-hat | pass | stepper port 1 turns 200 full steps (one revolution) forwards and back to the start, no stall |
| `fault-unplug` | (GhostBoard feature) | pass | unplugging the sensor makes the bus NACK and the sample report the failure |
| `rover` | (GhostBoard feature) | pass | drove 1.7 m avoiding walls with sonar and compass; stops when the sonar is unplugged, resumes after |
| `chip-mcp9808` | (GhostBoard feature) | pass | chip file mcp9808.chip: datasheet decoding gives 25, -12.5 and 100.0625 C exactly |
| `crash-recovery` | (GhostBoard feature) | pass | killed i2c-ghost, then ghostd: SLM restarted each, the program recovered both times (30, 31.5, 42.5 C) |
| `freeze` | (GhostBoard feature) | pass | froze ghostd: the sample waited REPLY blocked on i2c-ghost, and i2c-ghost on ghostd (pidin), and ghost why followed that chain to the stopped ghostd; thawed, it went on and read 31.50 C |
| `least-privilege` | (GhostBoard feature) | pass | ghostd runs as uid and gid 1100 with root's abilities locked (pidin, and its own check), and still serves I2C and the bench |
| `priority-inheritance` | (GhostBoard feature) | pass | idle, i2c-ghost's thread is at priority 30; serving a sample started at priority 42, it runs at 42 (pidin, with ghostd frozen mid-call), then the sample reads 31.50 C |
| `relay-fixed` | (GhostBoard feature) | pass | with patch 0004 the magnet is on only while the button is held: off after 400, 40 and 15 ms presses |
| `pca9685-findings` | (GhostBoard feature) | pass | H: without -f, auto-increment is off and channel 0 stays off; I: -a 0x40 writes to address 0x00; J: -f 20 runs at 124.6 Hz; K: the soft reset is a write of 0 to LED0_ON_L; L: all 16 channels end with ON = OFF. With patch 0005 (pull request to QNX) all five are gone |
| `motor-kit-findings` | (GhostBoard feature) | pass | M: throttle 100, -100, -75, -10 drove at [100, 0, -25, -90] % on the development branch, [100, -100, -75, -10] as QNX merged it; N: 8 half steps back lurch forward 4 times and stall 1 time(s), 4 double steps back end at -2.5 steps instead of -3.5 (patched: clean, -3.5) |

Generated by `tests/conformance/run.py`.

</details>

## Contributing, security and changes

[CONTRIBUTING.md](CONTRIBUTING.md) says how to build, test and send a change, [SECURITY.md](SECURITY.md) how to report a vulnerability privately, and [CHANGELOG.md](CHANGELOG.md) what each release changed.

## Licence

Apache-2.0. Every file carries its licence and copyright in [REUSE](https://reuse.software) form: an SPDX header, or an entry in [`REUSE.toml`](REUSE.toml). QNX SDK files and sample programs are not included; see [NOTICE](NOTICE).
