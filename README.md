# GhostBoard

Virtual Raspberry Pi hardware for QNX 8.0. QNX's own hardware samples run unmodified in QEMU, with no board and no parts, and you can break the parts on purpose. One level lower, QNX's own Raspberry Pi 4 I2C and SPI drivers run unchanged on register-level models of the Pi's I2C and SPI controllers.

[![ci](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml/badge.svg)](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml) [![QNX SDP 8.0](https://img.shields.io/badge/QNX-SDP%208.0-1C1917)](#qnx-parts-used) [![target: QEMU x86_64](https://img.shields.io/badge/target-QEMU%20x86__64-3178C6)](#quick-start) [![also builds for aarch64le](https://img.shields.io/badge/also%20builds-aarch64le-3178C6)](#quick-start) [![real-chip recordings: 7 of 7 match](https://img.shields.io/badge/real--chip%20recordings-7%20of%207%20match-2ea44f)](#checked-against-real-chips) [![QNX's Pi 4 I2C and SPI drivers: 19 of 19 samples](https://img.shields.io/badge/QNX%27s%20Pi%204%20I2C%20%2B%20SPI%20drivers-19%20of%2019%20samples-2ea44f)](#qnxs-own-raspberry-pi-4-drivers-on-ghostboard) [![QNX Global Hackathon 2026: Low-level Software](https://img.shields.io/badge/QNX%20Global%20Hackathon%202026-Low--level%20Software-8B5CF6)](https://devpost.com/software/ghostboard-t1cngj) [![license: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-2ea44f)](LICENSE)

[![Demo video (2:48)](docs/media/video.jpg)](https://youtu.be/Gm_jJzPqmbQ)

[Demo video](https://youtu.be/Gm_jJzPqmbQ) · [Recorded QNX sessions in your browser](https://mohit242-bit.github.io/ghostboard/demo/) · [Codelab](https://mohit242-bit.github.io/ghostboard/codelab/) ([sent to QNX](https://github.com/qnx/codelabs/pull/121))

| 31 / 31 | 19 / 19 | 25 | 7 / 7 | 14 + 3 | 7 |
|:-:|:-:|:-:|:-:|:-:|:-:|
| QNX hardware samples run unmodified | I2C and SPI samples also pass through QNX's own Pi 4 I2C and SPI drivers | part types modelled register by register | recordings of physical chips reproduced | defects found: 14 in QNX's sample code, 3 in its Pi 4 I2C and SPI drivers | pull requests sent to QNX |

## Why

The code that handles a failing part is the hardest code in a device to test. A loose wire or a noisy bus does not fail on demand, and never the same way twice, and in many projects the board arrives after the software is due. On QNX a driver is an ordinary process that answers messages, so a program cannot tell a hardware driver from one that only pretends, and that one can fail on command. Run against GhostBoard, QNX's own sample programs showed 14 defects that a healthy bench never shows. QNX's own Raspberry Pi 4 I2C and SPI drivers, run on GhostBoard's models of the Pi's controllers, showed 3 more.

## Who it is for

- **Teams building on QNX before the boards exist.** The software can be tested while the hardware is still being made, or is shared between people, so the failure paths get tested early and not last.
- **Safety-critical work.** Safety standards for road vehicles, such as ISO 26262, list fault injection among their test methods. GhostBoard injects those faults on demand and repeats them exactly, with no real device at risk.
- **People learning QNX.** The [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) needs no board, and the recorded sessions need nothing installed.

## Try it

| | |
|---|---|
| In your browser, nothing to install | [Recorded QNX sessions](https://mohit242-bit.github.io/ghostboard/demo/): real runs on QNX 8.0, replayed with the bench |
| On Linux, without QNX | `make test`: 279 checks of the part models and the fault engine, under AddressSanitizer and UBSan. `make realchips`: the models against recordings of physical chips |
| On QNX 8.0 in QEMU | the [quick start](#quick-start) below, or the [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) step by step. `make bsp` and `tests/bsp/run.py`: QNX's own Pi 4 I2C and SPI drivers on GhostBoard |

## For judges

| Criterion | Where to look |
|---|---|
| Technological implementation | [`src/ghostd/gpio.c`](src/ghostd/gpio.c): the `/dev/gpio/msg` resource manager, with pin edges sent as pulses by `MsgDeliverEvent()`. [`src/i2c-ghost`](src/i2c-ghost) and [`src/spi-ghost`](src/spi-ghost): drivers on the DDK I2C and SPI frameworks. [`src/parts`](src/parts): 25 parts modelled register by register, checked against [real chips](#checked-against-real-chips). 31 of 31 QNX samples pass on QNX 8.0 ([every result](#every-result)). [`src/bsp`](src/bsp): the Pi 4's I2C and SPI controllers modelled register by register, with DMA channels for the SPI, so [QNX's own Pi 4 I2C and SPI drivers](#qnxs-own-raspberry-pi-4-drivers-on-ghostboard) run on GhostBoard unchanged |
| Design | One command for the whole bench ([`tools/ghost`](tools/ghost)), a web bench served from QNX, a phone as the sensors, hardware tests as text files, new I2C chips with no C code, a [codelab](https://mohit242-bit.github.io/ghostboard/codelab/) and [recorded sessions](https://mohit242-bit.github.io/ghostboard/demo/) to try in a browser |
| Potential impact | [14 defects in QNX's own samples](#what-it-found-in-qnxs-samples), 6 pull requests and 3 issues sent to QNX, 7 of them caught before release. [3 defects in QNX's Raspberry Pi 4 I2C and SPI drivers](#qnxs-own-raspberry-pi-4-drivers-on-ghostboard), with fixes; the I2C fix is sent to QNX as [a pull request](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2). Programs tested on QNX before the board exists, and through the failures a bench never shows |
| Innovation & AI creativity | A program cannot tell GhostBoard from a Raspberry Pi, because on QNX a driver is a process. Faults on demand: a flipped bit, a loose wire, a stuck sensor, a crashed or hung driver, and `tools/ghost why` names the process a program is waiting on. Board support drivers from QNX run on models of the Pi's controllers, which log every register access the driver makes and can hold its thread at the moment that matters. A coding agent can run the bench through the MCP server in [`tools/ghost_mcp.py`](tools/ghost_mcp.py) |

## How it works

GhostBoard is three processes on the Raspberry Pi's device paths, with parts modelled register by register behind them.

![QNX samples open /dev/gpio/msg, /dev/i2c1 and /dev/io-spi; ghostd, i2c-ghost and spi-ghost answer](docs/media/system.png)

- `ghostd`: GPIO resource manager, the 25 part types, and a web page served from QNX that shows them
- `i2c-ghost`, `spi-ghost`: drivers built on the QNX DDK I2C and SPI frameworks, forwarding each transfer to `ghostd` with `MsgSend`
- or, with `GHOST_I2C=bsp` and `GHOST_SPI=bsp`, `i2c-bcm2711` and `spi-bcm2711`: QNX's own Raspberry Pi 4 I2C and SPI drivers, on GhostBoard's models of the Pi's I2C and SPI controllers ([below](#qnxs-own-raspberry-pi-4-drivers-on-ghostboard))

## Quick start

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

## What you can do with it

- Unplug a part, add noise, flip a bit, freeze a reading: `tools/ghost fault <part> <fault>`
- Kill a driver and let SLM restart it: `tools/ghost crash i2c-ghost`
- Hang a driver and find who is waiting: `tools/ghost freeze ghostd`, then `tools/ghost why <program>`
- Run QNX's own Pi 4 I2C and SPI drivers in place of GhostBoard's, break the Pi's I2C controller under them, and see every register access: `make bsp`, `GHOST_I2C=bsp GHOST_SPI=bsp tools/ghost start <board>`, `tools/ghost bsc <clkt|preempt us>`, `tools/ghost spi trace`
- Write a hardware test as a text file: `tests/conformance/scenario.py scenarios/*.scn`
- Add a register-based I2C chip with no C code: see [`chips/mcp9808.chip`](chips/mcp9808.chip)
- Use an Android phone as the sensors: `adb reverse tcp:8080 tcp:8080`, then open `http://localhost:8080/?phone`

  ![Tilting a phone moves QNX's IMU sample; covering its camera drops the light sensor to 0 lx](docs/media/phone.gif)

- Let a coding agent drive the board through the MCP server in [`tools/ghost_mcp.py`](tools/ghost_mcp.py)

## Checked against real chips

The part models follow the datasheets. To check them against silicon, `make realchips` replays logic-analyzer recordings of physical chips from the [sigrok project's public collection](https://github.com/sigrokproject/sigrok-dumps) (public domain, downloaded at a pinned commit and checked by SHA-256). No QNX is needed.

| Recording | What is compared | Result |
|---|---|---|
| BH1750 light sensor, at measurement time 69 and at 254 | every command is acknowledged as the chip acknowledged it; every reading is the same bytes; the resolution is 0.83 and 0.11 lx per count, as the recordings' notes say | 15 of 15 transfers |
| SHT31 temperature and humidity sensor, 12 single-shot measurements | every reading is the same 6 bytes, including the 24 CRC bytes the chip computed; 25.8 to 26.2 °C and 27.6 to 28.3 %RH, where the notes say about 25 °C and 28 %RH | 24 of 24 transfers |
| HD44780 character display, four recordings of an Arduino driving it | the same nibbles, sent to the `lcd1602` model through its PCF8574, leave on the screen the text the notes say was shown | 4 of 4 |

The first run found a bug in GhostBoard's own model: the BH1750 ignored its measurement-time register, so for the recording made at 254 the chip answered `00 E2` and the model `00 3D`. The model now follows the datasheet there, and a host test checks it. The CRC bytes are the ones defect C below is about: GhostBoard computes them as the real SHT31 does.

## QNX's own Raspberry Pi 4 drivers, on GhostBoard

GhostBoard's drivers take the place of the Pi's drivers. It can also go one level lower and run the Pi's driver itself. [`src/bsp/bsc.c`](src/bsp/bsc.c) models the Raspberry Pi 4's I2C controller (BSC1 in the BCM2711) register by register, from Broadcom's datasheet: its 16-byte FIFO, its status bits, its interrupt line, and bytes that take as long as they would on the wire. `make bsp` builds `i2c-bcm2711`, the I2C driver in [QNX's Raspberry Pi 4 board support package](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4), from QNX's source, unchanged: [`tools/fetch-bsp.sh`](tools/fetch-bsp.sh) downloads it at a pinned commit and checks every file's SHA-256. A header included before each of its files ([`src/bsp/bsc_shim.h`](src/bsp/bsc_shim.h)) sends its register reads and writes, and its waits for the interrupt, to the model. Its transfer logic, interrupt thread, timeouts and error handling run as they would on a Pi, and the bytes reach GhostBoard's parts. It builds for x86_64 and for aarch64le, the Pi's architecture; it runs here on x86_64.

![QNX's Raspberry Pi 4 I2C driver reads the light sensor: each register access it makes, the interrupt, and the I2C wire, from a trace taken on QNX 8.0](docs/media/pi4-driver.gif)

`tests/bsp/run.py` runs QNX's I2C samples through QNX's driver, then breaks the controller ([full results](docs/bsp.md)):

- **12 of 12** official I2C sample programs pass through it: light, temperature, ADC, display, LEDs, two IMUs, servos, DC and stepper motors. An unplugged sensor is reported as an error, as it should be.
- **Two defects in the driver**, each shown by a controller fault and each gone with [`src/bsp/fixes.patch`](src/bsp/fixes.patch) (10 lines added, 5 removed), sent to QNX as [pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2):

| Controller fault | QNX's driver as published | With the fix |
|---|---|---|
| `ghost bsc preempt 2000`: the driver's thread is held for 2 ms just after it starts a transfer, as when a higher-priority thread is ready at that moment | the light sensor received the command `10`, and the driver reported an I/O error | 10 readings of 300 lx, no errors |
| `ghost bsc clkt`: the sensor holds the clock past the controller's timeout | the sensor sent no data, and the sample printed `lux: 0` with no error | the sample is told the read failed |
| the same fault in the middle of a run, while the light goes from 300 to 1234 lx | the sample kept printing `lux: 300`, the last real reading, with no error | the sample is told the read failed |

**O. A finished transfer can be reported as failed.** The driver's interrupt thread signals a condition variable when a transfer ends, and the thread that started the transfer waits on it with no flag to check. If the transfer ends before that thread reaches the wait, the signal is lost: the driver waits out its timeout and reports a failure for a transfer the device received. A program that retries then sends the command twice. The fix waits only while a flag, set under the mutex, says the transfer is still running.

**P. A clock-stretch timeout is reported as success.** The interrupt thread masks the status register with `0x1FF`, then tests it for `CLKT`, which is bit 9 (`0x200`), so that test can never be true. A transfer the controller ended on a clock-stretch timeout is reported as done, and the program gets bytes that never came from the device: zeros on a fresh start, otherwise the bytes of an earlier read. So a sensor that stops answering looks like a sensor whose value stopped changing. The fix masks with `0x3FF`.

Both faults, recorded on QNX 8.0 with QNX's driver: [watch the session in your browser](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-driver).

### The SPI driver

[`src/bsp/spi.c`](src/bsp/spi.c) does the same for the Pi 4's SPI controller (SPI0): its two 64-byte FIFOs, the CS, CLK and DLEN registers, the chip selects, the clock divider, the interrupt line, and the DMA requests. `make bsp` builds `spi-bcm2711`, the SPI driver from the same package, unchanged, on QNX's io-spi framework ([`src/bsp/spi_shim.h`](src/bsp/spi_shim.h)). In place of the BCM2711 DMA library, GhostBoard gives it DMA channels that serve the model's FIFOs, so the driver's DMA path runs too. Each transfer reaches GhostBoard's parts with the clock rate it moved at, and `tools/ghost spi trace` logs every register access.

- **7 of 7** official SPI sample programs pass through it: the MCP3008 joystick, the MAX7219 LED matrix, the game that uses both on one bus, and the four LED-strip programs, whose 32-bit transfers go by DMA.
- **One defect in the driver**, shown in GhostBoard's bus log and gone with [`src/bsp/spi-fixes.patch`](src/bsp/spi-fixes.patch) (16 lines added):

| Two devices on SPI0 ([`tests/target/spi_rates.c`](tests/target/spi_rates.c)) | QNX's driver as published | With the fix |
|---|---|---|
| The MCP3008 on CE0 set up for 1 MHz, as QNX's joystick sample sets it, and the MAX7219 on CE1 for 10 MHz, as QNX's LED matrix sample sets it. Then read the MCP3008 | `spi0.0 joystick at 10 MHz: tx [01 80 00] rx [00 02 00] - faster than the part is rated for (3.6 MHz)` | `spi0.0 joystick at 1 MHz: tx [01 80 00] rx [00 02 00]` |
| CE1 set up for 10 MHz with 32-bit words, then CE0 for 2 MHz. Then a 64-byte DMA transfer to CE1 | it moved at 2 MHz | it moved at 10 MHz |

**Q. Every chip select gets the clock rate that was set last.** The BCM2711 has one clock register, CLK, for all its chip selects. The driver writes CLK when a device is set up with a new rate, and never when it starts a transfer. So once a second device is set up, the first device's transfers move at the second device's rate. The MCP3008 is rated for 3.6 MHz at 5 V and 1.35 MHz at 2.7 V; on a bus it shares with the MAX7219, it is read at 10 MHz. The fix writes CLK from the device's own rate at the start of each transfer, by FIFO or by DMA. The register trace shows the defect directly: the last write to CLK before the MCP3008 read is the MAX7219's set-up.

![QNX's Raspberry Pi 4 SPI driver reads the MCP3008, register by register. As published, the last write to CLK is the MAX7219's set-up, so the read moves at 10 MHz; with spi-fixes.patch, the driver writes the MCP3008's own rate, 1 MHz, before the transfer](docs/media/pi4-spi-driver.png)

The full traces, with and without the fix, are in [docs/bsp.md](docs/bsp.md). Both runs, recorded on QNX 8.0 with QNX's driver: [watch the session in your browser](https://mohit242-bit.github.io/ghostboard/demo/?replay=pi4-spi-driver).

These three are in the board support package's drivers, not in the QNX OS. The SPI driver waits for its interrupt on a semaphore, which keeps a post made before the wait, so it does not have defect O.

## What it found in QNX's samples

All 31 official sample programs pass unmodified. Breaking the virtual parts also showed 14 defects in the sample code. These are defects in samples, not in the QNX OS.

| | Sample | Defect | At QNX |
|---|---|---|---|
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
<summary><b>How each defect was found, and the fix</b></summary>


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
<summary><b>Fault campaign</b> (10 programs against every fault, run on QNX 8.0)</summary>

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

**31 of 31 official sample programs pass** (25 of 25 sample projects). These are the C programs; the repository's Python samples are not run, and Trilobot, which maps GPIO registers directly, is not among them.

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
| The QNX calls are where this page says | `grep -n -e resmgr_attach -e MsgDeliverEvent -e "MsgSend(" -e procmgr_ability src/*/*.c` | the files in [QNX parts used](#qnx-parts-used) |

The conformance, campaign and scenario commands need QNX running: `tools/ghost up && tools/ghost deploy` first.

## Licence

Apache-2.0. QNX SDK files and sample programs are not included; see [NOTICE](NOTICE).
