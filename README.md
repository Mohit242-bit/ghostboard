# GhostBoard

**Virtual Raspberry Pi hardware for QNX 8.0, down to the Pi's own controllers. QNX's 31 hardware samples and QNX's own Raspberry Pi 4 I2C and SPI drivers run on it unchanged, and every part can fail on command. It found 17 defects in QNX's sample code and Pi 4 BSP drivers: 8 pull requests and 3 issues sent to QNX.**

[![ci](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml/badge.svg)](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml) [![QNX SDP 8.0](https://img.shields.io/badge/QNX-SDP%208.0-1C1917)](#qnx-parts-used) [![QNX's Pi 4 I2C and SPI drivers: 19 of 19 samples](https://img.shields.io/badge/QNX%27s%20Pi%204%20I2C%20%2B%20SPI%20drivers-19%20of%2019%20samples-2ea44f)](#qnxs-own-pi-4-drivers-on-virtual-silicon) [![real-chip recordings: 7 of 7 match](https://img.shields.io/badge/real--chip%20recordings-7%20of%207%20match-2ea44f)](#can-a-virtual-board-be-trusted) [![license: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-2ea44f)](LICENSE)

<table>
<tr>
<td width="50%" valign="top"><a href="https://youtu.be/Gm_jJzPqmbQ"><img src="docs/media/film.jpg" alt="The GhostBoard film on YouTube, 2:48: a motor asked for 10 % reverse runs at 90 %, a bug in QNX's own sample code"></a><br><sub><b>The film</b> (2:48): a bug in QNX's motor library, found with no motor</sub></td>
<td width="50%" valign="top"><img src="docs/media/pi4-driver.gif" alt="QNX's Raspberry Pi 4 I2C driver reads the light sensor on GhostBoard: each register access it makes, the interrupt, and the I2C wire, traced on QNX 8.0"><br><sub><b>QNX's own Pi 4 I2C driver</b>, unchanged, on GhostBoard's model of the BCM2711: every register access, the interrupt and the wire</sub></td>
</tr>
</table>

| **31 / 31** | **19 / 19** | **17** | **8 + 3** | **7 / 7** |
|:-:|:-:|:-:|:-:|:-:|
| QNX hardware samples run unmodified | of them also through QNX's own Pi 4 I2C and SPI drivers | defects found in QNX's sample code and Pi 4 BSP drivers | pull requests and issues sent to QNX | recordings of physical chips reproduced |

**[Film](https://youtu.be/Gm_jJzPqmbQ)** · **[Recorded QNX sessions, in your browser](https://mohit242-bit.github.io/ghostboard/demo/)** · **[Codelab](https://mohit242-bit.github.io/ghostboard/codelab/)** ([sent to QNX](https://github.com/qnx/codelabs/pull/121)) · [Devpost](https://devpost.com/software/ghostboard-t1cngj)

## What it found

17 defects, none of them in the QNX OS: 3 in the I2C and SPI drivers of QNX's Raspberry Pi 4 board support package, and 14 in QNX's hardware samples and the libraries they link, 7 of those before QNX released the code. Each one came from breaking a virtual part or controller on purpose, and each one has a fix.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/defects-dark.svg">
  <img src="docs/media/defects.svg" alt="The 17 defects as cards in three rows. QNX's Raspberry Pi 4 BSP drivers: O, a finished transfer reported as failed, and P, a clock-stretch timeout reported as success, both in the I2C driver and in pull request 2; Q, each chip select gets the clock rate set last, in the SPI driver and in pull request 3. The I2C and SPI libraries: A and B, recovery after a driver restart, pull request 3. Sample programs: C to N, with their pull requests and issues">
</picture>

### Q. QNX's Pi 4 SPI driver reads a 3.6 MHz chip at 10 MHz

The BCM2711 has one clock register for all its chip selects, and the driver writes it only when a device is set up. Set up the MAX7219 at 10 MHz, as QNX's LED matrix sample does, after the MCP3008 at 1 MHz, as its joystick sample does, and every MCP3008 read moves at 10 MHz. GhostBoard's register trace shows it: the last write to `CLK` before the read is the MAX7219's.

![QNX's Raspberry Pi 4 SPI driver reads the MCP3008, register by register. As published, the last write to CLK is the MAX7219's set-up, so the read moves at 10 MHz; with spi-fixes.patch, the driver writes the MCP3008's own rate, 1 MHz, before the transfer](docs/media/pi4-spi-driver.png)

### O. QNX's Pi 4 I2C driver reports a transfer that worked as failed

Hold the driver's thread for 2 ms at the wrong moment, as a higher-priority thread would, and its interrupt thread's wake-up is lost. The fix went to QNX as [pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2), with the fix for **P**: when a sensor stretches the clock past the controller's timeout, the same driver reports success and hands back the last reading, so a sensor that stopped answering looks like one whose value stopped changing.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/lost-wakeup-dark.svg">
  <img src="docs/media/lost-wakeup.svg" alt="Sequence of defect O: the thread that starts the transfer writes the controller's C register, then is held 2 ms; the controller finishes and raises the interrupt; the interrupt thread sets the transfer idle and signals the condition variable while nobody waits, so the signal is lost; the first thread then waits for a signal that already came and reports an I/O error. The fix waits only while the transfer is still running">
</picture>

### M. "10 % reverse" ran at 90 %, before QNX released it

<img src="docs/media/film-motor.gif" width="560" alt="From the film: a motor asked for throttle -10 spins at -90 %, a bug in QNX's own sample code, found with no motor">

The motor library QNX was about to release turned a negative throttle into a `uint16_t` duty cycle, so -10 % became 90 % and full reverse did not move at all. QNX's own sample looked right on a bench: it asks for -75 % and got 25 % backwards, the same speed as its forward run. Found on a virtual motor HAT and reported as [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9); it is fixed in the library QNX merged.

All 17, how each was found, and each fix: [below](#all-17-defects).

## For judges

| Criterion | Where to look |
|---|---|
| Technological implementation | Register-level models of the BCM2711's I2C and SPI controllers, on which QNX's own Pi 4 drivers run unchanged: [the I2C registers](src/bsp/bsc.c#L335-L407) and [the interrupt QNX's driver waits on](src/bsp/bsc.c#L408-L433); [the SPI registers](src/bsp/spi.c#L501-L573), [its level-triggered interrupt](src/bsp/spi.c#L574-L639) and [DMA channels behind QNX's `get_dmafuncs()`](src/bsp/spi.c#L640-L789). The `/dev/gpio/msg` [resource manager](src/ghostd/gpio.c#L79-L181), with [pin edges sent as pulses](src/ghostd/gpio.c#L40-L78). 25 [part models](src/parts) checked against [real chips](#can-a-virtual-board-be-trusted). [31 of 31](#every-result) samples on QNX 8.0 |
| Design | One command for the whole bench ([`tools/ghost`](tools/ghost)), a web bench served from QNX, a phone as the sensors, hardware tests as text files ([`scenarios/`](scenarios)), new I2C chips with no C code ([`chips/`](chips)), a [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) and [recorded sessions](https://mohit242-bit.github.io/ghostboard/demo/) that need nothing installed |
| Potential impact | [17 defects](#all-17-defects) in QNX's code: 3 in its Pi 4 BSP drivers, 14 in its samples, 7 of them before release. 8 pull requests and 3 issues sent; the PCA9685 sample's author asked for the fixes as a pull request. Every step is [dated and public](#timeline) |
| Innovation & AI creativity | Board support drivers from QNX run on virtual silicon that can hold their thread at the moment that matters, or stretch the clock past its timeout. A program cannot tell GhostBoard from a Pi, because on QNX a driver is a process. A coding agent can run the bench through the MCP server in [`tools/ghost_mcp.py`](tools/ghost_mcp.py): start samples, set inputs, inject faults, read the bus |

## How it works

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/media/architecture-dark.svg">
  <img src="docs/media/architecture.svg" alt="How GhostBoard works. On QNX 8.0: QNX's 31 samples, unmodified, open /dev/gpio/msg, /dev/i2c1 and /dev/io-spi/spi0. ghostd answers GPIO. For I2C and SPI either GhostBoard's DDK drivers send each transfer to ghostd with MsgSend, or QNX's own Pi 4 drivers i2c-bcm2711 and spi-bcm2711 run unchanged, their register accesses sent by an included header to GhostBoard's models of the BSC1 and SPI0 controllers. Behind them ghostd holds 25 part models and a seeded fault engine. Around it: a web bench, an AI agent through MCP, the checks and the ghost tool">
</picture>

On QNX a driver is an ordinary process that answers messages on a pathname. A program that opens `/dev/i2c1` cannot tell a Raspberry Pi's driver from GhostBoard's, so QNX's samples run as they are.

<img src="docs/media/film-why-qnx.gif" width="560" alt="From the film: a program sends a message through the QNX microkernel to the I2C driver, which answers; GhostBoard swaps in its own driver on the same device path and the program cannot tell">

- **Everything runs on QNX.** `ghostd` is a QNX resource manager that holds the 25 part models and serves the web bench. No part of the board runs on the host, QEMU runs with its stock devices only, and the same code builds for aarch64le, the Pi's architecture.
- **Two ways in.** GhostBoard's own I2C and SPI drivers, on QNX's DDK frameworks, hand each transfer to `ghostd` with `MsgSend()`: the quick way to run the samples. Or QNX's own Pi 4 drivers run, unchanged, on register-level models of the Pi's controllers ([next](#qnxs-own-pi-4-drivers-on-virtual-silicon)).
- **Faults on command, seeded so a run repeats exactly**: in a part (unplug, nack, bitflip, stuck, glitch), in a controller (clock-stretch timeout, a preempted driver thread), or in a process (kill a driver and let SLM restart it, freeze one and find who waits on it).

## QNX's own Pi 4 drivers, on virtual silicon

GhostBoard's own I2C and SPI drivers are deliberately thin. The part that does a Pi's job sits one level lower: models of the BCM2711's I2C controller (BSC1) and SPI controller (SPI0), register by register, from Broadcom's datasheet. QNX's own drivers from its [Raspberry Pi 4 board support package](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4) run on them unchanged. Their transfer state machines, FIFO handling, interrupt threads, DMA, timeouts and error handling run as on a Pi. Only their register accesses, mappings and interrupt waits reach the models, through a header included before each of their files.

| | BSC1, the I2C controller: [`src/bsp/bsc.c`](src/bsp/bsc.c) | SPI0, the SPI controller: [`src/bsp/spi.c`](src/bsp/spi.c) |
|---|---|---|
| QNX's driver, built unchanged | `i2c-bcm2711`, on the DDK I2C framework | `spi-bcm2711`, on io-spi |
| Registers | `C`, `S`, `DLEN`, `A`, `FIFO`, `DIV`, `DEL`, `CLKT`. `ST` and `CLEAR` act once; `DONE`, `ERR` and `CLKT` clear when written with 1 | `CS`, `FIFO`, `CLK`, `DLEN`, `LTOH`, `DC`. `DONE`, `RXD`, `TXD`, `RXR` and `RXF` follow the FIFOs |
| FIFOs | one of 16 bytes: `TXW` below a quarter full, `RXR` from three quarters | two of 64 bytes; `RXR` from three quarters |
| On the wire | 9 clock periods a byte at 500 MHz / `DIV`; the controller holds the clock while a write's FIFO is empty or a read's is full | 8 clock periods a byte at 500 MHz / `CDIV`, on the chip select the driver picked |
| Interrupt | held while `DONE`, `TXW` or `RXR` is set and enabled; QNX's interrupt thread waits on it with `InterruptWait()` | level-triggered: masked when delivered, delivered again at `InterruptUnmask()` if still held |
| DMA | | channels behind QNX's `get_dmafuncs()` interface keep the TX FIFO filled and the RX FIFO emptied, so the driver's DMA path runs |
| How the driver reaches it | [`bsc_shim.h`](src/bsp/bsc_shim.h): `in32()`, `out32()`, `mmap_device_io()`, `InterruptAttachThread()`, `InterruptWait()` | [`spi_shim.h`](src/bsp/spi_shim.h): `in32()`, `out32()`, `mmap()`, `InterruptAttachEvent()`, `InterruptUnmask()` |
| Commands of its own | `ghost bsc preempt <us>`: hold the driver's thread just after it starts a transfer. `ghost bsc clkt`: a sensor stretches the clock past the timeout | `ghost spi trace`: log every register access |
| QNX's samples through it | **12 of 12** I2C sample programs | **7 of 7** SPI sample programs, the LED strips by DMA |
| Defects found | O and P, fixed by [`fixes.patch`](src/bsp/fixes.patch), sent to QNX as [pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2) | Q, fixed by [`spi-fixes.patch`](src/bsp/spi-fixes.patch), sent to QNX as [pull request #3](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/3) |

QNX's source is fetched at a pinned commit and every file is checked by SHA-256 ([`tools/fetch-bsp.sh`](tools/fetch-bsp.sh)); nothing of QNX's is stored in this repository. Both drivers also build for aarch64le; they run here on x86_64. `tests/bsp/run.py` runs the samples through them and then breaks the controllers ([full results](docs/bsp.md)):

| Fault | QNX's driver as published | With the fix |
|---|---|---|
| `ghost bsc preempt 2000`: the driver's thread is held for 2 ms just after it starts a transfer | the light sensor received the command `10`, and the driver reported an I/O error (O) | 10 readings of 300 lx, no errors |
| `ghost bsc clkt`: the sensor holds the clock past the controller's timeout | the sensor sent no data, and the sample printed `lux: 0` with no error (P) | the sample is told the read failed |
| the same, in the middle of a run, while the light goes from 300 to 1234 lx | the sample kept printing `lux: 300`, the last real reading, with no error (P) | the sample is told the read failed |
| the MCP3008 on CE0 set up for 1 MHz and the MAX7219 on CE1 for 10 MHz, as QNX's samples set them; then read the MCP3008 ([`spi_rates.c`](tests/target/spi_rates.c)) | `spi0.0 joystick at 10 MHz` (Q): faster than the part is rated for, 3.6 MHz | `spi0.0 joystick at 1 MHz` |
| CE1 set up for 10 MHz with 32-bit words, then CE0 for 2 MHz; then a 64-byte DMA transfer to CE1 | it moved at 2 MHz (Q) | it moved at 10 MHz |

**O.** The interrupt thread signals a condition variable when a transfer ends, and the thread that started the transfer waits on it with no flag to check. If the transfer ends before that thread reaches the wait, the signal is lost. **P.** The interrupt thread masks the status register with `0x1FF`, then tests it for `CLKT`, which is bit 9 (`0x200`), so that test is never true. **Q.** The driver writes `CLK` when a device is set up with a new rate, never when a transfer starts, so each device moves at the rate set last. These three are in the board support package's drivers, not in the QNX OS. The SPI driver waits for its interrupt on a semaphore, which keeps a post made before the wait, so it does not have O.

Recorded on QNX 8.0 with QNX's drivers, to replay in your browser: [the I2C faults](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-driver) and [the SPI clock](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-spi-driver).

## Can a virtual board be trusted?

The part models follow the datasheets. To check them against silicon, `make realchips` replays logic-analyzer recordings of physical chips from the [sigrok project's public collection](https://github.com/sigrokproject/sigrok-dumps) (public domain, downloaded at a pinned commit and checked by SHA-256). No QNX is needed.

| Recording | What is compared | Result |
|---|---|---|
| BH1750 light sensor, at measurement time 69 and at 254 | every command is acknowledged as the chip acknowledged it; every reading is the same bytes; the resolution is 0.83 and 0.11 lx per count, as the recordings' notes say | 15 of 15 transfers |
| SHT31 temperature and humidity sensor, 12 single-shot measurements | every reading is the same 6 bytes, including the 24 CRC bytes the chip computed; 25.8 to 26.2 °C and 27.6 to 28.3 %RH, where the notes say about 25 °C and 28 %RH | 24 of 24 transfers |
| HD44780 character display, four recordings of an Arduino driving it | the same nibbles, sent to the `lcd1602` model through its PCF8574, leave on the screen the text the notes say was shown | 4 of 4 |

The first run found a bug in GhostBoard's own model: the BH1750 ignored its measurement-time register, so for the recording made at 254 the chip answered `00 E2` and the model `00 3D`. The model now follows the datasheet there, and a host test checks it.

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

- Unplug a part, add noise, flip a bit, freeze a reading: `tools/ghost fault <part> <fault>`
- Kill a driver and let SLM restart it: `tools/ghost crash i2c-ghost`
- Hang a driver and find who is waiting on it: `tools/ghost freeze ghostd`, then `tools/ghost why <program>`
- Run QNX's own Pi 4 drivers and break the controller under them: `make bsp`, `GHOST_I2C=bsp GHOST_SPI=bsp tools/ghost start <board>`, `tools/ghost bsc <clkt|preempt us>`, `tools/ghost spi trace`
- Write a hardware test as a text file: `tests/conformance/scenario.py scenarios/*.scn`
- Add a register-based I2C chip with no C code: see [`chips/mcp9808.chip`](chips/mcp9808.chip)
- Use an Android phone as the sensors: `adb reverse tcp:8080 tcp:8080`, then open `http://localhost:8080/?phone`
- Let a coding agent drive the board through the MCP server in [`tools/ghost_mcp.py`](tools/ghost_mcp.py)

## Who it is for

- **Teams building on QNX before the boards exist**, or while boards are shared: the failure paths get tested early, not last.
- **Safety-critical work.** Safety standards for road vehicles, such as ISO 26262, list fault injection among their test methods. GhostBoard injects faults on demand and repeats them exactly, with no real device at risk.
- **People learning QNX.** The [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) needs no board: 21 steps, from blinking an LED to QNX's own Pi 4 I2C driver failing on command, with a quiz and a script that checks your work. The recorded sessions need nothing installed.

## Try it

| | |
|---|---|
| In your browser, nothing to install | [Recorded QNX sessions](https://mohit242-bit.github.io/ghostboard/demo/): real runs on QNX 8.0, replayed with the bench |
| On Linux, without QNX | `make test`: 279 checks of the part models and the fault engine, under AddressSanitizer and UBSan. `make realchips`: the models against recordings of physical chips |
| On QNX 8.0 in QEMU | the quick start below, or the [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) step by step. `make bsp` and `tests/bsp/run.py`: QNX's own Pi 4 drivers on GhostBoard |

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

Open `http://127.0.0.1:8080/`. The toolchain is `qcc -Vgcc_ntox86_64`. `make ARCH=aarch64le` builds the same drivers for 64-bit Arm, the Raspberry Pi's architecture, also with no warnings under `-Wall -Wextra -Werror`; the tests run on x86_64 in QEMU. This page gives no timing figures: QEMU is not real hardware, and QNX's licence restricts publishing performance figures.

## Timeline

Every step is public and dated: commits in this repository, and pull requests and issues on QNX's GitHub.

| Date (2026) | What happened |
|---|---|
| Nov 14 | GhostBoard's first virtual GPIO, I2C and SPI drivers ([`2a45aea`](https://github.com/Mohit242-bit/ghostboard/commit/2a45aea)) and a board file for every QNX sample ([`92208ae`](https://github.com/Mohit242-bit/ghostboard/commit/92208ae)) |
| Nov 29 | Crash recovery under SLM shows defects A and B in the samples' I2C and SPI libraries ([`84d4179`](https://github.com/Mohit242-bit/ghostboard/commit/84d4179)) |
| Dec 10 | Pull requests [#3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3), [#4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4), [#5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5), [#6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6) and issues [#7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7), [#8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8), [#9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9) to QNX's samples; a [review of QNX's unreleased PCA9685 sample](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214); the [codelab](https://github.com/qnx/codelabs/pull/121) to qnx/codelabs |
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
| `pidin` chains of blocked processes, followed to the one that is stuck | [`tools/why.py`](tools/why.py) |
| A driver from QNX's Raspberry Pi 4 board support package, on the DDK I2C framework, unchanged: its `InterruptAttachThread()` / `InterruptWait()` interrupt thread runs against the controller model | [`src/bsp`](src/bsp), [`tools/fetch-bsp.sh`](tools/fetch-bsp.sh) |
| A second one, on io-spi, unchanged: `InterruptAttachEvent()` with the bus's semaphore event and `InterruptUnmask()`, as the kernel masks a level-triggered line; its DMA path through the `get_dmafuncs()` interface of `<hw/dma.h>` | [`src/bsp/spi.c`](src/bsp/spi.c), [`src/bsp/spi_shim.h`](src/bsp/spi_shim.h) |

## Check the claims yourself

| Claim | Command | You should see |
|---|---|---|
| It builds clean for both architectures | `make && make ARCH=aarch64le` | no warnings; the build uses `-Wall -Wextra -Werror` |
| The part models and fault engine are tested | `make test` (no QNX needed) | `279 checks, 0 failed` |
| The models answer like real chips | `make realchips` (no QNX needed) | `7 of 7 recordings of physical chips match GhostBoard` |
| They survive random input | `make fuzz` (clang) | 60 s of libFuzzer with no crash |
| QNX's samples run unmodified | `tests/conformance/run.py` | `31 of 31 official sample programs pass` |
| Defect C is real, and the fix works | `tests/chaos/campaign.py sht3x` | `silent corruption` under `bitflip` for QNX's sample; `detected` with the fix |
| QNX's own Pi 4 I2C and SPI drivers run on GhostBoard, and defects O, P and Q are real | `make bsp && tools/ghost deploy && tests/bsp/run.py` | `12 of 12 official I2C sample programs pass through QNX's own Raspberry Pi 4 I2C driver; 6 of 6 fault checks behave as expected` and `7 of 7 official SPI sample programs pass through QNX's own Raspberry Pi 4 SPI driver; 5 of 5 clock checks behave as expected` |
| Hardware tests can be text files | `tests/conformance/scenario.py scenarios/*.scn` | every scenario passes; the exit status is 1 if one fails |
| The diagrams are drawn by code | `tools/diagrams.py` (no QNX needed) | the SVGs in `docs/media`, written again unchanged; CI checks it on every push |
| The QNX calls are where this page says | `grep -n -e resmgr_attach -e MsgDeliverEvent -e "MsgSend(" -e procmgr_ability src/*/*.c` | the files in [QNX parts used](#qnx-parts-used) |

The conformance, campaign and scenario commands need QNX running: `tools/ghost up && tools/ghost deploy` first.

## All 17 defects

These are defects in QNX's sample code and in its Raspberry Pi 4 board support package's drivers, not in the QNX OS.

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
| H to L | PCA9685 servo, before release | channel writes, address parsing, frequency range, reset | [PR #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11), requested by its author |
| M | motor library, before release | 10 % reverse ran at 90 % | [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9); fixed in the merged library |
| N | motor library, before release | stepping backwards lurches forwards | [PR #12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) |

<details>
<summary><b>How each sample defect was found, and the fix</b></summary>


#### Confirmed on QNX 8.0: the I2C and SPI client libraries cannot recover from a driver restart

Both are in `common/rpi_i2c/rpi_i2c.c` and `common/rpi_spi/rpi_spi.c`, the client libraries every I2C and SPI sample links. A fix is in [`upstream/0001-rpi-i2c-spi-unlock-on-error.patch`](docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch), sent to QNX as [pull request #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3).

**A. Lock leak.** `open_smbus_fd()` locks `smbus_fd_mutex`, and when `open()` fails it returns without unlocking. `open()` fails whenever the driver is not running, for example while it restarts. From then on every other thread that uses I2C blocks forever. `tests/target/i2c_lock_repro.c` reproduces it on QNX 8.0: the second thread is still blocked after 2 s. With the patch it returns. The SPI library has the same code.

**B. Stale descriptor.** When the driver dies, the program's descriptor is dead and `close()` on it fails with `EBADF`. `close_smbus_fd()` then returns an error but keeps the descriptor, so the program can never open the bus again. Observed under GhostBoard: kill `i2c-ghost`, let SLM restart it, and an unpatched program prints `Bad file descriptor` forever. With the patch it recovers on the next read.

Neither shows up on a bench with a healthy driver. Both show up the first time a driver process is restarted, which is the recovery QNX's microkernel design exists to allow. They were found by killing GhostBoard's own driver processes, which is safe to do to virtual hardware.

The official samples in the conformance suite are built against the libraries exactly as QNX ships them. GhostBoard's own examples (`examples/`) are built against the patched copy.

#### Found by fault injection on QNX 8.0

GhostBoard injected faults into the virtual parts while the official samples ran unmodified (`tests/chaos/campaign.py`).

**C. `temp-humidity-sht3x` prints corrupted readings as valid.** The SHT3x sends a CRC-8 after each 16-bit value. The sample reads the CRC bytes into its buffer and never checks them. With one bit flipped on the bus, it printed values such as `Temp: 21.77°C` for a true 24.5 °C, and nothing marked them as wrong. CRC-8 detects every single-bit error, so the fix is a few lines: [`upstream/0002-sht3x-check-crc.patch`](docs/upstream/0002-sht3x-check-crc.patch). The patched program is built as `temp-humidity-sht3x-crc`. Under the same seeded fault it discards every damaged reading, and the campaign grades it "detected" instead of "silent corruption".

**D. `light-sensor-bh1750` and `pcf8591-10kpot` exit on their first failed read.** The BH1750 sample's `main()` returns `-1` the first time `smbus_read_block()` fails. The PCF8591 sample returns `EXIT_FAILURE` without printing anything. On a real board, one NACK ends the program, whether it comes from a loose jumper wire or from a driver restart. The SHT3x sample, by contrast, prints an error and tries again on the next cycle. For a tutorial this may be a deliberate simplification. For code copied into a product, it is the difference between a glitch and an outage.

**E. `mcp3008-joystick` cannot tell a missing chip from a reading.** SPI has no acknowledge. With the MCP3008 unplugged, or with a loose MISO wire, the line floats high and the sample prints `Joystick X: 1023, Y: 1023` as a real stick position. Yet the chip does give a sign of life. Just before the 10-bit result, it drives a *null bit* low (datasheet figure 6-1), and a floating line reads that bit as 1. Checking one bit turns "silent corruption" into "detected": [`upstream/0003-mcp3008-check-null-bit.patch`](docs/upstream/0003-mcp3008-check-null-bit.patch), built as `mcp3008-joystick-checked`.

**F. `ultrasonic` hangs forever after one lost echo.** The sample sends a trigger, then blocks in `MsgReceivePulse()` until the echo edges arrive, with no timeout. When the sensor is unplugged, no echo comes. The program then waits forever, and it does not resume when the sensor is plugged back in, because only the echo handler sends the next trigger. On QNX the standard remedy is a kernel timeout on the blocking call: `TimerTimeout()` with `_NTO_TIMEOUT_RECEIVE`, then send the trigger again. GhostBoard's rover example (`examples/rover`) handles a missing echo this way: it stops the motors, keeps trying, and drives on when the echo returns. Noise on the echo line (the `glitch` fault) has a second effect. The program prints false distances, such as `3.30 cm` for a true 120 cm, and it showed no correct distance in the 6 s after the noise stopped.

#### Confirmed on QNX 8.0: a short tap latches the electromagnet on

**G. `eletromagnet-relay` can leave a 12 V electromagnet energized after the button is released.** The sample's README says the magnet is energized while the button is pressed and turns off when it is released. The code instead toggles the relay on every button edge, and ignores edges that come within 100 ms of the last accepted one, as debounce. A tap shorter than 100 ms is therefore seen as a press without a release. The magnet switches on and stays on until the next press. Reproduced under GhostBoard with a 40 ms tap (`eletromagnet-relay` in [Every result](#every-result)).

The fix ([`upstream/0004-relay-follow-button.patch`](docs/upstream/0004-relay-follow-button.patch), built as `eletromagnet-relay-fixed`) reads the button level after each edge and sets the relay to match. It is then correct after contact bounce too, because the last edge always reads the final level. With the fix, the magnet is off after 400, 40 and 15 ms presses (`relay-fixed`). For a sample that switches a load able to hold steel, "off when released" is the safe behaviour.

#### Found before release: QNX's PCA9685 and motor HAT samples

Three samples were still in development when I tested them: a PCA9685 servo controller ([pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1), at `bec0353`) and a library for the Adafruit DC & Stepper Motor HAT with a DC motor program and a stepper program (the `adafruit-motorkit` branch, at `3d53756`). QNX merged both on Dec 10, 2026 ([#1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1), [#10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)). GhostBoard models the PCA9685 register by register from NXP's datasheet (Rev. 4), and the HAT's two TB6612 H-bridges with a DC motor, a 200-step stepper and hobby servos ([`src/parts/pca9685.c`](src/parts/pca9685.c)). All three programs run unmodified on QNX 8.0 and do what their READMEs say ([Every result](#every-result)). Running them, and two small probes of their library ([`tests/target/motor_throttle.c`](tests/target/motor_throttle.c), [`tests/target/stepper_steps.c`](tests/target/stepper_steps.c)), showed seven defects. The fixes are [`upstream/0005`](docs/upstream/0005-pca9685-follow-up.patch) (PCA9685, [pull request #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11)) and [`upstream/0006`](docs/upstream/0006-motor-kit-backward-steps.patch) (backward steps, [pull request #12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12)); `pca9685-findings` and `motor-kit-findings` in [Every result](#every-result) run each case with and without them. The patches as first sent, against the code before the merge, are in [`upstream/in-development/`](docs/upstream/in-development).

**H. Without `-f`, `set_pwm()` does not set the channel.** `set_pwm()` writes a channel's four registers (ON_L, ON_H, OFF_L, OFF_H) in one 4-byte transfer, which relies on the chip's register auto-increment (MODE1 bit 5). The chip powers up with auto-increment off, `init()` keeps it off (it writes MODE1 = 0x01), and only `set_frequency()` turns it on. Run the program without `-f`, and all four bytes land in LEDn_ON_L. On a freshly powered chip the output stays off. After an earlier run has left values in the channel's other registers, the output follows those: 99.98 % duty in our run, a pin stuck almost fully on.

**I. `-a 0x41` selects I2C address 0.** The help text gives the address in hex ("default 0x40"), but `-a` and `-b` are parsed with `atoi()`, which reads `0x41` as 0. Address 0 is the I2C general call address. The PCA9685 refuses the first write there and `init()` fails with "Input/output error". `strtol(optarg, NULL, 0)` reads both `0x41` and `65`.

**J. `-f` below 24 Hz runs much faster, and reports success.** `set_frequency()` stores the prescaler in a `uint8_t`. The slowest rate the PCA9685 supports is about 24 Hz (PRE_SCALE 255). For `-f 20`, the value 304 wraps to 48, and the chip runs at 124.6 Hz. `-f 0` divides by zero.

**K. The soft reset resets nothing.** `soft_reset()` writes 0x00 to register 0x06 at the PCA9685's address, and register 0x06 is LED0_ON_L. The chip's software reset is the SWRST general call: the byte 0x06 sent to address 0x00 (datasheet section 7.6). Making the reset real needs a second change, which the patch includes. `set_frequency()` writes back the MODE1 value it read, so after a real reset (MODE1 = 0x11, asleep) it would leave the oscillator off.

**L. Every channel ends with equal ON and OFF counts.** `init()` and `destroy()` call `set_pwm_all(0, 0)`. The datasheet (section 7.3.4) says the ON and OFF counts must never be programmed with the same value. The defined way to turn a channel off is the full-OFF bit (LEDn_OFF_H bit 4, an off value of 4096), which is also how the chip powers up.

**M. Reverse throttle is inverted.** In `motor_kit_dc_throttle()`, `0xFFFF * (throttle / 100.0)` is negative for a reverse throttle, and passing it on as a `uint16_t` duty cycle wraps it. -10 becomes 58983 (90 %), -75 becomes 16385 (25 %), and -100 becomes 1, which the next function treats as "fully off". On the virtual HAT, with the library as it was on the branch, throttles 100, -100, -75 and -10 drove the motor at 100 %, 0 % (coasting), -25 % and -90 %. Adafruit's Python original uses `abs(value)`; the C port lost it. QNX's own DC sample asks for -75 % rising to -60 %, and the motor runs backwards at 25 % to 40 %, the same speeds as its forward run, so on a bench it looks right. On a robot, "back up slowly" becomes "back up at 90 %", and "full reverse" does not move it. The fix is `abs()`.

**N. Steps backwards past the start use the wrong coils.** `update_coils()` picks the coil pair from `current_microstep / microsteps`. Adafruit's Python has `//`, which rounds down; C's `/` rounds toward zero. The two differ for every negative position that is not a whole step. So stepping backwards from the start in DOUBLE, INTERLEAVE or MICROSTEP style energizes the coils of the mirror-image position. On the virtual stepper, 8 interleaved half steps backwards lurched forwards 4 times, and once flipped the field by half a turn, where a real motor stalls or skips. 4 DOUBLE steps backwards stepped forwards first, then ended a full step short (-2.5 steps instead of -3.5). QNX's own stepper program is not affected, because it steps forwards first and never goes below its start position. The fix rounds down explicitly.

**What happened at QNX.** I first sent H to L as a [review of pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214), and M and N as [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9). The PCA9685 sample's author answered the review (*"Thanks for the review"*) and asked for the fixes as a separate pull request: that is [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11). The motor library merged later that day ([#10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)) contains `abs(throttle)`, the change issue #9 proposed for M; the branch I tested did not. The pull request does not mention the issue, so I do not claim it as mine, only that M is fixed. N is still in the merged code; [#12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) fixes it.

#### Not yet confirmed on hardware

These come from the models alone and need a physical board to confirm.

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

- `temp-humidity-sht3x`: the sensor sends a CRC with each value
- `temp-humidity-sht3x-crc`: the same sample with docs/upstream/0002 applied: it checks the CRC
- `pcf8591-10kpot`: prints only when the value changes
- `mcp3008-joystick`: SPI: no acknowledge, so a missing chip cannot be told from a reading
- `mcp3008-joystick-checked`: the same sample with docs/upstream/0003 applied: it checks the null bit the chip sends
- `mcp9808 (GhostBoard example)`: GhostBoard's reference example: patched client library, two reads must agree, range check
- `ultrasonic`: tolerance 6 cm: single readings jitter in a VM
- `pir-sensor`: nobody moves during the test, so any motion report is false. A missing PIR reads as no motion, which the sample cannot tell apart: graded tolerated, but worth knowing

</details>

<details>
<summary><b>Every result</b> (31 QNX samples and 9 GhostBoard checks, run on QNX 8.0)</summary>

### Every result

Run on 2026-12-12 from a fresh clone of this repository. Target: QNX 8.0, QEMU x86_64. Samples: `github.com/qnx/Raspberry-Pi-Hardware-Component-Samples` at `4d3db29`, built unmodified.

**31 of 31 official sample programs pass** (25 of 25 sample projects). These are the C programs; the repository's Python samples are not run, and Trilobot, which maps GPIO registers directly, is not among them. Each one is a pass or fail test of what the program printed and of what the virtual parts did.

| Program | QNX sample project | Result | What was checked |
|---|---|---|---|
| `led-blink` | led-blink | pass | LED on GPIO16 toggles every 0.5 s |
| `led-button` | led-button | pass | button edges arrive as pulses; the LED is on while the button is held and off when it is released |
| `eletromagnet-relay` | eletromagnet-relay | pass | button edges toggle the relay; a 0.4 s press energizes then releases it, a 40 ms tap leaves it latched on (finding G) |
| `led-rgb` | led-rgb-4-wire | pass | RGB LED cycles red, green, blue, yellow, white |
| `pir-sensor` | pir-sensor | pass | PIR input read by polling; LED follows motion |
| `7-segment-display` | 7-segment-display | pass | segments decode to the digits 0, 1, 2, 3 in order |
| `4-digit-7-segment` | 4-digit-7-segment-display | pass | multiplexed digits read back as a rising 4-digit counter (0010 then 0022) |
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
| `fastled-rgb-set` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (204 colours seen on the first 32 LEDs) |
| `fastled-color-temp` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (215 colours seen on the first 32 LEDs) |
| `fastled-demo-reel` | led-strip-matrix | pass | WS281x frames decode from the SPI bit stream (254 colours seen on the first 32 LEDs) |
| `pca9685-servo-controller` | pca9685-servo-controller | pass | 50 Hz PWM; servo 0 turns to 89 degrees (305 counts, 1.49 ms), servo 1 to 135 degrees (410 counts, 2.00 ms) |
| `adafruit-dc-motor-test` | adafruit-dc-stepper-hat | pass | motor 3 runs forwards at 25 to 39 % and backwards at 75 to 60 %, as the sample asks |
| `adafruit-stepper-test` | adafruit-dc-stepper-hat | pass | stepper port 1 turns 200 full steps (one revolution) forwards and back to the start, no stall |
| `fault-unplug` | (GhostBoard feature) | pass | unplugging the sensor makes the bus NACK and the sample report the failure |
| `rover` | (GhostBoard feature) | pass | drove 1.6 m avoiding walls with sonar and compass; stops when the sonar is unplugged, resumes after |
| `chip-mcp9808` | (GhostBoard feature) | pass | chip file mcp9808.chip: datasheet decoding gives 25, -12.5 and 100.0625 C exactly |
| `crash-recovery` | (GhostBoard feature) | pass | killed i2c-ghost, then ghostd: SLM restarted each, the program recovered both times (30, 31.5, 42.5 C) |
| `freeze` | (GhostBoard feature) | pass | froze ghostd: the sample waited REPLY blocked on i2c-ghost, and i2c-ghost on ghostd (pidin), and ghost why followed that chain to the stopped ghostd; thawed, it went on and read 31.50 C |
| `least-privilege` | (GhostBoard feature) | pass | ghostd runs as uid and gid 1100 with root's abilities locked (pidin, and its own check), and still serves I2C and the bench |
| `relay-fixed` | (GhostBoard feature) | pass | with patch 0004 the magnet is on only while the button is held: off after 400, 40 and 15 ms presses |
| `pca9685-findings` | (GhostBoard feature) | pass | H: without -f, auto-increment is off and channel 0 stays off; I: -a 0x40 writes to address 0x00; J: -f 20 runs at 124.6 Hz; K: the soft reset is a write of 0 to LED0_ON_L; L: all 16 channels end with ON = OFF. With patch 0005 (pull request to QNX) all five are gone |
| `motor-kit-findings` | (GhostBoard feature) | pass | M: throttle 100, -100, -75, -10 drove at [100, 0, -25, -90] % on the development branch, [100, -100, -75, -10] as QNX merged it; N: 8 half steps back lurch forward 4 times and stall 1 time(s), 4 double steps back end at -2.5 steps instead of -3.5 (patched: clean, -3.5) |

Generated by `tests/conformance/run.py`.

</details>

## Contributing, security and changes

[CONTRIBUTING.md](CONTRIBUTING.md) says how to build, test and send a change, [SECURITY.md](SECURITY.md) how to report a vulnerability privately, and [CHANGELOG.md](CHANGELOG.md) what each release changed.

## Licence

Apache-2.0. Every file carries its licence and copyright in [REUSE](https://reuse.software) form: an SPDX header, or an entry in [`REUSE.toml`](REUSE.toml). QNX SDK files and sample programs are not included; see [NOTICE](NOTICE).
