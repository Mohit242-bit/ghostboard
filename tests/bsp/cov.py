#!/usr/bin/env python3
"""How much of QNX's own Raspberry Pi 4 I2C and SPI drivers GhostBoard's tests run.

`make bsp-cov` builds i2c-bcm2711 and spi-bcm2711 from QNX's source,
unchanged, with gcov's line counters (src/bsp/cov.c writes them when the
driver is stopped). This script puts those builds in place of the normal
ones on the target, then:

1. runs every official QNX sample that uses I2C or SPI through them, on a
   healthy board, and reads the counters;
2. adds GhostBoard's fault and edge-case checks from tests/bsp/run.py: an
   unplugged sensor, the driver's thread held just after it starts a
   transfer, a chip holding the clock past the controller's timeout (from the
   start and in the middle of a run), two SPI devices at two clock rates, a
   transfer by DMA and one longer than the FIFO; and reads the counters again;
3. puts the normal builds back, and reports, line by line, what ran and what
   never did.

Usage:
    make bsp bsp-cov && tools/ghost up && tools/ghost deploy
    tests/bsp/cov.py [--markdown docs/bsp-coverage.md]

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import run as B  # tests/bsp/run.py: ghost(), the sample lists, the fault and SPI checks

ROOT = B.ROOT
OUT = os.path.join(ROOT, "build", "x86_64")
COV = os.path.join(OUT, "cov")
TDIR = "/data/ghostboard"
DRIVERS = [("i2c-bcm2711", "i2c", "build/bsp/i2c/"), ("spi-bcm2711", "spi", "build/bsp/spi/")]
SSH = ["-i", os.path.join(ROOT, ".dev", "id_ed25519"), "-o", "StrictHostKeyChecking=no", "-o",
       "UserKnownHostsFile=/dev/null", "-o", "LogLevel=ERROR", "-o", "BatchMode=yes", "-P",
       os.environ.get("GHOST_SSH_PORT", "2222")]


def scp(*args):
    subprocess.run(["scp", "-O", "-q"] + SSH + list(args), check=True, timeout=120)


def stop():
    """Stops everything, and waits until both drivers have exited: a coverage
    build writes its counters as it exits, and its file is busy until then."""
    B.ghost("stop")
    names = " ".join("-e %s" % name for name, _, _ in DRIVERS)
    for _ in range(100):
        if B.ghost("sh", "pidin -F %%N | grep -c %s; true" % names).split()[0] == "0":
            return
        time.sleep(0.2)
    raise RuntimeError("the drivers did not exit")


def install(build_dir):
    """Stops everything, then copies the two drivers from build_dir to the target."""
    stop()
    scp(*[os.path.join(build_dir, name) for name, _, _ in DRIVERS], "root@127.0.0.1:%s/" % TDIR)


def collect(name):
    """Stops the drivers, which writes their counters, and copies them here with the .gcno files."""
    stop()
    snap = os.path.join(COV, name)
    shutil.rmtree(snap, ignore_errors=True)
    os.makedirs(snap)
    scp("root@127.0.0.1:%s/cov/*.gcda" % TDIR, snap + "/")
    for f in glob.glob(os.path.join(COV, "*.gcno")):
        shutil.copy(f, snap)
    return lines_run(snap)


def lines_run(snap):
    """{(file, line): times run} for every line of code in QNX's driver sources."""
    gcov = os.path.join(os.environ.get("QNX_HOST", ""), "usr", "bin", "ntox86_64-gcov")
    counts = {}
    for gcda in sorted(glob.glob(os.path.join(snap, "*.gcda"))):
        r = subprocess.run([gcov, "--json-format", "--stdout", gcda], cwd=ROOT, capture_output=True, text=True)
        for doc in r.stdout.splitlines():
            if not doc.startswith("{"):
                continue
            for f in json.loads(doc).get("files", []):
                if not any(f["file"].startswith(prefix) for _, _, prefix in DRIVERS):
                    continue
                for line in f["lines"]:
                    key = (f["file"], line["line_number"])
                    counts[key] = counts.get(key, 0) + line["count"]
    return counts


def conformance(tests):
    r = subprocess.run([sys.executable, B.CONFORMANCE] + tests, capture_output=True, text=True, timeout=1800)
    passed = len(re.findall(r"^\S+\s+PASS\s", r.stdout, re.M))
    print(r.stdout.rstrip())
    return passed


def source(path, n):
    try:
        with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
            return f.read().splitlines()[n - 1].strip()
    except (OSError, IndexError):
        return ""


def main():
    args = sys.argv[1:]
    markdown = args[args.index("--markdown") + 1] if "--markdown" in args else None
    for name, _, _ in DRIVERS:
        if not os.path.exists(os.path.join(COV, name)):
            sys.exit("coverage builds missing: run `make bsp bsp-cov` first")
    os.environ["GHOST_I2C"] = "bsp"
    os.environ["GHOST_SPI"] = "bsp"

    install(COV)
    try:
        B.ghost("sh", "rm -rf %s/cov" % TDIR)
        print("1. QNX's samples, healthy board, through QNX's own Pi 4 drivers:")
        samples = [t for t in B.I2C_TESTS if t != "fault-unplug"] + B.SPI_TESTS
        n_ok = conformance(samples)
        healthy = collect("healthy")

        print("\n2. GhostBoard's fault and edge-case checks:")
        n_ok_unplug = conformance(["fault-unplug"])
        checks = []
        out, wire, tmo = B.fault_run("bsp", "preempt 2000")
        checks.append(("the driver's thread held 2 ms after it starts a transfer", "Failed to" in out and tmo >= 1))
        out, wire, tmo = B.fault_run("bsp", "clkt")
        checks.append(("the sensor holds the clock past the controller's timeout", not wire))
        out, after = B.stale_run("bsp")
        checks.append(("the same, in the middle of a run", "lux: 1234" in after))
        for arg, what in (("2", "two SPI devices at two clock rates"), ("dma", "a transfer by DMA"),
                          ("long", "100 bytes through the 64-byte FIFO")):
            out, lines = B.spi_probe("bsp", arg, "spi0.")
            checks.append((what, "done" in out or "channel 0: 512" in out))
        for what, ok in checks:
            print("%-60s %s" % (what, "ran" if ok else "DID NOT RUN AS EXPECTED"))
        everything = collect("all")
    finally:
        install(OUT)

    report = []
    summary = []
    for name, short, prefix in DRIVERS:
        keys = sorted(k for k in everything if k[0].startswith(prefix))
        total = len(keys)
        h = sum(1 for k in keys if healthy.get(k, 0) > 0)
        a = sum(1 for k in keys if everything.get(k, 0) > 0)
        only_faults = [k for k in keys if everything[k] > 0 and healthy.get(k, 0) == 0]
        never = [k for k in keys if everything[k] == 0]
        summary.append((name, total, h, a))
        print("\n%s: %d lines of code; the samples on a healthy board ran %d (%d %%); "
              "with the fault and edge-case checks, %d (%d %%)"
              % (name, total, h, round(100 * h / total), a, round(100 * a / total)))
        report.append((name, total, h, a, only_faults, never))

    if markdown:
        with open(markdown, "w") as f:
            f.write("# How much of QNX's Pi 4 drivers the tests run\n\n")
            f.write("Generated by `tests/bsp/cov.py` on %s. Do not edit by hand.\n\n" % time.strftime("%Y-%m-%d"))
            f.write("Drivers: `i2c-bcm2711` and `spi-bcm2711` from `github.com/qnx/bsp_raspberrypi-bcm2711-rpi4` at "
                    "`0e19394`, QNX's source unchanged, built at `-O2` as GhostBoard normally builds them, with gcov's "
                    "line counters added (`make bsp-cov`), on "
                    "GhostBoard's models of the BCM2711 I2C and SPI controllers. Target: QNX 8.0, QEMU x86_64. "
                    "A line is one line of QNX's source with code on it, as gcov counts them.\n\n")
            f.write("| Driver | Lines of code | Run by QNX's samples on a healthy board | "
                    "Run once GhostBoard's fault and edge-case checks are added |\n|---|---|---|---|\n")
            for name, total, h, a in summary:
                f.write("| `%s` | %d | %d (%d %%) | %d (%d %%) |\n"
                        % (name, total, h, round(100 * h / total), a, round(100 * a / total)))
            f.write("\nQNX's samples: %d of %d passed through the coverage builds. The unplugged sensor: %d of 1.\n"
                    % (n_ok, len(samples), n_ok_unplug))
            f.write("\nFault and edge-case checks:\n\n")
            for what, ok in checks:
                f.write("- %s: %s\n" % (what, "ran as in `tests/bsp/run.py`" if ok else "**did not run as expected**"))
            for name, total, h, a, only_faults, never in report:
                f.write("\n## `%s`\n\n### Lines only the faults and edge cases reach (%d)\n\n" % (name, len(only_faults)))
                f.write("| Line | Code |\n|---|---|\n")
                for path, n in only_faults:
                    f.write("| `%s:%d` | `%s` |\n" % (os.path.basename(path), n, source(path, n).replace("|", "\\|")))
                f.write("\n### Lines no test reaches (%d)\n\n| Line | Code |\n|---|---|\n" % len(never))
                for path, n in never:
                    f.write("| `%s:%d` | `%s` |\n" % (os.path.basename(path), n, source(path, n).replace("|", "\\|")))
        print("\nReport: %s" % markdown)
    return 0


if __name__ == "__main__":
    sys.exit(main())
