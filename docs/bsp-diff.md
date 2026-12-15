# GhostBoard's drivers against QNX's Pi 4 drivers, on the wire

<!-- SPDX-FileCopyrightText: 2026 Mohit Rawat -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

Written by [`tests/bsp/diff.py`](../tests/bsp/diff.py). GhostBoard's own drivers (`i2c-ghost`, `spi-ghost`) hand each transfer to the parts in one message. QNX's own Raspberry Pi 4 drivers (`i2c-bcm2711`, `spi-bcm2711`, built unchanged from QNX's source) move it register by register through GhostBoard's models of the Pi's I2C and SPI controllers. If GhostBoard's drivers stand in faithfully for the Pi's, a sample puts the same bytes on the wire through either one.

Each official QNX sample that talks I2C or SPI ran twice on the same board, for 3 seconds each time, once through each driver, and was then stopped with `SIGKILL`. Every transfer the parts saw was taken from GhostBoard's bus log and the two runs were compared transfer by transfer, up to the shorter run. A transfer too long to show in the log is compared by its length and a checksum of every byte sent and received. The clock rate is left out: GhostBoard's driver does not model one, and QNX's SPI driver sets the wrong one between devices ([defect Q](bsp.md)).

**16 of 16 samples put byte-for-byte the same transfers on the wire through both drivers.** The other 3 draw from the clock or from random numbers, so their bytes differ from run to run whichever driver carries them; 3 of 3 put the same transfers on the wire in device and size. 8,199 transfers compared in all.

| Sample | Bus | Transfers compared | Result | First transfer |
|---|---|---|---|---|
| `light-sensor-bh1750` | I2C | 18 | same, byte for byte | `i2c1 0x23 light: write [10]` |
| `temp-humidity-sht3x` | I2C | 16 | same, byte for byte | `i2c1 0x44 climate: write [30 93]` |
| `pcf8591-10kpot` | I2C | 550 | same, byte for byte | `i2c1 0x48 adc: write [40]` |
| `pcf8591-led-control` | I2C | 547 | same, byte for byte | `i2c1 0x48 adc: write [40]` |
| `pcf8591-ggboard` | I2C | 3132 | same, byte for byte | `i2c1 0x48 adc: write [40]` |
| `lcd-1602` | I2C | 750 | same, byte for byte | `i2c1 0x27 lcd: write [00 30]` |
| `sn3218a-rgb-led` | I2C | 62 | same, byte for byte | `i2c1 0x54 leds: write [17 FF]` |
| `imu-bno055` | I2C | 315 | same, byte for byte | `i2c1 0x28 imu: write [00]` |
| `imu-icm20948` | I2C | 413 | same, byte for byte | `i2c1 0x69 imu: write [7F 00]` |
| `pca9685-servo-controller` | I2C | 16 | same, byte for byte | `i2c1 0x40 servos: write [FA 00 00 00 00]` |
| `adafruit-dc-motor-test` | I2C | 77 | same, byte for byte | `i2c1 0x60 hat: write [FA 00 00 00 00]` |
| `adafruit-stepper-test` | I2C | 1624 | same, byte for byte | `i2c1 0x60 hat: write [FA 00 00 00 00]` |
| `led-max7219-matrix` | SPI | 30 | same, byte for byte | `spi0.0 matrix: tx [0C 00] rx [00 00]` |
| `mcp3008-joystick` | SPI | 64 | same, byte for byte | `spi0.0 joystick: tx [01 80 00] rx [00 02 00]` |
| `ws281x-rainbow` | SPI | 108 | same, byte for byte | `spi0.0 strip, 8244 bytes, sum c33d8759` |
| `fastled-rgb-set` | SPI | 165 | same, byte for byte | `spi0.0 strip, 8244 bytes, sum e7567ec5` |
| `joystick-matrix-game` | SPI | 141 | same devices and sizes; the same bytes for the first 21, then the sample puts its target at random, seeded with the time (`srand(time(NULL))`) | at transfer 22, ours `spi0.1 matrix: tx [06 20] rx [00 00]`, QNX's `spi0.1 matrix: tx [03 20] rx [00 00]` |
| `fastled-color-temp` | SPI | 7 | same devices and sizes; from the first transfer, the sample picks its colour from the clock (`millis() / 1000`) | at transfer 1, ours `spi0.0 strip, 8244 bytes, sum ccaa4a99`, QNX's `spi0.0 strip, 8244 bytes, sum 77d0d479` |
| `fastled-demo-reel` | SPI | 164 | same devices and sizes; the same bytes for the first 6, then the sample draws random glitter, timed by the clock | at transfer 7, ours `spi0.0 strip, 8244 bytes, sum 0f12f721`, QNX's `spi0.0 strip, 8244 bytes, sum 2143a75d` |

## Bugs planted in GhostBoard's drivers

Written by [`tests/bsp/plant.py`](../tests/bsp/plant.py). One bug at a time, of the kind a driver writer makes, was planted in GhostBoard's own I2C or SPI driver, built, put on the target, and three samples were compared through it with the same samples through QNX's Pi 4 driver. A bug that changes only what reaches the program, not the wire, was also run against that sample's conformance check. **6 of 7 were caught.**

| The bug | In | The line, changed | Caught by |
|---|---|---|---|
| a write loses its last byte | [`i2c_ghost.c`](../src/i2c-ghost/i2c_ghost.c) | `dev->msg.hdr.tx_len = txlen > 1 ? txlen - 1 : txlen;` | `temp-humidity-sht3x`: ours `i2c1 0x44 climate: write [30] refused (NACK)`, QNX's `i2c1 0x44 climate: write [30 93]` |
| a read asks the chip for one byte fewer | [`i2c_ghost.c`](../src/i2c-ghost/i2c_ghost.c) | `dev->msg.hdr.rx_len = rxlen > 1 ? rxlen - 1 : rxlen;` | `light-sensor-bh1750`: ours `i2c1 0x23 light: read  [01]`, QNX's `i2c1 0x23 light: read  [01 68]` |
| a write-then-read leaves out its write | [`i2c_ghost.c`](../src/i2c-ghost/i2c_ghost.c) | `(void)send_buf; (void)send_len; return transfer(hdl, NULL, 0, recv_buf, recv_len);` | not caught: QNX's I2C framework sends a write-then-read to GhostBoard's driver as a `send()` and a `recv()`. `<hw/i2c.h>` describes `xfer()` for controllers that report `I2C_CAPS_FORCE_STOP`, which GhostBoard's driver does not, and the changed line did not run |
| the address goes out in 8-bit form | [`i2c_ghost.c`](../src/i2c-ghost/i2c_ghost.c) | `dev->addr = addr << 1;` | `light-sensor-bh1750`: no transfer at all |
| every transfer goes to chip select 0 | [`spi_ghost.c`](../src/spi-ghost/spi_ghost.c) | `dev->msg.hdr.target = 0;` | `joystick-matrix-game`: ours `spi0.0 joystick: tx [0C 00] rx [00 10]`, QNX's `spi0.1 matrix: tx [0C 00] rx [00 00]` |
| the last byte of each transfer is not copied | [`spi_ghost.c`](../src/spi-ghost/spi_ghost.c) | `memcpy(dev->msg.data, buf, tnbytes ? tnbytes - 1 : 0);` | `led-max7219-matrix`: ours `spi0.0 matrix: tx [0B 00] rx [00 00]`, QNX's `spi0.0 matrix: tx [0B 07] rx [00 00]` |
| the bytes read reach the program one place late | [`spi_ghost.c`](../src/spi-ghost/spi_ghost.c) | `if (rnbytes) { buf[0] = 0; memcpy(buf + 1, dev->msg.data, rnbytes - 1); }` | the wire is the same; `mcp3008-joystick`'s conformance check fails: timed out waiting for: output matching /Joystick X:\s+512, Y:\s+512/ |
