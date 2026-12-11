# GhostBoard

Virtual Raspberry Pi hardware for QNX 8.0. QNX's own hardware samples run unmodified in QEMU, with no board and no parts, and you can break the parts on purpose.

[![ci](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml/badge.svg)](https://github.com/Mohit242-bit/ghostboard/actions/workflows/ci.yml)

[![Demo video (2:49)](docs/media/video.jpg)](https://youtu.be/OPfp5BLXDxw)

[Demo video](https://youtu.be/OPfp5BLXDxw) · [Recorded QNX sessions in your browser](https://mohit242-bit.github.io/ghostboard/demo/) · [Codelab](https://mohit242-bit.github.io/ghostboard/codelab/) ([sent to QNX](https://github.com/qnx/codelabs/pull/121))

QNX Global Hackathon 2026, Low-level Software.

## How it works

On QNX a driver is an ordinary process that answers messages, so a program cannot tell a hardware driver from a pretend one. GhostBoard is three such processes on the Raspberry Pi's device paths, with parts modelled register by register behind them.

![QNX samples open /dev/gpio/msg, /dev/i2c1 and /dev/io-spi; ghostd, i2c-ghost and spi-ghost answer](docs/media/system.png)

- `ghostd`: GPIO resource manager, the 25 part types, and a web page served from QNX that shows them
- `i2c-ghost`, `spi-ghost`: drivers built on the QNX DDK I2C and SPI frameworks, forwarding each transfer to `ghostd` with `MsgSend`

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

Open `http://127.0.0.1:8080/`. The toolchain is `qcc -Vgcc_ntox86_64`.

## What you can do with it

- Unplug a part, add noise, flip a bit, freeze a reading: `tools/ghost fault <part> <fault>`
- Kill a driver and let SLM restart it: `tools/ghost crash i2c-ghost`
- Hang a driver and find who is waiting: `tools/ghost freeze ghostd`, then `tools/ghost why <program>`
- Write a hardware test as a text file: `tests/conformance/scenario.py scenarios/*.scn`
- Add a register-based I2C chip with no C code: see [`chips/mcp9808.chip`](chips/mcp9808.chip)
- Use an Android phone as the sensors: `adb reverse tcp:8080 tcp:8080`, then open `http://localhost:8080/?phone`
- Let a coding agent drive the board through the MCP server in [`tools/ghost_mcp.py`](tools/ghost_mcp.py)

## What it found in QNX's samples

All 31 official sample programs pass unmodified ([results](docs/conformance.md)). Breaking the virtual parts also showed 14 defects in the sample code ([details](docs/findings.md)). These are defects in samples, not in the QNX OS.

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

## QNX parts used

| What | Where |
|---|---|
| Resource manager (`resmgr_attach`, `_IO_MSG`), pin edges as pulses | [`src/ghostd/gpio.c`](src/ghostd/gpio.c) |
| DDK I2C and SPI driver frameworks | [`src/i2c-ghost`](src/i2c-ghost), [`src/spi-ghost`](src/spi-ghost) |
| Message passing, reconnect after a restart | [`src/ghostd/ipc.c`](src/ghostd/ipc.c), [`src/i2c-ghost/i2c_ghost.c`](src/i2c-ghost/i2c_ghost.c) |
| System Launch and Monitor | [`tools/ghost`](tools/ghost) (`slm_config`) |
| `procmgr_ability()`, then drop root | [`src/ghostd/sandbox.c`](src/ghostd/sandbox.c) |
| `pidin` blocked chains | [`tools/why.py`](tools/why.py) |

## Tests

```bash
make test                   # unit tests under ASan/UBSan, no QNX needed
make fuzz                   # libFuzzer over every part model (clang)
tests/conformance/run.py    # QNX's samples and the findings, on the QNX target
tests/chaos/campaign.py     # every program against every fault, on the QNX target
```

## Limits

- Not yet compared with a physical Raspberry Pi. The models follow datasheets.
- No timing claims: QEMU is not real hardware, and QNX's licence restricts publishing performance figures.
- The Python samples are not covered. Trilobot maps GPIO registers directly, so it does not run.

## Licence

Apache-2.0. QNX SDK files and sample programs are not included; see [THIRD_PARTY.md](THIRD_PARTY.md).
