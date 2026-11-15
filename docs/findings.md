# Findings

Things the simulation showed about QNX's official samples. Each one still needs checking on real hardware before it is reported upstream.

## 1. `imu-icm20948`: printed values look twice too large

The sample writes `0x01` to `ACCEL_CONFIG` and `GYRO_CONFIG_1`. Per the ICM-20948 datasheet, bits 2:1 select the full scale, so `0x01` selects ±2 g (16384 LSB/g) and ±250 dps (131 LSB/dps). The sample divides by 8192 and 65.5, the constants for ±4 g and ±500 dps.

With the model following the datasheet, a true 10 dps prints as about 20 dps. Confidence: medium. The register layout is from memory of the datasheet and should be re-read.

## 2. `rotary-encoder`: counting relies on contact bounce

The sample updates `last_clk_state` only on falling-edge events. With clean quadrature signals, repeated counter-clockwise steps stop being counted after the first. With one bounce when a contact opens (as real mechanical encoders produce), it counts correctly. The model includes that bounce by default (`bounce=1`); `bounce=0` shows the effect.

## 3. `lcd-1602`: each write glitches the port to zero

`smbus_write_byte_data(bus, addr, 0, bits)` sends two bytes to the PCF8574, so the port briefly becomes `0x00` before every value. E and the data lines then fall together. A real HD44780 still latches the old data because of its hold time; the model does the same.

## 4. `servo`: angle resolution is 1.76 degrees

The duty cycle is rounded to 1/1024 of a 20 ms period, so requested 10-degree steps land on 10, 18, 29, 39 degrees.
