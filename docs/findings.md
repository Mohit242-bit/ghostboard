# Findings

Things the simulation showed about QNX's official samples.

## Confirmed on QNX 8.0: the I2C and SPI client libraries cannot recover from a driver restart

Both are in `common/rpi_i2c/rpi_i2c.c` and `common/rpi_spi/rpi_spi.c`, the client libraries every I2C and SPI sample links. A fix is in [`upstream/0001-rpi-i2c-spi-unlock-on-error.patch`](upstream/0001-rpi-i2c-spi-unlock-on-error.patch). It has not been sent to QNX.

**A. Lock leak.** `open_smbus_fd()` locks `smbus_fd_mutex`, and when `open()` fails it returns without unlocking. `open()` fails whenever the driver is not running, for example while it restarts. From then on every other thread that uses I2C blocks forever. `tests/target/i2c_lock_repro.c` reproduces it on QNX 8.0: the second thread is still blocked after 2 s. With the patch it returns. The SPI library has the same code.

**B. Stale descriptor.** When the driver dies, the program's descriptor is dead and `close()` on it fails with `EBADF`. `close_smbus_fd()` then returns an error but keeps the descriptor, so the program can never open the bus again. Observed under GhostBoard: kill `i2c-ghost`, let SLM restart it, and an unpatched program prints `Bad file descriptor` forever. With the patch it recovers on the next read.

Neither shows up on a bench with a healthy driver. Both show up the first time a driver process is restarted, which is the recovery QNX's microkernel design exists to allow. They were found by killing GhostBoard's own driver processes, which is safe to do to virtual hardware.

The official samples in the conformance suite are built against the libraries exactly as QNX ships them. GhostBoard's own examples (`examples/`) are built against the patched copy.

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
