# Changelog

All notable changes to GhostBoard are in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [semantic versioning](https://semver.org/spec/v2.0.0.html). Letters such as **O** name the defects listed in the README's [All 17 defects](README.md#all-17-defects).

## [Unreleased]

### Added

- `make bsp-cov` and `tests/bsp/cov.py`: QNX's two Pi 4 drivers built with the SDK's gcov counters, and a line-by-line count of what the tests run in them, on a healthy board and with GhostBoard's faults ([`docs/bsp-coverage.md`](docs/bsp-coverage.md)).
- `tests/conformance/scenario.py --junit FILE` writes a JUnit report, one test case a scenario, so a CI system can show each hardware test and its failure.
- [`tests/bsp/diff.py`](tests/bsp/diff.py): each of QNX's 19 I2C and SPI samples runs once through GhostBoard's own drivers and once through QNX's Pi 4 drivers on the controller models, and every transfer on the wire is compared ([`docs/bsp-diff.md`](docs/bsp-diff.md)).
- [`tests/bsp/plant.py`](tests/bsp/plant.py): bugs a driver writer could make, planted one at a time in GhostBoard's drivers, to show the comparison would catch a driver that gets a transfer wrong: 6 of 7 caught.
- [`tests/conformance/plant.py`](tests/conformance/plant.py): 18 bugs a sample writer could make, planted one at a time in 17 of QNX's samples, each built and run on QNX against its conformance check: 17 caught ([`docs/planted-sample-bugs.md`](docs/planted-sample-bugs.md)).
- A conformance check of priority inheritance: the `i2c-ghost` thread that idles at priority 30 runs at 42 while it serves a sample started at priority 42.

### Changed

- The bus log keeps the last 4,096 transfers, not 256, and gives a transfer too long to show a checksum of all its bytes.
- The SPI clock fix (defect **Q**) is sent to QNX as [BSP pull request #3](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/3): 8 pull requests and 3 issues in all.
- The README is a quarter shorter. How GhostBoard works and QNX's own Pi 4 drivers come first, then what it found, and the sample defects' write-ups are shorter.

## [1.2.0] - 2026-12-15

### Added

- Diagrams, in light and dark, drawn by [`tools/diagrams.py`](tools/diagrams.py): how GhostBoard works, the 17 defects, the fault campaign, and defect **O** step by step.
- Clips from the film in the README.
- `CHANGELOG.md`, `SECURITY.md`, `CONTRIBUTING.md`, and forms for issues and pull requests. Private vulnerability reporting is on.
- Licensing in [REUSE](https://reuse.software) form: `LICENSES/`, `REUSE.toml`, and a copyright line in every source file's header.
- CI checks every file's licence with the REUSE tool, and checks that `tools/diagrams.py` draws the diagrams that are committed.
- The [codelab](docs/codelab/ghostboard-no-hardware.md) goes deeper, from 14 steps to 21. New steps: a look at the board's processes and paths, and QNX's own Pi 4 I2C driver with defects **O** and **P** on command. A quiz and its answers follow, then an exercise that catches defect **F** with a test and fixes it with `TimerTimeout()`, and a troubleshooting table. Three new diagrams.
- [`tools/check-codelab`](tools/check-codelab) checks a learner's work in the codelab, and says which step to go back to.

### Changed

- The README leads with QNX's own Raspberry Pi 4 drivers running on the register-level controller models, and with the 17 defects. It adds a dated timeline of what was sent to QNX.

## [1.1.0] - 2026-12-15

### Added

- `make realchips`: the part models replay 7 recordings of physical chips from the sigrok project, and match all 7.
- QNX's own Raspberry Pi 4 I2C driver, `i2c-bcm2711`, built unchanged from QNX's source, runs on a register-level model of the BCM2711's I2C controller (BSC1): `make bsp`, `GHOST_I2C=bsp`, and the controller faults `ghost bsc preempt` and `ghost bsc clkt`. It showed defects **O** and **P**. The fix, `src/bsp/fixes.patch`, is sent to QNX as [pull request #2](https://github.com/qnx/bsp_raspberrypi-bcm2711-rpi4/pull/2).
- QNX's own Raspberry Pi 4 SPI driver, `spi-bcm2711`, built unchanged, runs on a register-level model of the BCM2711's SPI controller (SPI0), with DMA channels behind QNX's `get_dmafuncs()` interface: `GHOST_SPI=bsp` and `ghost spi trace`. It showed defect **Q**, fixed by `src/bsp/spi-fixes.patch`.
- `tests/bsp/run.py`: 12 of 12 I2C and 7 of 7 SPI sample programs through QNX's drivers, then the controller faults and the clock checks.
- Recorded sessions of both drivers on the replay page.
- A section of the README for judges.

### Changed

- The film: a new cut, 2:48.
- The replay page marks injected faults, and the lines that caught them, like a test report.

### Fixed

- The BH1750 model ignored its measurement-time register. The recordings of physical chips showed it.

## [1.0.0] - 2026-12-12

The QNX Global Hackathon submission.

### Added

- `ghostd`, a QNX resource manager for `/dev/gpio/msg` that delivers pin edges as pulses, and the board core that holds the parts.
- `i2c-ghost` and `spi-ghost`, on QNX's DDK I2C and SPI frameworks. Each transfer goes to `ghostd` by `MsgSend()`.
- 25 part types modelled register by register from their datasheets, and a board file for every QNX sample.
- The conformance suite: 31 of 31 of QNX's official sample programs pass unmodified on QNX 8.0, each checked on what it printed and on what the parts did.
- Faults on demand: unplugged, nack, bitflip, stuck and glitch, all seeded, and a graded fault campaign over QNX's samples.
- Crash recovery under QNX's System Launch and Monitor (`ghost crash`), `ghost freeze` and `ghost thaw`, and `ghost why`, which follows `pidin`'s chain of blocked processes.
- `ghostd` locks root's abilities with `procmgr_ability()` and runs as an unprivileged user.
- Chip files for register-based I2C chips with no C code, checked against Zephyr's headers, and hardware tests as text files.
- The bench page, served from QNX, and phone mode: an Android phone as the sensors.
- The Rover, a virtual robot driven by a QNX control program.
- `ghost-mcp`, an MCP server through which a coding agent drives the bench.
- Recorded QNX sessions and a replay page that needs no QNX.
- The codelab, *Run QNX's Raspberry Pi hardware samples with no hardware*, sent to QNX as [pull request #121](https://github.com/qnx/codelabs/pull/121) to qnx/codelabs.
- The film.
- CI: host unit tests under AddressSanitizer and UBSan, the campaign's grading self-test, and 60 s of libFuzzer.
- Fixes for defects **A** to **N** in QNX's samples, as patches in `docs/upstream/`. To qnx/Raspberry-Pi-Hardware-Component-Samples: pull requests [#3](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/3), [#4](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/4), [#5](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/5), [#6](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/6), [#11](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/11) and [#12](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/pull/12), and issues [#7](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/7), [#8](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/8) and [#9](https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples/issues/9).

[Unreleased]: https://github.com/Mohit242-bit/ghostboard/compare/v1.2...HEAD
[1.2.0]: https://github.com/Mohit242-bit/ghostboard/compare/v1.1...v1.2
[1.1.0]: https://github.com/Mohit242-bit/ghostboard/compare/v1.0-submission...v1.1
[1.0.0]: https://github.com/Mohit242-bit/ghostboard/releases/tag/v1.0-submission
