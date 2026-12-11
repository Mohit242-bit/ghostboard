# Fault injection

Real hardware fails in a few typical ways: a connector works loose, noise
corrupts a bit, a sensor freezes, an input picks up interference. Testing what
a program does then normally means breaking real parts on a bench, and the
results are hard to repeat.

GhostBoard injects these faults into the virtual parts. The program under test
runs unmodified on QNX and cannot tell the fault from a real one: it sees the
same NACKs, the same damaged bytes and the same spurious edges. Faults are
seeded, so a run can be repeated exactly.

Functional-safety standards ask for this kind of test. ISO 26262, the
automotive one, lists fault injection among its software verification methods
and recommends it most strongly at the highest integrity levels (ASIL C and D).
GhostBoard does not make anything certifiable. It makes the test cheap enough
to run on every commit.

## The faults

| Fault | Real-world cause | What the program sees |
|---|---|---|
| `unplugged` | part missing, cable off | I2C: every transfer NACKs. SPI: reads are all `0xFF`. Pins float. |
| `nack` | loose wire, bad contact | Each I2C transfer fails with probability `fault_rate`. On SPI, the read is all `0xFF` instead, because SPI has no acknowledge. |
| `bitflip` | electrical noise, EMI | Each read has one random bit flipped with probability `fault_rate`. The transfer still succeeds. |
| `stuck` | frozen sensor, firmware lock-up | Reads keep returning what they returned when the fault was set, while the real value moves on. |
| `glitch` | interference on an input line | Short spurious pulses (1 to 10 ms) on the part's input pins. Pulses arrive about every 50 ms at rate 1, and less often at lower rates. |

The core applies the faults in `src/core/board.c`, so every part model supports
them, including chips described by `.chip` files. Every applied fault is
written to the bus log with its cause, for example
`read [62 A5 8A ...] - injected fault: bit 3 of byte 1 flipped`.

Two more faults act on GhostBoard's own driver processes rather than on a part:

| Fault | Real-world cause | What the program sees |
|---|---|---|
| `tools/ghost crash <process>` | a driver that crashes | its next call fails (`EBADF`); QNX's SLM restarts the driver within about a second |
| `tools/ghost freeze <process>` | a driver that hangs | its next call waits, `SEND` or `REPLY` blocked in `pidin`, until `tools/ghost thaw <process>` |

## Using them

From the host:

```bash
tools/ghost fault climate bitflip 0.3     # part, fault, rate
tools/ghost fault climate none
```

In a board file, so the part starts faulty:

```
sht3x name=climate addr=0x44 fault=bitflip fault_rate=0.3
```

On the bench, every part card has a fault menu. Faulty parts have a red outline.

Over HTTP: `/api/set?part=climate&key=fault&value=bitflip`. The keys are
`fault_rate` (0 to 1) and `fault_seed` (any positive number).

## Campaigns

`tests/chaos/campaign.py` runs every program in its list against every fault
that applies to it, and classifies what happened:

| Outcome | Meaning |
|---|---|
| tolerated | only correct values were shown |
| detected | the failure was reported, and no wrong value was shown |
| stale | the old value stayed on screen, and nothing was reported |
| silent corruption | a wrong value was shown as if it were valid |
| hang | the program stopped, and did not come back when the fault was cleared |
| exits | the program ended, by giving up or by crashing |

It then clears the fault and checks that the program recovers. The latest
results are in [robustness.md](robustness.md).

Expect *stale* under `stuck` almost everywhere. A sensor that keeps answering with a frozen value looks healthy, both to the program and in each single reading. Catching it takes knowledge from outside the reading: a value that never changes, a second sensor, or a status or counter register if the chip has one.

A *stale* or *silent corruption* result is not always the program's fault.
Some chips give the program nothing to check: the BH1750 sends no checksum. The
report shows where the risk is. Deciding whether a plausibility check, a
redundant sensor or a watchdog is needed is a design decision.
