#!/usr/bin/env python3
"""Check GhostBoard's part models against recordings of physical chips.

The recordings are logic-analyzer captures of real sensors from the sigrok
project's collection (github.com/sigrokproject/sigrok-dumps, released into the
public domain by their authors). They are downloaded at a pinned commit and
checked against SHA-256 hashes; nothing from them is stored in this repository.

For each sensor recording:
  1. decode its I2C transfers (sr_i2c.py)
  2. replay every write against GhostBoard's model of the same part:
     the model must ACK or NACK exactly as the physical chip did
  3. for every read, give the model the value the chip reported, read the
     same number of bytes, and compare them byte for byte, checksums included
  4. compare with the conditions written in the recording's own notes

For each display recording (an Arduino driving an HD44780 in 4-bit mode):
  1. decode the nibbles the display latched (sr_hd44780.py)
  2. send the same nibbles to GhostBoard's lcd1602 model through its PCF8574
  3. compare the text the model shows with the text the notes say was shown

Usage: run.py <replay binary> [report.md]. Exit status 1 if anything differs.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import hashlib
import os
import subprocess
import sys
import time
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sr_hd44780  # noqa: E402
import sr_i2c  # noqa: E402

COMMIT = "0ad13477abc959d37fc9a5acbd23901c371c9c76"
BASE = "https://raw.githubusercontent.com/sigrokproject/sigrok-dumps/" + COMMIT + "/"
CACHE = "build/realchips"

CAPTURES = [
    {
        "title": "BH1750 light sensor, one-time H-resolution mode",
        "path": "i2c/rohm_bh1750/bh1750_hresolutionmode.sr",
        "sha256": "ff0a676d460693faa3371a09583038d0fb5400892e1486ae0d4d63a7ec7f7dd3",
        "part": "bh1750", "board": "bh1750 name=p addr=0x23",
        "notes": "measurement time register 69, 0.83 lx per count",
        "lx_per_count": 0.83,
    },
    {
        "title": "BH1750 light sensor, one-time H-resolution mode 2, measurement time 254",
        "path": "i2c/rohm_bh1750/bh1750_h2resolutionmode.sr",
        "sha256": "8e0e48ccfd08fc717a785c0d215f109d66fe1f023a4833c339ce0c373ee858ce",
        "part": "bh1750", "board": "bh1750 name=p addr=0x23",
        "notes": "measurement time register 254, 0.11 lx per count",
        "lx_per_count": 0.11,
    },
    {
        "title": "SHT31 temperature and humidity sensor, single shot",
        "path": "i2c/sensirion_sht3x/sensirion_sht31_25rh_28rh.sr",
        "sha256": "6ca96c7e96fa298feca4ef77c81ace65bf14de76e4288bf5cef16b6831e5ddbf",
        "part": "sht3x", "board": "sht3x name=p addr=0x45",
        "notes": "ca. 25 °C and ca. 28 %RH",
        "temp": 25.0, "humidity": 28.0,
    },
]

HD = "display/hd44780/"
DISPLAYS = [
    # This program also writes "counter" at display address 0x28, which the
    # datasheet leaves undefined in two-line mode, so only "Hello LCD" is checked.
    ("hd44780-reset-init-hello.sr", "8766d1ac6dfe512c2c13bd66c4d74dd0ba839f990a9b7507afe19aa7637c8c4a",
     "reset, then 4-bit set-up from any state", ["Hello LCD"]),
    ("hd44780-blink.sr", "93ce7d55d089666313ed5677a50125fbbab677a66b4d710265da520f6a9a3968",
     "Arduino LiquidCrystal Blink example", ["hello, world!"]),
    ("hd44780-cursor.sr", "fcc08bd68fbdecd34f68e361cd81db34d7a07b7a0d07028306b78a5a67aa3c80",
     "Arduino LiquidCrystal Cursor example", ["hello, world!"]),
    ("hd44780-power.sr", "9f5a45786b34035ab295a6452d5cd4f55e9e1eabc20ef4fbf33bb8fdd2e841e8",
     "Arduino LiquidCrystal Display example", ["hello, world!"]),
]
for _f, _sha, _what, _texts in DISPLAYS:
    CAPTURES.append({"title": "HD44780 display: " + _what, "path": HD + _f, "sha256": _sha,
                     "part": "lcd1602", "board": "lcd1602 name=p addr=0x27",
                     "notes": "shows " + " and ".join('"%s"' % t for t in _texts), "texts": _texts})


def fetch(cap):
    os.makedirs(CACHE, exist_ok=True)
    dest = os.path.join(CACHE, os.path.basename(cap["path"]))
    if not os.path.exists(dest) or hashlib.sha256(open(dest, "rb").read()).hexdigest() != cap["sha256"]:
        with urllib.request.urlopen(BASE + cap["path"], timeout=60) as r, open(dest + ".part", "wb") as f:
            f.write(r.read())
        os.replace(dest + ".part", dest)
    got = hashlib.sha256(open(dest, "rb").read()).hexdigest()
    if got != cap["sha256"]:
        sys.exit("%s: SHA-256 %s, expected %s" % (dest, got, cap["sha256"]))
    return dest


def hexs(data):
    return " ".join("%02X" % b for b in data)


class Replay:
    """Collect commands, run them through the replay binary in one go."""

    def __init__(self, binary, board):
        self.binary, self.cmds = binary, ["board " + board]

    def add(self, cmd):
        self.cmds.append(cmd)
        return len(self.cmds) - 2          # index of its answer (board lines answer nothing)

    def run(self):
        out = subprocess.run([self.binary], input="\n".join(self.cmds) + "\n",
                             capture_output=True, text=True, check=True).stdout.splitlines()
        if len(out) != len(self.cmds) - 1:
            sys.exit("replay answered %d of %d commands: %s" % (len(out), len(self.cmds) - 1, out[-1:]))
        return out


# -------------------------------------------------------------- BH1750

def bh1750_counts_per_lux(mode, mtreg):
    """Datasheet: 1.2 counts per lux at the default measurement time (69),
    proportional to the measurement time register, doubled in H-resolution mode 2."""
    k = 1.2 * mtreg / 69.0
    return k * 2 if mode & 0x0F == 0x01 else k


def check_bh1750(cap, xfers, binary):
    rp, steps = Replay(binary, cap["board"]), []
    mode, mtreg = 0, 69
    for x in xfers:
        if not x["read"]:
            for c in x["data"]:
                # Track what the chip was told, independently of the model.
                if c in (0x10, 0x11, 0x13, 0x20, 0x21, 0x23):
                    mode = c
                elif c & 0xF8 == 0x40:
                    mtreg = (mtreg & 0x1F) | (c & 0x07) << 5
                elif c & 0xE0 == 0x60:
                    mtreg = (mtreg & 0xE0) | (c & 0x1F)
                steps.append(("write %02X" % c, "ACK" if all(x["acks"]) else "NACK", rp.add("w 0x23 %02X" % c)))
        else:
            count = x["data"][0] << 8 | x["data"][1]
            lux = count / bh1750_counts_per_lux(mode, mtreg)
            rp.add("set p lux %.17g" % lux)
            steps.append(("read %d bytes (%.1f lx)" % (len(x["data"]), lux),
                          "ACK " + hexs(x["data"]), rp.add("r 0x23 %d" % len(x["data"]))))
    # The notes give the resolution: read the model at 1000 lx in the same mode.
    rp.add("set p lux 1000")
    idx = rp.add("r 0x23 2")
    out = rp.run()
    rows = [(what, want, out[i]) for what, want, i in steps]
    got = out[idx].split()
    count = int(got[1], 16) << 8 | int(got[2], 16) if got[0] == "ACK" else 0
    per = 1000.0 / count if count else float("inf")
    note = ("resolution %.3f lx per count, notes say %.2f" % (per, cap["lx_per_count"]),
            abs(per - cap["lx_per_count"]) <= 0.005)
    return rows, [note], 0


# --------------------------------------------------------------- SHT3x

def check_sht3x(cap, xfers, binary):
    rp, steps, notes, crcs = Replay(binary, cap["board"]), [], [], 0
    first_cmd = next((x["data"] for x in xfers if not x["read"]), None)
    if xfers and xfers[0]["read"] and first_cmd:
        # The recording starts with a read: its command was sent before the
        # recording began. Send the same command the chip gets next.
        rp.add("w 0x45 " + hexs(first_cmd))
    temps, hums = [], []
    for x in xfers:
        if not x["read"]:
            steps.append(("write %s" % hexs(x["data"]), "ACK" if all(x["acks"]) else "NACK",
                          rp.add("w 0x45 " + hexs(x["data"]))))
        else:
            d = x["data"]
            t = -45.0 + 175.0 * (d[0] << 8 | d[1]) / 65535.0       # datasheet 4.13
            h = 100.0 * (d[3] << 8 | d[4]) / 65535.0
            temps.append(t)
            hums.append(h)
            rp.add("set p temp %.17g" % t)
            rp.add("set p humidity %.17g" % h)
            crcs += 2
            steps.append(("read 6 bytes (%.2f °C, %.2f %%RH)" % (t, h), "ACK " + hexs(d),
                          rp.add("r 0x45 6")))
    out = rp.run()
    rows = [(what, want, out[i]) for what, want, i in steps]
    notes.append(("temperature %.1f to %.1f °C, notes say ca. %.0f" % (min(temps), max(temps), cap["temp"]),
                  all(abs(t - cap["temp"]) <= 2.0 for t in temps)))
    notes.append(("humidity %.1f to %.1f %%RH, notes say ca. %.0f" % (min(hums), max(hums), cap["humidity"]),
                  all(abs(h - cap["humidity"]) <= 2.0 for h in hums)))
    return rows, notes, crcs


# ------------------------------------------------------- HD44780 (LCD1602)

def check_lcd1602(cap, nibbles, binary):
    rp = Replay(binary, cap["board"])
    for rs, nib in nibbles:
        # Common backpack wiring: P0 RS, P2 E, P3 backlight, P4-P7 D4-D7.
        port = nib << 4 | 0x08 | rs
        rp.add("w 0x27 %02X %02X" % (port | 0x04, port))
    l0, l1 = rp.add("text p 0"), rp.add("text p 1")
    out = rp.run()
    shown = [out[l0][5:-1], out[l1][5:-1]]
    rows = [("%d nibbles, screen afterwards" % len(nibbles), " / ".join('"%s"' % t for t in cap["texts"]),
             " / ".join('"%s"' % t.rstrip() for t in shown))]
    notes = [('shows "%s"' % t, any(t in line for line in shown)) for t in cap["texts"]]
    # The row passes when every text is on the screen.
    if all(ok for _, ok in notes):
        rows = [(rows[0][0], rows[0][2], rows[0][2])]
    return rows, notes, 0


CHECKS = {"bh1750": check_bh1750, "sht3x": check_sht3x, "lcd1602": check_lcd1602}
DECODE = {"bh1750": sr_i2c.decode, "sht3x": sr_i2c.decode, "lcd1602": sr_hd44780.decode}


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__.split("\n\n")[-2])
    binary, report = sys.argv[1], sys.argv[2] if len(sys.argv) == 3 else None
    results, failed, ncrc = [], 0, 0
    for cap in CAPTURES:
        xfers = DECODE[cap["part"]](fetch(cap))
        rows, notes, crcs = CHECKS[cap["part"]](cap, xfers, binary)
        bad = [r for r in rows if r[1] != r[2]] + [n for n in notes if not n[1]]
        failed += len(bad)
        ncrc += crcs if not bad else 0
        results.append((cap, rows, notes, bad))
        print("%s  %s" % ("PASS" if not bad else "FAIL", cap["title"]))
        for what, want, got in rows:
            if want != got:
                print("    %-40s chip: %-24s model: %s" % (what, want, got))
        for text, ok in notes:
            print("    %s  %s" % ("ok  " if ok else "DIFF", text))
    ok = failed == 0
    sensors = [r for r in results if r[0]["part"] != "lcd1602"]
    displays = [r for r in results if r[0]["part"] == "lcd1602"]
    n_x = sum(len(r[1]) for r in sensors)
    n_same = sum(1 for r in sensors for row in r[1] if row[1] == row[2])
    summary = ("%d of %d recordings of physical chips match GhostBoard: %d of %d sensor transfers byte for byte "
               "(%d checksum bytes from real silicon among them), %d of %d displays show the text the recording's notes give"
               % (sum(1 for r in results if not r[3]), len(results), n_same, n_x, ncrc,
                  sum(1 for r in displays if not r[3]), len(displays)))
    print(summary)
    if report:
        with open(report, "w") as f:
            f.write("# Real-chip recordings\n\n")
            f.write("Generated by `tests/realchips/run.py` on %s. Do not edit by hand.\n\n" % time.strftime("%Y-%m-%d"))
            f.write("Recordings: `github.com/sigrokproject/sigrok-dumps` at `%s`, logic-analyzer captures "
                    "of physical chips, public domain.\n\n" % COMMIT[:7])
            f.write("**%s.**\n\n" % summary)
            f.write("| Recording | Checked | Matches | Against the recording's notes |\n|---|---|---|---|\n")
            for cap, rows, notes, bad in results:
                same = sum(1 for r in rows if r[1] == r[2])
                what = "%d transfers" % len(rows) if cap["part"] != "lcd1602" else rows[0][0]
                f.write("| %s | %s | %s | %s |\n" % (cap["title"], what, "yes" if not bad else "%d of %d" % (same, len(rows)),
                        "; ".join(("" if n[1] else "**differs:** ") + n[0] for n in notes)))
            f.write("\nEvery transfer, as the chip answered and as the model answered:\n\n")
            for cap, rows, notes, bad in sensors:
                f.write("**%s** (`%s`)\n\n| Transfer | Chip | GhostBoard |\n|---|---|---|\n" % (cap["title"], cap["path"]))
                for what, want, got in rows:
                    f.write("| %s | `%s` | `%s`%s |\n" % (what, want, got, "" if want == got else " **differs**"))
                f.write("\n")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
