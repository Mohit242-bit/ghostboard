#!/usr/bin/env python3
"""GhostBoard's own I2C and SPI drivers against QNX's Raspberry Pi 4 drivers.

GhostBoard runs QNX's samples through drivers of its own (i2c-ghost,
spi-ghost), which hand each transfer to GhostBoard's parts in one message.
QNX's own Pi 4 drivers (i2c-bcm2711, spi-bcm2711) move the same transfers
register by register through GhostBoard's models of the Pi's controllers
(src/bsp/bsc.c, src/bsp/spi.c). If GhostBoard's drivers stand in faithfully
for a Pi's, a sample puts the same bytes on the wire through either one.

For every official sample that talks I2C or SPI, this script starts the
sample's board twice, with the same parts in the same state: once with
GhostBoard's driver and once with QNX's. It lets the sample run, stops it
with SIGKILL, takes every transfer the parts saw from GhostBoard's bus log,
and compares the two runs transfer by transfer, up to the shorter run. A
transfer too long to show in the log is compared by its length and the
checksum GhostBoard logs of all its bytes. Three samples draw their bytes
from the clock or from random numbers (CLOCK below): those are compared by
device and size. The clock rate is left out of the comparison: it is not the
same on purpose (GhostBoard's driver does not model one, and QNX's SPI driver
gets it wrong between devices, defect Q, see docs/bsp.md).

Usage:
    make bsp && tools/ghost up && tools/ghost deploy
    tests/bsp/diff.py [--seconds 3] [--markdown build/bsp-diff.md] [sample ...]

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

# sample program, board, arguments, bus
SAMPLES = [
    ("light-sensor-bh1750", "light-sensor-bh1750", "", "i2c"),
    ("temp-humidity-sht3x", "temp-humidity-sht3x", "", "i2c"),
    ("pcf8591-10kpot", "pcf8591", "", "i2c"),
    ("pcf8591-led-control", "pcf8591", "", "i2c"),
    ("pcf8591-ggboard", "pcf8591", "", "i2c"),
    ("lcd-1602", "lcd-1602", "", "i2c"),
    ("sn3218a-rgb-led", "sn3218a-rgb-led", "", "i2c"),
    ("imu-bno055", "imu-bno055", "", "i2c"),
    ("imu-icm20948", "imu-icm20948", "", "i2c"),
    ("pca9685-servo-controller", "pca9685-servo-controller", "-f 50 0 0 305", "i2c"),
    ("adafruit-dc-motor-test", "adafruit-dc-motor", "", "i2c"),
    ("adafruit-stepper-test", "adafruit-stepper", "", "i2c"),
    ("led-max7219-matrix", "led-max7219-matrix", "", "spi"),
    ("mcp3008-joystick", "mcp3008-joystick", "", "spi"),
    ("joystick-matrix-game", "joystick-matrix-game", "", "spi"),
    ("ws281x-rainbow", "ws281x-rainbow", "", "spi"),
    ("fastled-rgb-set", "fastled", "", "spi"),
    ("fastled-color-temp", "fastled", "", "spi"),
    ("fastled-demo-reel", "fastled", "", "spi"),
]


def ghost(*args, env=None, timeout=120):
    r = subprocess.run([GHOST] + list(args), env=dict(os.environ, **(env or {})),
                       capture_output=True, text=True, timeout=timeout)
    if r.returncode != 0:
        raise RuntimeError("ghost %s failed: %s" % (" ".join(args), (r.stderr or r.stdout).strip()))
    return r.stdout


def bus_log(after):
    rows = json.loads(ghost("log", str(after)) or "[]")
    return rows if isinstance(rows, list) else rows.get("lines", [])


WIRE = re.compile(r"^(i2c\d+ 0x[0-9a-f]{2}|spi\d+\.\d+) ")


def normalise(text):
    """A bus-log line without what depends on the clock rate: the rate, and the note that it is over
    the part's rating. A transfer too long to show is named by its length and the checksum of every
    byte sent and received, which GhostBoard logs for it."""
    text = re.sub(r" at [0-9.]+ [kM]?Hz", "", text)
    text = re.sub(r" - faster than the part is rated for \([^)]*\)", "", text)
    m = re.match(r"^(.*?, \d+ bytes, sum [0-9a-f]{8}):", text)
    return m.group(1) if m else text


def capture(sample, board, args, bus, driver, seconds):
    """Every transfer the parts saw while the sample ran.

    GhostBoard's bus log keeps the last 4,096 entries, so it is read while the
    sample runs, often enough that none is lost (a gap fails the run)."""
    env = {"GHOST_I2C": driver} if bus == "i2c" else {"GHOST_SPI": driver}
    ghost("start", board, env=env)
    seq = max([r["seq"] for r in bus_log(0)] or [0])
    ghost("sh", "mkdir -p /data/ghostboard/run && cd /data/ghostboard/run && "
          "(/data/ghostboard/samples/%s %s >out.txt 2>&1 </dev/null & echo $! >pid)" % (sample, args), env=env)
    rows, end = [], time.time() + float(seconds)
    while True:
        new = bus_log(seq)
        if new:
            if new[0]["seq"] != seq + 1 and seq:
                raise RuntimeError("%s: the bus log moved on before it was read (%d -> %d)"
                                   % (sample, seq, new[0]["seq"]))
            rows += new
            seq = new[-1]["seq"]
        if time.time() >= end:
            break
        time.sleep(0.1)
    # SIGKILL: a sample that catches SIGTERM (the rainbow does) would blank its strip on the way
    # out, at a different frame in each run.
    out = ghost("sh", "cd /data/ghostboard/run && kill -9 $(cat pid) 2>/dev/null; sleep 0.3; cat out.txt", env=env)
    rows += bus_log(seq)
    wire = [normalise(r["text"]) for r in rows if WIRE.match(r["text"])]
    return wire, out


# Samples whose bytes come from the clock or from random numbers: the two runs cannot be compared
# byte for byte, only by device and size.
CLOCK = {
    "joystick-matrix-game": "puts its target at random, seeded with the time (`srand(time(NULL))`)",
    "fastled-color-temp": "picks its colour from the clock (`millis() / 1000`)",
    "fastled-demo-reel": "draws random glitter, timed by the clock",
}


def shape(line):
    """A transfer's device and size, without its bytes."""
    line = re.sub(r", sum [0-9a-f]{8}", "", line)
    return re.sub(r"\[([0-9A-F ]*)\]", lambda m: "%d bytes" % len(m.group(1).split()), line)


def compare(a, b):
    """(transfers compared, index of the first difference or None)."""
    n = min(len(a), len(b))
    for i in range(n):
        if a[i] != b[i]:
            return n, i
    return n, None


def main():
    args = sys.argv[1:]
    markdown, seconds = None, "3"
    if "--markdown" in args:
        i = args.index("--markdown")
        markdown = args[i + 1]
        del args[i:i + 2]
    if "--seconds" in args:
        i = args.index("--seconds")
        seconds = args[i + 1]
        del args[i:i + 2]
    todo = [s for s in SAMPLES if not args or s[0] in args]
    rows = []
    try:
        for sample, board, sargs, bus in todo:
            sys.stdout.write("%-26s " % sample)
            sys.stdout.flush()
            ours, _ = capture(sample, board, sargs, bus, "ghost", seconds)
            qnx, _ = capture(sample, board, sargs, bus, "bsp", seconds)
            n, first = compare(ours, qnx)
            clock = sample in CLOCK
            if clock:
                ns, sfirst = compare([shape(x) for x in ours], [shape(x) for x in qnx])
                ok = ns > 0 and sfirst is None
            else:
                ok = n > 0 and first is None
            rows.append({"sample": sample, "bus": bus, "ours": len(ours), "qnx": len(qnx), "compared": n,
                         "first_difference": first, "ok": ok, "clock": CLOCK.get(sample, ""),
                         "ours_line": ours[first] if first is not None else (ours[0] if ours else ""),
                         "qnx_line": qnx[first] if first is not None else (qnx[0] if qnx else "")})
            verdict = ("SAME" if first is None else "SHAPE" if clock and ok else "DIFF") if n else "NONE"
            print("%-5s %d transfers compared (%d ours, %d QNX's)%s"
                  % (verdict, n, len(ours), len(qnx),
                     "" if first is None else "\n    at %d: ours %s\n          QNX's %s"
                     % (first, ours[first], qnx[first])))
    finally:
        ghost("stop")
    exact = [r for r in rows if not r["clock"]]
    clock = [r for r in rows if r["clock"]]
    print("\n%d of %d samples put byte-for-byte the same transfers on the wire through both drivers; "
          "%d of %d samples that draw from the clock or random numbers, the same devices and sizes "
          "(%d transfers compared)."
          % (sum(r["ok"] for r in exact), len(exact), sum(r["ok"] for r in clock), len(clock),
             sum(r["compared"] for r in rows)))
    with open(os.path.join(ROOT, "build", "bsp-diff.json") if os.path.isdir(os.path.join(ROOT, "build"))
              else os.devnull, "w") as f:
        json.dump(rows, f, indent=1)
    if markdown:
        write_markdown(markdown, rows, seconds)
    return 0 if all(r["ok"] for r in rows) else 1


PLANTED = "\n## Bugs planted in GhostBoard's drivers\n"


def write_markdown(path, rows, seconds):
    exact = [r for r in rows if not r["clock"]]
    clock = [r for r in rows if r["clock"]]
    # tests/bsp/plant.py writes the last section of the same page: keep it.
    kept = ""
    if os.path.exists(path):
        old = open(path).read()
        kept = old[old.index(PLANTED):] if PLANTED in old else ""
    with open(path, "w") as f:
        f.write("# GhostBoard's drivers against QNX's Pi 4 drivers, on the wire\n\n")
        # The page's own licence. REUSE-IgnoreStart
        f.write("<!-- SPDX-FileCopyrightText: 2026 Mohit Rawat -->\n")
        f.write("<!-- SPDX-License-Identifier: Apache-2.0 -->\n\n")
        # REUSE-IgnoreEnd
        f.write("Written by [`tests/bsp/diff.py`](../tests/bsp/diff.py). GhostBoard's own drivers (`i2c-ghost`, "
                "`spi-ghost`) hand each transfer to the parts in one message. QNX's own Raspberry Pi 4 drivers "
                "(`i2c-bcm2711`, `spi-bcm2711`, built unchanged from QNX's source) move it register by register "
                "through GhostBoard's models of the Pi's I2C and SPI controllers. If GhostBoard's drivers stand in "
                "faithfully for the Pi's, a sample puts the same bytes on the wire through either one.\n\n"
                "Each official QNX sample that talks I2C or SPI ran twice on the same board, for %s seconds each "
                "time, once through each driver, and was then stopped with `SIGKILL`. Every transfer the parts "
                "saw was taken from GhostBoard's bus log and the two runs were compared transfer by transfer, up "
                "to the shorter run. A transfer too long to show in the log is compared by its length and a "
                "checksum of every byte sent and received. The clock rate is left out: GhostBoard's driver does "
                "not model one, and QNX's SPI driver sets the wrong one between devices ([defect Q](bsp.md)).\n\n"
                % seconds)
        f.write("**%d of %d samples put byte-for-byte the same transfers on the wire through both drivers.** "
                "The other %d draw from the clock or from random numbers, so their bytes differ from run to run "
                "whichever driver carries them; %d of %d put the same transfers on the wire in device and size. "
                "{:,} transfers compared in all.\n\n".replace("{:,}", "{:,}".format(sum(r["compared"] for r in rows)))
                % (sum(r["ok"] for r in exact), len(exact), len(clock), sum(r["ok"] for r in clock), len(clock)))
        f.write("| Sample | Bus | Transfers compared | Result | First transfer |\n|---|---|---|---|---|\n")
        for r in exact + clock:
            if r["clock"]:
                k = r["first_difference"] if r["first_difference"] is not None else r["compared"]
                result = (("same devices and sizes; the same bytes for the first %d, then the sample %s" % (k, r["clock"])
                           if k else "same devices and sizes; from the first transfer, the sample %s" % r["clock"])
                          if r["ok"] else "differs in device or size")
                line = "`%s`" % (r["ours_line"] if r["first_difference"] is None else
                                  (r["ours_line"] + "`, QNX's `" + r["qnx_line"]))
                if r["first_difference"] is not None:
                    line = "at transfer %d, ours %s" % (r["first_difference"] + 1, line)
            else:
                result = "same, byte for byte" if r["ok"] else "differs at transfer %d" % (r["first_difference"] + 1)
                line = ("`%s`" % r["ours_line"]) if r["ok"] else "ours `%s`, QNX's `%s`" % (r["ours_line"], r["qnx_line"])
            f.write("| `%s` | %s | %d | %s | %s |\n" % (r["sample"], r["bus"].upper(), r["compared"], result, line))
        f.write(kept)


if __name__ == "__main__":
    sys.exit(main())
