#!/usr/bin/env python3
"""Plant bugs in GhostBoard's own drivers: does the comparison with QNX's drivers catch them?

tests/bsp/diff.py finds that GhostBoard's I2C and SPI drivers put the same
bytes on the wire as QNX's own Raspberry Pi 4 drivers. That says something
only if a driver that got a transfer wrong would show. This script plants one
bug at a time in i2c-ghost or spi-ghost, of the kind a driver writer makes,
builds the driver with it, puts it on the target in place of the real one,
and compares three samples through it with the same samples through QNX's
driver. A bug is caught if any of the three samples puts different transfers
on the wire. A bug that changes only what reaches the program, and not the
wire, cannot show there: for that one the sample's own conformance check is
run as well. The real drivers go back on the target at the end.

Usage:
    make && make bsp && tools/ghost up && tools/ghost deploy
    tests/bsp/plant.py [--markdown build/bsp-plant.md]

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
spec = importlib.util.spec_from_file_location("bspdiff", os.path.join(HERE, "diff.py"))
diff = importlib.util.module_from_spec(spec)
spec.loader.exec_module(diff)

I2C = "src/i2c-ghost/i2c_ghost.c"
SPI = "src/spi-ghost/spi_ghost.c"
I2C_SAMPLES = ["light-sensor-bh1750", "temp-humidity-sht3x", "imu-bno055"]
SPI_SAMPLES = ["led-max7219-matrix", "mcp3008-joystick", "joystick-matrix-game"]

# what the bug does, the file, the line as it is, the line with the bug, the samples, a conformance test
BUGS = [
    ("a write loses its last byte", I2C,
     "dev->msg.hdr.tx_len = txlen;", "dev->msg.hdr.tx_len = txlen > 1 ? txlen - 1 : txlen;", I2C_SAMPLES, None),
    ("a read asks the chip for one byte fewer", I2C,
     "dev->msg.hdr.rx_len = rxlen;", "dev->msg.hdr.rx_len = rxlen > 1 ? rxlen - 1 : rxlen;", I2C_SAMPLES, None),
    ("a write-then-read leaves out its write", I2C,
     "return transfer(hdl, send_buf, send_len, recv_buf, recv_len);",
     "(void)send_buf; (void)send_len; return transfer(hdl, NULL, 0, recv_buf, recv_len);", I2C_SAMPLES, None),
    ("the address goes out in 8-bit form", I2C,
     "dev->addr = addr;", "dev->addr = addr << 1;", I2C_SAMPLES, None),
    ("every transfer goes to chip select 0", SPI,
     "dev->msg.hdr.target = spi_dev->devinfo.devno;", "dev->msg.hdr.target = 0;", SPI_SAMPLES, None),
    ("the last byte of each transfer is not copied", SPI,
     "memcpy(dev->msg.data, buf, tnbytes);", "memcpy(dev->msg.data, buf, tnbytes ? tnbytes - 1 : 0);",
     SPI_SAMPLES, None),
    ("the bytes read reach the program one place late", SPI,
     "if (rnbytes) memcpy(buf, dev->msg.data, rnbytes);",
     "if (rnbytes) { buf[0] = 0; memcpy(buf + 1, dev->msg.data, rnbytes - 1); }",
     SPI_SAMPLES, "mcp3008-joystick"),
]


# Why a bug that was not caught could not be.
NOT_REACHED = {
    "a write-then-read leaves out its write":
        "not caught: QNX's I2C framework sends a write-then-read to GhostBoard's driver as a "
        "`send()` and a `recv()`. `<hw/i2c.h>` describes `xfer()` for "
        "controllers that report `I2C_CAPS_FORCE_STOP`, which GhostBoard's driver does not, and the changed line did not run",
}


def build(tree, rel, old, new):
    """Build the driver in a copy of the repository, with one line changed. Returns the binary."""
    path = os.path.join(tree, rel)
    src = open(path).read()
    assert src.count(old) == 1, "%s: the line to change is not there once: %s" % (rel, old)
    with open(path, "w") as f:
        f.write(src.replace(old, new))
    target = "build/x86_64/" + ("i2c-ghost" if "i2c" in rel else "spi-ghost")
    try:
        r = subprocess.run(["bash", "-c", "source \"$QNX_ENV\" >/dev/null 2>&1; make -s %s" % target], cwd=tree,
                           capture_output=True, text=True,
                           env=dict(os.environ, QNX_ENV=os.path.expanduser("~/qnx800/qnxsdp-env.sh")))
        if r.returncode != 0:
            raise RuntimeError("the build with the bug failed: %s" % (r.stderr or r.stdout)[-400:])
    finally:
        with open(path, "w") as f:
            f.write(src)
    return os.path.join(tree, target)


def install(binary, name):
    """Put a driver on the target: copy it over build/x86_64/<name> and deploy."""
    dest = os.path.join(ROOT, "build", "x86_64", name)
    shutil.copy2(binary, dest)
    diff.ghost("deploy", timeout=300)


def main():
    args = sys.argv[1:]
    markdown = None
    if "--markdown" in args:
        i = args.index("--markdown")
        markdown = args[i + 1]
    samples = {s[0]: s for s in diff.SAMPLES}
    tree = tempfile.mkdtemp(prefix="ghostboard-plant-")
    saved = tempfile.mkdtemp(prefix="ghostboard-real-")
    for name in ("i2c-ghost", "spi-ghost"):
        shutil.copy2(os.path.join(ROOT, "build", "x86_64", name), saved)
    rows = []
    try:
        for d in ("src", "include"):
            shutil.copytree(os.path.join(ROOT, d), os.path.join(tree, d))
        shutil.copy2(os.path.join(ROOT, "Makefile"), tree)
        # QNX's driver does not change: run each sample through it once.
        qnx = {}
        for name in sorted(set(I2C_SAMPLES + SPI_SAMPLES)):
            sample, board, sargs, bus = samples[name]
            qnx[name], _ = diff.capture(sample, board, sargs, bus, "bsp", "3")
        for what, rel, old, new, names, conf in BUGS:
            sys.stdout.write("%-50s " % what)
            sys.stdout.flush()
            driver = "i2c-ghost" if "i2c" in rel else "spi-ghost"
            install(build(tree, rel, old, new), driver)
            seen = []
            for name in names:
                sample, board, sargs, bus = samples[name]
                ours, _ = diff.capture(sample, board, sargs, bus, "ghost", "3")
                if name in diff.CLOCK:
                    n, first = diff.compare([diff.shape(x) for x in ours], [diff.shape(x) for x in qnx[name]])
                else:
                    n, first = diff.compare(ours, qnx[name])
                if not n or first is not None:
                    seen.append("`%s`: %s" % (name, "no transfer at all" if not n else "ours `%s`, QNX's `%s`"
                                              % (ours[first], qnx[name][first])))
            how = ""
            if not seen and conf:
                r = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "conformance", "run.py"), conf],
                                   capture_output=True, text=True, timeout=300,
                                   env=dict(os.environ, GHOST_I2C="ghost", GHOST_SPI="ghost"))
                failed = [re.sub(r"^\S+\s+FAIL\s+[\d.]+s\s+", "", l.strip()) for l in r.stdout.splitlines()
                          if "FAIL" in l]
                if r.returncode != 0:
                    how = "the wire is the same; `%s`'s conformance check fails: %s" % (
                        conf, failed[0] if failed else "exit %d" % r.returncode)
            caught = bool(seen) or bool(how)
            rows.append({"bug": what, "file": rel, "old": old, "new": new, "caught": caught,
                         "how": seen[0] if seen else how, "samples": len(seen)})
            print("%s%s" % ("caught" if caught else "NOT caught",
                            ("  (%d of %d samples differ)" % (len(seen), len(names))) if seen else
                            ("  (by the conformance check)" if how else "")), flush=True)
    finally:
        for name in ("i2c-ghost", "spi-ghost"):
            shutil.copy2(os.path.join(saved, name), os.path.join(ROOT, "build", "x86_64", name))
        diff.ghost("deploy", timeout=300)
        diff.ghost("stop")
        shutil.rmtree(tree, ignore_errors=True)
        shutil.rmtree(saved, ignore_errors=True)
    caught = sum(r["caught"] for r in rows)
    print("\n%d of %d bugs planted in GhostBoard's drivers were caught." % (caught, len(rows)))
    with open(os.path.join(ROOT, "build", "bsp-plant.json"), "w") as f:
        json.dump({"caught": caught, "total": len(rows), "rows": rows,
                   "by_conformance": sum(1 for r in rows if r["caught"] and not r["samples"])}, f, indent=1)
    if markdown:
        write_markdown(markdown, rows)
    return 0 if caught == len(rows) else 1


class _Text(list):
    def write(self, text):
        self.append(text)


def write_markdown(path, rows):
    """The last section of the page tests/bsp/diff.py writes: it replaces that section if the page has one,
    and is added at the end otherwise."""
    f = _Text()
    if True:
        f.write("## Bugs planted in GhostBoard's drivers\n\n")
        f.write("Written by [`tests/bsp/plant.py`](../tests/bsp/plant.py). One bug at a time, of the kind a driver "
                "writer makes, was planted in GhostBoard's own I2C or SPI driver, built, put on the target, and "
                "three samples were compared through it with the same samples through QNX's Pi 4 driver. A bug "
                "that changes only what reaches the program, not the wire, was also run against that sample's "
                "conformance check. **%d of %d were caught.**\n\n" % (sum(r["caught"] for r in rows), len(rows)))
        f.write("| The bug | In | The line, changed | Caught by |\n|---|---|---|---|\n")
        for r in rows:
            f.write("| %s | [`%s`](../%s) | `%s` | %s |\n" % (r["bug"], os.path.basename(r["file"]), r["file"],
                                                          r["new"], r["how"] if r["caught"] else
                                                          NOT_REACHED.get(r["bug"], "not caught")))
    page = open(path).read() if os.path.exists(path) else ""
    heading = "## Bugs planted in GhostBoard's drivers\n"
    if heading in page:
        page = page[:page.index(heading)]
    page = (page.rstrip("\n") + "\n\n") if page.strip() else ""
    with open(path, "w") as out:
        out.write(page + "".join(f))


if __name__ == "__main__":
    sys.exit(main())
