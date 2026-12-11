# Third-party material

GhostBoard is Apache-2.0. This file records everything it depends on or learned from, and under what terms.

## Downloaded at build time, not redistributed

| What | Source | Licence | Used for |
|---|---|---|---|
| QNX Raspberry-Pi-Hardware-Component-Samples (pinned commit 4d3db29, which includes the PCA9685 and motor HAT samples merged on Dec 10, 2026) | github.com/qnx/Raspberry-Pi-Hardware-Component-Samples | Apache-2.0 | The conformance suite: the sample programs and their client libraries |
| The same repository's `adafruit-motorkit` branch (`3d53756`), the motor library before it was merged | same | Apache-2.0 (BlackBerry); the library notes it is based on Adafruit's MIT-licensed CircuitPython code | Reproducing finding M as first reported (it is fixed in the merged library) |
| `sys/rpi_gpio.h` (inside the samples repo) | same | QNX licence notice (free for evaluation and non-commercial use) | The GPIO message protocol |
| QNX SDP 8.0 headers and libraries | QNX Everywhere | QNX non-commercial licence | Building the QNX binaries |

`tools/fetch-third-party.sh` downloads the samples. Nothing from the SDK or from `rpi_gpio.h` is committed here.

## Facts cross-checked, no code copied

| Source | Licence | What was checked |
|---|---|---|
| Zephyr `drivers/sensor` headers (tmp112, ina219, mpu6050) | Apache-2.0 | Register addresses and scale factors in `chips/*.chip` |
| Chip datasheets (Microchip, TI, InvenSense, Bosch, TDK, Maxim, Rohm, Sensirion, NXP, Hitachi) | Manufacturer terms | Register maps and behaviour in `src/parts/` and `chips/`; the PCA9685 model follows NXP's datasheet, Rev. 4 |
| Adafruit's Arduino and CircuitPython motor libraries for the DC & Stepper Motor HAT | MIT | Which PCA9685 channel drives which TB6612 input, in `src/parts/pca9685.c`; no code copied |

Register addresses and bit layouts are facts of the hardware; the models here are written independently.

## Deliberately not used

- Code from other QNX Global Hackathon entries. Entries must be original work, and copying a competitor's code would also copy their risk.
- GPL or AGPL code (for example Linux `i2c-stub` and `gpio-sim`, QEMU device models, Velxio). It cannot be combined with an Apache-2.0 project.
- Wokwi Elements (MIT) was considered for the bench visuals. Not adopted: the bench is a single dependency-free page served from the QNX target, and bundling the library would add about 2 MB.
