# Findings

Things the simulation showed about QNX's official samples.

## Confirmed on QNX 8.0: the I2C and SPI client libraries cannot recover from a driver restart

Both are in `common/rpi_i2c/rpi_i2c.c` and `common/rpi_spi/rpi_spi.c`, the client libraries every I2C and SPI sample links. A fix is in [`upstream/0001-rpi-i2c-spi-unlock-on-error.patch`](upstream/0001-rpi-i2c-spi-unlock-on-error.patch), sent to QNX as [pull request #3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3).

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

## Found before release: QNX's PCA9685 and motor HAT samples

Three samples were still in development when we tested them: a PCA9685 servo controller ([pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1), at `bec0353`) and a library for the Adafruit DC & Stepper Motor HAT with a DC motor program and a stepper program (the `adafruit-motorkit` branch, at `3d53756`). QNX merged both on Dec 10, 2026 ([#1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1), [#10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)). GhostBoard models the PCA9685 register by register from NXP's datasheet (Rev. 4), and the HAT's two TB6612 H-bridges with a DC motor, a 200-step stepper and hobby servos ([`src/parts/pca9685.c`](../src/parts/pca9685.c)). All three programs run unmodified on QNX 8.0 and do what their READMEs say ([conformance.md](conformance.md)). Running them, and two small probes of their library ([`tests/target/motor_throttle.c`](../tests/target/motor_throttle.c), [`tests/target/stepper_steps.c`](../tests/target/stepper_steps.c)), showed seven defects. The fixes are [`upstream/0005`](upstream/0005-pca9685-follow-up.patch) (PCA9685, [pull request #11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11)) and [`upstream/0006`](upstream/0006-motor-kit-backward-steps.patch) (backward steps, [pull request #12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12)); `pca9685-findings` and `motor-kit-findings` in [conformance.md](conformance.md) run each case with and without them. The patches as first sent, against the code before the merge, are in [`upstream/in-development/`](upstream/in-development).

**H. Without `-f`, `set_pwm()` does not set the channel.** `set_pwm()` writes a channel's four registers (ON_L, ON_H, OFF_L, OFF_H) in one 4-byte transfer, which relies on the chip's register auto-increment (MODE1 bit 5). The chip powers up with auto-increment off, `init()` keeps it off (it writes MODE1 = 0x01), and only `set_frequency()` turns it on. Run the program without `-f`, and all four bytes land in LEDn_ON_L. On a freshly powered chip the output stays off. After an earlier run has left values in the channel's other registers, the output follows those: 99.98 % duty in our run, a pin stuck almost fully on.

**I. `-a 0x41` selects I2C address 0.** The help text gives the address in hex ("default 0x40"), but `-a` and `-b` are parsed with `atoi()`, which reads `0x41` as 0. Address 0 is the I2C general call address. The PCA9685 refuses the first write there and `init()` fails with "Input/output error". `strtol(optarg, NULL, 0)` reads both `0x41` and `65`.

**J. `-f` below 24 Hz runs much faster, and reports success.** `set_frequency()` stores the prescaler in a `uint8_t`. The slowest rate the PCA9685 supports is about 24 Hz (PRE_SCALE 255). For `-f 20`, the value 304 wraps to 48, and the chip runs at 124.6 Hz. `-f 0` divides by zero.

**K. The soft reset resets nothing.** `soft_reset()` writes 0x00 to register 0x06 at the PCA9685's address, and register 0x06 is LED0_ON_L. The chip's software reset is the SWRST general call: the byte 0x06 sent to address 0x00 (datasheet section 7.6). Making the reset real needs a second change, which the patch includes. `set_frequency()` writes back the MODE1 value it read, so after a real reset (MODE1 = 0x11, asleep) it would leave the oscillator off.

**L. Every channel ends with equal ON and OFF counts.** `init()` and `destroy()` call `set_pwm_all(0, 0)`. The datasheet (section 7.3.4) says the ON and OFF counts must never be programmed with the same value. The defined way to turn a channel off is the full-OFF bit (LEDn_OFF_H bit 4, an off value of 4096), which is also how the chip powers up.

**M. Reverse throttle is inverted.** In `motor_kit_dc_throttle()`, `0xFFFF * (throttle / 100.0)` is negative for a reverse throttle, and passing it on as a `uint16_t` duty cycle wraps it. -10 becomes 58983 (90 %), -75 becomes 16385 (25 %), and -100 becomes 1, which the next function treats as "fully off". On the virtual HAT, with the library as it was on the branch, throttles 100, -100, -75 and -10 drove the motor at 100 %, 0 % (coasting), -25 % and -90 %. Adafruit's Python original uses `abs(value)`; the C port lost it. QNX's own DC sample asks for -75 % rising to -60 %, and the motor runs backwards at 25 % to 40 %, the same speeds as its forward run, so on a bench it looks right. On a robot, "back up slowly" becomes "back up at 90 %", and "full reverse" does not move it. The fix is `abs()`.

**N. Steps backwards past the start use the wrong coils.** `update_coils()` picks the coil pair from `current_microstep / microsteps`. Adafruit's Python has `//`, which rounds down; C's `/` rounds toward zero. The two differ for every negative position that is not a whole step. So stepping backwards from the start in DOUBLE, INTERLEAVE or MICROSTEP style energizes the coils of the mirror-image position. On the virtual stepper, 8 interleaved half steps backwards lurched forwards 4 times, and once flipped the field by half a turn, where a real motor stalls or skips. 4 DOUBLE steps backwards stepped forwards first, then ended a full step short (-2.5 steps instead of -3.5). QNX's own stepper program is not affected, because it steps forwards first and never goes below its start position. The fix rounds down explicitly.

**What happened at QNX.** We first sent H to L as a [review of pull request #1](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/1#issuecomment-7595024214), and M and N as [issue #9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9). The PCA9685 sample's author answered the review (*"Thanks for the review"*) and asked for the fixes as a separate pull request: that is [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11). The motor library merged later that day ([#10](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/10)) contains `abs(throttle)`, the change issue #9 proposed for M; the branch we tested did not. The pull request does not mention the issue, so we do not claim it as ours, only that M is fixed. N is still in the merged code; [#12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12) fixes it.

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
