# Findings

Things the simulation showed about QNX's official samples.

## Confirmed on QNX 8.0: the I2C and SPI client libraries cannot recover from a driver restart

Both are in `common/rpi_i2c/rpi_i2c.c` and `common/rpi_spi/rpi_spi.c`, the client libraries every I2C and SPI sample links. A fix is in [`upstream/0001-rpi-i2c-spi-unlock-on-error.patch`](upstream/0001-rpi-i2c-spi-unlock-on-error.patch). It has not been sent to QNX.

**A. Lock leak.** `open_smbus_fd()` locks `smbus_fd_mutex`, and when `open()` fails it returns without unlocking. `open()` fails whenever the driver is not running, for example while it restarts. From then on every other thread that uses I2C blocks forever. `tests/target/i2c_lock_repro.c` reproduces it on QNX 8.0: the second thread is still blocked after 2 s. With the patch it returns. The SPI library has the same code.

**B. Stale descriptor.** When the driver dies, the program's descriptor is dead and `close()` on it fails with `EBADF`. `close_smbus_fd()` then returns an error but keeps the descriptor, so the program can never open the bus again. Observed under GhostBoard: kill `i2c-ghost`, let SLM restart it, and an unpatched program prints `Bad file descriptor` forever. With the patch it recovers on the next read.

Neither shows up on a bench with a healthy driver. Both show up the first time a driver process is restarted, which is the recovery QNX's microkernel design exists to allow. They were found by killing GhostBoard's own driver processes, which is safe to do to virtual hardware.

The official samples in the conformance suite are built against the libraries exactly as QNX ships them. GhostBoard's own examples (`examples/`) are built against the patched copy.

## Found by fault injection on QNX 8.0

GhostBoard injected faults into the virtual parts while the official samples ran unmodified (`tests/chaos/campaign.py`; full table in [robustness.md](robustness.md)).

**C. `temp-humidity-sht3x` prints corrupted readings as valid.** The SHT3x sends a CRC-8 after each 16-bit value. The sample reads the CRC bytes into its buffer and never checks them. With one bit flipped on the bus, it printed values such as `Temp: 21.77°C` for a true 24.5 °C, and nothing marked them as wrong. CRC-8 detects every single-bit error, so the fix is a few lines: [`upstream/0002-sht3x-check-crc.patch`](upstream/0002-sht3x-check-crc.patch). The patched program is built as `temp-humidity-sht3x-crc`. Under the same seeded fault it discards every damaged reading, and the campaign grades it "detected" instead of "silent corruption".

**D. `light-sensor-bh1750` and `pcf8591-10kpot` exit on their first failed read.** The BH1750 sample's `main()` returns `-1` the first time `smbus_read_block()` fails. The PCF8591 sample returns `EXIT_FAILURE` without printing anything. On a real board, one NACK ends the program, whether it comes from a loose jumper wire or from a driver restart. The SHT3x sample, by contrast, prints an error and tries again on the next cycle. For a tutorial this may be a deliberate simplification. For code copied into a product, it is the difference between a glitch and an outage.

**E. `mcp3008-joystick` cannot tell a missing chip from a reading.** SPI has no acknowledge. With the MCP3008 unplugged, or with a loose MISO wire, the line floats high and the sample prints `Joystick X: 1023, Y: 1023` as a real stick position. Yet the chip does give a sign of life. Just before the 10-bit result, it drives a *null bit* low (datasheet figure 6-1), and a floating line reads that bit as 1. Checking one bit turns "silent corruption" into "detected": [`upstream/0003-mcp3008-check-null-bit.patch`](upstream/0003-mcp3008-check-null-bit.patch), built as `mcp3008-joystick-checked`.

**F. `ultrasonic` hangs forever after one lost echo.** The sample sends a trigger, then blocks in `MsgReceivePulse()` until the echo edges arrive, with no timeout. When the sensor is unplugged, no echo comes. The program then waits forever, and it does not resume when the sensor is plugged back in, because only the echo handler sends the next trigger. On QNX the standard remedy is a kernel timeout on the blocking call: `TimerTimeout()` with `_NTO_TIMEOUT_RECEIVE`, then send the trigger again. GhostBoard's rover example (`examples/rover`) handles a missing echo this way: it stops the motors, keeps trying, and drives on when the echo returns. Noise on the echo line (the `glitch` fault) has a second effect. The program prints false distances, such as `3.30 cm` for a true 120 cm, and it showed no correct distance in the 6 s after the noise stopped.

## Confirmed on QNX 8.0: a short tap latches the electromagnet on

**G. `eletromagnet-relay` can leave a 12 V electromagnet energized after the button is released.** The sample's README says the magnet is energized while the button is pressed and turns off when it is released. The code instead toggles the relay on every button edge, and ignores edges that come within 100 ms of the last accepted one, as debounce. A tap shorter than 100 ms is therefore seen as a press without a release. The magnet switches on and stays on until the next press. Reproduced under GhostBoard with a 40 ms tap (`eletromagnet-relay` in [conformance.md](conformance.md)).

The fix ([`upstream/0004-relay-follow-button.patch`](upstream/0004-relay-follow-button.patch), built as `eletromagnet-relay-fixed`) reads the button level after each edge and sets the relay to match. It is then correct after contact bounce too, because the last edge always reads the final level. With the fix, the magnet is off after 400, 40 and 15 ms presses (`relay-fixed`). For a sample that switches a load able to hold steel, "off when released" is the safe behaviour.

The findings below come from the models and still need checking on real hardware.

## 1. `imu-icm20948`: printed values look twice too large

The sample writes `0x01` to `ACCEL_CONFIG` and `GYRO_CONFIG_1`. Per the ICM-20948 datasheet, bits 2:1 select the full scale, so `0x01` selects ±2 g (16384 LSB/g) and ±250 dps (131 LSB/dps). The sample divides by 8192 and 65.5, the constants for ±4 g and ±500 dps.

With the model following the datasheet, a true 10 dps prints as about 20 dps. Confidence: medium. The register layout is from memory of the datasheet and should be re-read.

## 2. `rotary-encoder`: counting relies on contact bounce

The sample updates `last_clk_state` only on falling-edge events. With clean quadrature signals, repeated counter-clockwise steps stop being counted after the first. With one bounce when a contact opens (as real mechanical encoders produce), it counts correctly. The model includes that bounce by default (`bounce=1`); `bounce=0` shows the effect.

## 3. `lcd-1602`: each write glitches the port to zero

`smbus_write_byte_data(bus, addr, 0, bits)` sends two bytes to the PCF8574, so the port briefly becomes `0x00` before every value. E and the data lines then fall together. A real HD44780 still latches the old data because of its hold time; the model does the same.

## 4. `servo`: angle resolution is 1.76 degrees

The duty cycle is rounded to 1/1024 of a 20 ms period, so requested 10-degree steps land on 10, 18, 29, 39 degrees.
