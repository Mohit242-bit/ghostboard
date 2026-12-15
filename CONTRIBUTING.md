# Contributing to GhostBoard

Bug reports, new part models, chip files, hardware tests, fixes and improvements to the codelab are all welcome. For a security problem, see [SECURITY.md](SECURITY.md) instead of opening an issue.

## Before you start

- For anything bigger than a small fix, open an issue first, so that we agree on the approach before you write it.
- A defect in QNX's own samples or board support package belongs to QNX: report it there. GhostBoard keeps the fix as a patch, in [`docs/upstream/`](docs/upstream) for the samples and in [`src/bsp/`](src/bsp) for the Pi 4 drivers, and links the report from the README.
- GhostBoard does not store QNX's code: [`tools/fetch-third-party.sh`](tools/fetch-third-party.sh) and [`tools/fetch-bsp.sh`](tools/fetch-bsp.sh) fetch it at pinned commits. Do not commit `third_party/`, `build/`, `.dev/` or files from the QNX SDP.

## Build and test

You need a Linux x86_64 host with gcc, clang, Python 3 and QEMU. The QNX side also needs QNX SDP 8.0, which is free with QNX Everywhere. The [quick start](README.md#quick-start) sets it all up.

| You changed | Run | Needs QNX |
|---|---|---|
| any C | `make test`: 279 checks under AddressSanitizer and UBSan. `make && make ARCH=aarch64le`: no warnings under `-Werror` | the second |
| a part model | the above, then `make realchips` and `make fuzz` | no |
| `ghostd` or a driver | `tools/ghost up && tools/ghost deploy && tests/conformance/run.py` | yes |
| a conformance check | the row above, then `tests/conformance/plant.py`: the check must still fail the samples with bugs planted in them | yes |
| `src/bsp` | `make bsp && tools/ghost deploy && tests/bsp/run.py` | yes |
| `i2c-ghost`, `spi-ghost` or the bus log | the two rows above, then `tests/bsp/diff.py` to compare every transfer with QNX's Pi 4 drivers and `tests/bsp/plant.py` to check the comparison still catches planted bugs. With `--markdown`, each writes its part of `docs/bsp-diff.md` | yes |
| the fault engine or its grading | `python3 tests/chaos/campaign.py --self-test`, then `tests/chaos/campaign.py` on QNX | the second |
| a scenario | `tests/conformance/scenario.py scenarios/<name>.scn` | yes |
| `tools/diagrams.py` | `tools/diagrams.py`, then commit the SVGs it writes to `docs/media` | no |
| the codelab | `tools/render-codelab.py`, then commit `docs/codelab/` | no |

CI runs the host tests, the campaign's self-test, 60 s of fuzzing, the licence check and the diagram check on every push and pull request. When a change shows in the results, run `tests/conformance/run.py --markdown build/conformance.md` and copy the table into the README's *Every result*.

## Adding hardware

- **A register-based I2C chip, with no C code:** copy [`chips/mcp9808.chip`](chips/mcp9808.chip). Its comments explain the format: the registers, their reset values, and how a register follows an input such as a temperature. Put it on a board with `chip name=<name> addr=<address> def=<file>`.
- **A part model in C:** add it to [`src/parts/`](src/parts), register by register from the datasheet, and give the datasheet's section wherever the behaviour is not obvious. Add host tests to [`tests/host/test_parts.c`](tests/host/test_parts.c), and a board file to [`boards/`](boards) if a sample uses the part.
- **A hardware test as a text file:** see [`scenarios/`](scenarios).

If a recording of the physical chip exists, for example in the [sigrok project's collection](https://github.com/sigrokproject/sigrok-dumps), add it to `make realchips`. It is the best evidence that a model behaves like the part.

## Style

- C: `gnu11`, four-space indents, no warnings under `-Wall -Wextra -Werror`, for x86_64 and aarch64le.
- Python: the standard library only, except the film's tools in `tools/video`.
- Comments say why. For hardware behaviour, they say where the datasheet says so.
- Never publish timing or performance figures measured on QNX: QNX's licence restricts it, and QEMU is not real hardware.
- No code under the GPL or AGPL. Code from another project only if its licence allows it, with an entry in [`NOTICE`](NOTICE) and in [`REUSE.toml`](REUSE.toml).

## Licensing

GhostBoard is under the Apache License 2.0, and a contribution you send is under the same licence (section 5 of the licence).

Every file states its licence and copyright in the form of the [REUSE specification](https://reuse.software). Start a new source file like this:

<!-- REUSE-IgnoreStart -->
```c
/*
 * One or two sentences on what this file is for.
 *
 * SPDX-FileCopyrightText: 2026 Your Name
 * SPDX-License-Identifier: Apache-2.0
 */
```
<!-- REUSE-IgnoreEnd -->

A file that cannot hold a comment, such as an image or a JSON file, is covered by [`REUSE.toml`](REUSE.toml). If you have the REUSE tool, `reuse lint` checks every file; CI runs it too.

## Commits and pull requests

- One change per pull request, with the tests for it.
- The commit's first line says what the change does, for example "Run QNX's own Pi 4 SPI driver on a model of the BCM2711 SPI controller". The body says why.
- Add a line to [CHANGELOG.md](CHANGELOG.md) under *Unreleased*.
