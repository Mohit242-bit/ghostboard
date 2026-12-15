#!/usr/bin/env python3
"""QNX's own Raspberry Pi 4 I2C and SPI drivers, on GhostBoard.

i2c-bcm2711 and spi-bcm2711 are the I2C and SPI drivers in QNX's Raspberry
Pi 4 board support package. `make bsp` builds them from QNX's source,
unchanged, on GhostBoard's models of the Pi's I2C controller (src/bsp/bsc.c)
and SPI controller (src/bsp/spi.c). This script:

1. runs every official QNX sample that uses I2C through QNX's driver in place
   of i2c-ghost (tests/conformance/run.py with GHOST_I2C=bsp);
2. puts two faults in the Pi's I2C controller under QNX's light sensor
   sample, once with the driver as QNX publishes it and once with
   src/bsp/fixes.patch applied:
     preempt  the driver's thread is held for 2 ms just after it starts a
              transfer, as when a higher-priority thread is ready then;
     clkt     the sensor holds the clock past the controller's timeout,
              from the start, and in the middle of a run while the light
              changes;
3. runs every official QNX sample that uses SPI through QNX's SPI driver in
   place of spi-ghost (GHOST_SPI=bsp);
4. sets up two SPI devices on one bus at different clock rates, the rates
   QNX's MCP3008 and MAX7219 samples use (tests/target/spi_rates.c), and
   reads the clock each transfer really moved at from GhostBoard's bus log:
   with the driver as QNX publishes it and with src/bsp/spi-fixes.patch,
   for a transfer through the FIFO and for one by DMA;
5. records, register by register, one MCP3008 read through each driver.

Usage:
    make bsp && tools/ghost up && tools/ghost deploy
    tests/bsp/run.py [--markdown build/bsp.md]

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import re
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GHOST = os.path.join(ROOT, "tools", "ghost")
CONFORMANCE = os.path.join(ROOT, "tests", "conformance", "run.py")

# Every official sample program that talks I2C, and one GhostBoard check of
# the NACK path (an unplugged sensor).
I2C_TESTS = ["light-sensor-bh1750", "temp-humidity-sht3x", "pcf8591-10kpot", "pcf8591-led-control",
             "pcf8591-ggboard", "lcd-1602", "sn3218a-rgb-led", "imu-bno055", "imu-icm20948",
             "pca9685-servo-controller", "adafruit-dc-motor-test", "adafruit-stepper-test", "fault-unplug"]


# Every official sample program that talks SPI.
SPI_TESTS = ["led-max7219-matrix", "mcp3008-joystick", "joystick-matrix-game", "ws281x-rainbow",
             "fastled-rgb-set", "fastled-color-temp", "fastled-demo-reel"]


def ghost(*args, driver="bsp", spi=None, timeout=90):
    env = dict(os.environ, GHOST_I2C=driver)
    if spi:
        env["GHOST_SPI"] = spi
    r = subprocess.run([GHOST] + list(args), env=env, capture_output=True, text=True, timeout=timeout)
    if r.returncode != 0:
        raise RuntimeError("ghost %s failed: %s" % (" ".join(args), (r.stderr or r.stdout).strip()))
    return r.stdout


def bus_log(after):
    rows = json.loads(ghost("log", str(after)) or "[]")
    return rows if isinstance(rows, list) else rows.get("lines", [])


def timeouts():
    """'wait timeout' lines QNX's driver has written to the system log so far."""
    out = ghost("sh", "slog2info 2>/dev/null | grep -c 'wait timeout'; true")
    return int(out.split()[0]) if out.split() else 0


def fault_run(driver, fault):
    ghost("start", "light-sensor-bh1750", driver=driver)
    ghost("bsc", *fault.split())
    try:
        seq = max([r["seq"] for r in bus_log(0)] or [0])
        before = timeouts()
        out = ghost("run", "light-sensor-bh1750", "2", driver=driver)
        wire = [r["text"] for r in bus_log(seq) if r["text"].startswith("i2c1 0x23")]
        return out, wire, timeouts() - before
    finally:
        ghost("bsc", "none")


def stale_run(driver):
    """The sample is running at 300 lx when the clock fault starts; then the light moves to 1234 lx.

    Returns what the sample printed, and what it prints once the fault is gone
    (which shows the sensor really was at 1234 lx)."""
    ghost("start", "light-sensor-bh1750", driver=driver)
    ghost("sh", "rm -f /data/ghostboard/bsc.fault")
    try:
        out = ghost("sh", "cd /tmp && (/data/ghostboard/samples/light-sensor-bh1750 >/tmp/bsp-stale.out 2>&1 &); "
                    "sleep 1.5; echo clkt >/data/ghostboard/bsc.fault; sleep 0.5; "
                    "curl -fsS 'http://127.0.0.1:8080/api/set?part=light&key=lux&value=1234' >/dev/null; "
                    "sleep 2; slay -f light-sensor-bh1750 >/dev/null 2>&1; sleep 0.3; cat /tmp/bsp-stale.out",
                    driver=driver)
    finally:
        ghost("bsc", "none")
    after = ghost("run", "light-sensor-bh1750", "1", driver=driver)
    return out, after


def check_faults():
    rows = []

    out, wire, tmo = fault_run("bsp", "preempt 2000")
    ok = "Failed to" in out and wire and tmo >= 1
    rows.append(("preempt", "as published", ok,
                 "the sensor got `%s`, then the sample said `%s`; the driver logged %d `wait timeout`"
                 % (wire[0].split(": ", 1)[1] if wire else "nothing",
                    next((l for l in out.splitlines() if "Failed" in l), "?"), tmo)))

    out, wire, tmo = fault_run("bsp-fixed", "preempt 2000")
    lux = out.count("lux: 300")
    ok = lux >= 5 and "Failed" not in out
    rows.append(("preempt", "with fixes.patch", ok, "%d readings of `lux: 300`, no errors" % lux))

    out, wire, tmo = fault_run("bsp", "clkt")
    zeros = len(re.findall(r"^lux: 0$", out, re.M))
    ok = zeros >= 1 and "Failed" not in out and not wire
    rows.append(("clkt", "as published", ok,
                 "the sensor sent no data, and the sample printed `lux: 0` %d times with no error" % zeros))

    out, wire, tmo = fault_run("bsp-fixed", "clkt")
    ok = "Failed to" in out and not wire
    rows.append(("clkt", "with fixes.patch", ok,
                 "the sample was told: `%s`" % next((l for l in out.splitlines() if "Failed" in l), "?")))

    out, after = stale_run("bsp")
    lines = [l for l in out.splitlines() if l.strip()]
    ok = (len(lines) >= 10 and all(l == "lux: 300" for l in lines) and "lux: 1234" in after)
    rows.append(("clkt, mid-run", "as published", ok,
                 "the light went from 300 to 1234 lx; all %d readings said `lux: 300`, the last real reading, "
                 "with no error (with the fault gone: `%s`)" % (len(lines), (after.splitlines() or ["?"])[0])))

    out, after = stale_run("bsp-fixed")
    ok = "Failed to" in out and "lux: 1234" not in out and "lux: 1234" in after
    rows.append(("clkt, mid-run", "with fixes.patch", ok,
                 "the sample was told: `%s`" % next((l for l in out.splitlines() if "Failed" in l), "?")))
    return rows


def spi_lines(seq, prefix):
    return [r["text"] for r in bus_log(seq) if r["text"].startswith(prefix)]


def spi_probe(spi, arg, prefix):
    """Starts the two-device board afresh on the given SPI driver, runs the
    probe, and returns what it printed and the bus log lines for one device."""
    ghost("start", "joystick-matrix-game", spi=spi)
    seq = max([r["seq"] for r in bus_log(0)] or [0])
    out = ghost("sh", "/data/ghostboard/samples/spi-rates %s" % arg, spi=spi)
    return out, spi_lines(seq, prefix)


def moved_at(line):
    """'spi0.1 matrix at 10 MHz, 64 bytes, sum fa8141c5: tx [...]' -> '10 MHz, 64 bytes'."""
    return re.sub(r", sum [0-9a-f]{8}$", "", line.split(": ", 1)[0]).split(" at ", 1)[-1]


def check_spi():
    rows = []
    for spi, label in (("bsp", "as published"), ("bsp-fixed", "with spi-fixes.patch")):
        out, lines = spi_probe(spi, "2", "spi0.0 joystick")
        slow = all(" at 1 MHz:" in l and "faster" not in l for l in lines)
        fast = all(" at 10 MHz:" in l and "rated for (3.6 MHz)" in l for l in lines)
        ok = len(lines) == 2 and out.count("channel 0: 512") == 2 and (fast if spi == "bsp" else slow)
        note = ("the MCP3008 on CE0 is set up for 1 MHz and the MAX7219 on CE1 for 10 MHz; "
                "CE0's transfers moved at: `%s`" % (moved_at(lines[0]) if lines else "?"))
        if fast:
            note += " - faster than the MCP3008 is rated for (3.6 MHz at 5 V)"
        rows.append(("two rates, through the FIFO", label, ok, note))
    for spi, label in (("bsp", "as published"), ("bsp-fixed", "with spi-fixes.patch")):
        out, lines = spi_probe(spi, "dma", "spi0.1 matrix")
        rate = moved_at(lines[-1]) if lines else "?"
        want = "2 MHz, 64 bytes" if spi == "bsp" else "10 MHz, 64 bytes"
        ok = "by DMA: done" in out and rate == want
        rows.append(("two rates, by DMA", label, ok,
                     "CE1 is set up for 10 MHz with 32-bit words, then CE0 for 2 MHz; "
                     "CE1's 64-byte DMA transfer moved at: `%s`" % rate))
    out, lines = spi_probe("bsp", "long", "spi0.1 matrix")
    ok = "100 bytes to CE1: done" in out and any(" at 1 MHz, 100 bytes" in l for l in lines)
    rows.append(("100 bytes through the 64-byte FIFO", "as published", ok,
                 "the device got all of it, in one transfer: `%s`"
                 % (re.sub(r", sum [0-9a-f]{8}$", "", lines[-1].split(": ", 1)[0]) if lines else "?")))
    return rows


def register_trace(spi):
    """The probe sets up CE0 for 1 MHz and CE1 for 10 MHz, then reads the
    MCP3008 on CE0: every register access from the set-up to the end of that
    read, without the times."""
    ghost("start", "joystick-matrix-game", spi=spi)
    ghost("spi", "trace", spi=spi)
    try:
        ghost("sh", "/data/ghostboard/samples/spi-rates 1", spi=spi)
        log = ghost("sh", "cat /data/ghostboard/spi.log", spi=spi)
    finally:
        ghost("spi", "none", spi=spi)
    lines, seen = [], False
    for l in log.splitlines():
        m = re.match(r"spi\d+-trace\s+[\d.]+ us\s+(.*)", l)
        if not m:
            continue
        lines.append(m.group(1))
        seen = seen or m.group(1).startswith("TA set: chip select 0")
        if seen and m.group(1).startswith("TA cleared"):
            break
    return lines


def main():
    args = sys.argv[1:]
    markdown = None
    if "--markdown" in args:
        markdown = args[args.index("--markdown") + 1]

    print("QNX's samples through QNX's Raspberry Pi 4 I2C driver:")
    r = subprocess.run([sys.executable, CONFORMANCE] + I2C_TESTS, env=dict(os.environ, GHOST_I2C="bsp"),
                       capture_output=True, text=True, timeout=1800)
    print(r.stdout.rstrip())
    results = []
    for line in r.stdout.splitlines():
        m = re.match(r"(\S+)\s+(PASS|FAIL)\s+[\d.]+s\s+(.*)", line)
        if m:
            results.append((m.group(1), m.group(2) == "PASS", m.group(3)))
    official = [x for x in results if x[0] != "fault-unplug"]
    passed = sum(1 for x in official if x[1])

    print("\nFaults in the Pi's I2C controller, on QNX's light sensor sample:")
    faults = check_faults()
    for fault, driver, ok, note in faults:
        print("%-8s %-17s %s  %s" % (fault, driver, "PASS" if ok else "FAIL", note))

    print("\nQNX's samples through QNX's Raspberry Pi 4 SPI driver:")
    r = subprocess.run([sys.executable, CONFORMANCE] + SPI_TESTS, env=dict(os.environ, GHOST_SPI="bsp"),
                       capture_output=True, text=True, timeout=1800)
    print(r.stdout.rstrip())
    spi_results = []
    for line in r.stdout.splitlines():
        m = re.match(r"(\S+)\s+(PASS|FAIL)\s+[\d.]+s\s+(.*)", line)
        if m:
            spi_results.append((m.group(1), m.group(2) == "PASS", m.group(3)))
    spi_passed = sum(1 for x in spi_results if x[1])

    print("\nTwo SPI devices at two clock rates on one bus:")
    spi_checks = check_spi()
    for what, driver, ok, note in spi_checks:
        print("%-36s %-21s %s  %s" % (what, driver, "PASS" if ok else "FAIL", note))
    traces = [(spi, register_trace(spi)) for spi in ("bsp", "bsp-fixed")]
    ghost("stop")

    summary = ("%d of %d official I2C sample programs pass through QNX's own Raspberry Pi 4 I2C driver; "
               "%d of %d fault checks behave as expected" % (passed, len(official), sum(f[2] for f in faults), len(faults)))
    spi_summary = ("%d of %d official SPI sample programs pass through QNX's own Raspberry Pi 4 SPI driver; "
                   "%d of %d clock checks behave as expected" % (spi_passed, len(SPI_TESTS),
                                                                 sum(c[2] for c in spi_checks), len(spi_checks)))
    print("\n" + summary + ".\n" + spi_summary + ".")

    if markdown:
        with open(markdown, "w") as f:
            f.write("# QNX's Raspberry Pi 4 I2C and SPI drivers on GhostBoard\n\n")
            f.write("Generated by `tests/bsp/run.py` on %s. Do not edit by hand.\n\n" % time.strftime("%Y-%m-%d"))
            f.write("Drivers: `i2c-bcm2711` and `spi-bcm2711` from `github.com/qnx/bsp_raspberrypi-bcm2711-rpi4` at "
                    "`0e19394`, built from QNX's source unchanged (`make bsp`), on GhostBoard's models of the BCM2711 "
                    "I2C and SPI controllers (`src/bsp/bsc.c`, `src/bsp/spi.c`). Target: QNX 8.0, QEMU x86_64.\n\n")
            f.write("## I2C: `i2c-bcm2711`\n\n**%s.**\n\n" % summary)
            f.write("| Program | Result | What was checked |\n|---|---|---|\n")
            for name, ok, note in results:
                f.write("| `%s` | %s | %s |\n" % (name, "pass" if ok else "**FAIL**", note.replace("|", "\\|")))
            f.write("\n| Controller fault | Driver | As expected | What happened |\n|---|---|---|---|\n")
            for fault, driver, ok, note in faults:
                f.write("| `%s` | %s | %s | %s |\n" % (fault, driver, "yes" if ok else "**no**", note.replace("|", "\\|")))
            f.write("\n## SPI: `spi-bcm2711`\n\n**%s.**\n\n" % spi_summary)
            f.write("| Program | Result | What was checked |\n|---|---|---|\n")
            for name, ok, note in spi_results:
                f.write("| `%s` | %s | %s |\n" % (name, "pass" if ok else "**FAIL**", note.replace("|", "\\|")))
            f.write("\n| Check | Driver | As expected | What happened |\n|---|---|---|---|\n")
            for what, driver, ok, note in spi_checks:
                f.write("| %s | %s | %s | %s |\n" % (what, driver, "yes" if ok else "**no**", note.replace("|", "\\|")))
            for spi, lines in traces:
                f.write("\nOne MCP3008 read on CE0, set up for 1 MHz after CE1 was set up for 10 MHz, %s, "
                        "register by register (`ghost spi trace`):\n\n```\n%s\n```\n"
                        % ("as QNX publishes the driver" if spi == "bsp" else "with spi-fixes.patch", "\n".join(lines)))
    ok_i2c = passed == len(official) and all(x[1] for x in results) and all(f[2] for f in faults)
    ok_spi = spi_passed == len(SPI_TESTS) and all(c[2] for c in spi_checks)
    return 0 if ok_i2c and ok_spi else 1


if __name__ == "__main__":
    sys.exit(main())
