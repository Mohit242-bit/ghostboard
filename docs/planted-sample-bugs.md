# Bugs planted in QNX's samples

<!-- SPDX-FileCopyrightText: 2026 Mohit Rawat -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

Written by [`tests/conformance/plant.py`](../tests/conformance/plant.py). GhostBoard is meant to test hardware programs before there is hardware, so a program that is wrong has to fail its test. One bug at a time, of the kind a person writing such a sample makes, was planted in one of QNX's unmodified samples. The sample was built with it as `tools/build-samples.sh` builds it, put on the target in place of the real one, and its conformance check was run. The real sample went back afterwards.

**17 of 18 bugs in 17 of QNX's samples were caught.**

| The bug | Sample | The line, changed | What the check said |
|---|---|---|---|
| the LED is driven on the wrong pin | `led-blink` | `#define GPIO_PIN GPIO26` | LED never changed state: [False] |
| the button is read on the wrong pin | `led-button` | `#define BUTTON_GPIO_PIN GPIO21` | timed out waiting for: LED on while the button is held |
| the motion sensor is read on the wrong pin | `pir-sensor` | `#define GPIO_PIR_PIN       12` | timed out waiting for: output matching /Motion Detected!!!/ |
| two keypad columns are swapped | `keypad-numeric` | `#define COL_PINS  {12, 20, 16, 21}` | timed out waiting for: output matching /Key Pressed: 5/ |
| the encoder's two wires are swapped | `rotary-encoder` | `#define CLK_GPIO GPIO18  #define DT_GPIO GPIO17` | timed out waiting for: output matching /Rotated to 3/ |
| one segment of the display is on the wrong pin | `7-segment-display` | `#define SEG_G GPIO5` | expected to see 0,1,2,3 in order, saw '01' |
| the relay is driven on the wrong pin | `eletromagnet-relay` | `#define RELAY_GPIO_PIN GPIO27` | expected the sample's documented-against behaviour: magnet latched on after a 40 ms tap |
| the echo's round trip is not halved | `ultrasonic` | `*distance = pulse_duration_us * SPEED_OF_SOUND_CM_PER_US;` | set 50 cm, median of five readings was 103.02 cm |
| the speed of sound at 15 °C, not 20 °C: distances 0.9 % short | `ultrasonic` | `#define SPEED_OF_SOUND_CM_PER_US 0.0340` | not caught: at 50 and 120 cm the readings are 0.4 and 1.1 cm short, inside the check's 3 cm |
| the servo's 0-degree pulse width is left out | `servo` | `(angle * (MAX_ANGLE_180_PERCENT - MIN_ANGLE_0_PERCENT) / 180.0)` | servo barely moved: [4] |
| the datasheet's 1.2 lux factor is left out | `light-sensor-bh1750` | `return lux;` | timed out waiting for: output matching /lux: 300\b/ |
| the temperature formula of another Sensirion sensor (SHT2x) | `temp-humidity-sht3x` | `float temperature = -46.85f + 175.72f * (float)rawTemp / 65535.0f;` | got Temp: 22.94°C, Humidity: 45.00% |
| the ADC reads input 1, not input 0 | `pcf8591-10kpot` | `#define PCF8591_AIN0 0x41` | timed out waiting for: output matching /New 10K POT value: 200/ |
| the display's second line is at a 4-line display's address | `lcd-1602` | `#define LCD_LINE_2 0x90` | marquee text never fully visible: ['                '] |
| Euler angles are scaled as radians, not degrees | `imu-bno055` | `#define BNO055_EULER_DIVISOR    900.0` | timed out waiting for: output matching /Euler \(H,R,P\):\s+90\.00,\s+10\.00,\s+-5\.00 deg/ |
| the LED driver's update latch is at the wrong register | `sn3218a-rgb-led` | `#define REG_UPDATE         0x15` | timed out waiting for: test pattern |
| the ADC is asked for a differential reading, not single-ended | `mcp3008-joystick` | `write_buffer[1] = channel << 4;` | timed out waiting for: output matching /Joystick X:\s+512, Y:\s+512/ |
| the matrix's scan-limit register is at the wrong address | `led-max7219-matrix` | `#define CMD_SCANLIMIT  0x0D` | expected rows to light one after another, saw 1 lit frames |
