#!/usr/bin/env python3
"""Decode I2C transfers from a sigrok session file (.sr).

A .sr file is a zip archive: `metadata` names the channels and the sample
rate, and the `logic-1-N` members hold the samples, one bit per channel.
This decoder looks only at SCL and SDA levels:

  START   SDA falls while SCL is high
  STOP    SDA rises while SCL is high
  bit     SDA is sampled when SCL rises; nine bits are a byte and its ACK

Standard library only.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import configparser
import re
import sys
import zipfile


def _rate(text):
    num, unit = text.split()
    return float(num) * {"Hz": 1, "kHz": 1e3, "MHz": 1e6, "GHz": 1e9}[unit]


def load(path):
    """Return (samplerate, {channel name: bit}, samples as bytes)."""
    z = zipfile.ZipFile(path)
    meta = configparser.ConfigParser()
    meta.read_string(z.read("metadata").decode())
    dev = meta["device 1"]
    unit = int(dev.get("unitsize", "1"))
    names = {dev[k]: int(k[5:]) - 1 for k in dev if k.startswith("probe")}
    if max(names.values()) > 7:
        raise ValueError("only the first 8 channels are handled")
    base = dev.get("capturefile", "logic-1")
    parts = [n for n in z.namelist() if n == base or n.startswith(base + "-")]
    parts.sort(key=lambda n: int(n.rsplit("-", 1)[1]) if n != base else 0)
    raw = b"".join(z.read(n) for n in parts)
    # Samples are little-endian words of `unit` bytes: channels 1-8 are the first byte.
    return _rate(dev["samplerate"]), names, raw[::unit] if unit > 1 else raw


def decode(path, scl="SCL", sda="SDA"):
    """Return a list of transfers: dicts with t (seconds), addr, read, data, acks.

    acks[0] is the address byte's ACK; acks[i] belongs to data[i-1].
    """
    rate, names, raw = load(path)
    c, d = 1 << names[scl], 1 << names[sda]
    # Keep only the two lines, as values 0..3 (bit 0 SCL, bit 1 SDA), then walk
    # runs of equal values: one step per edge, not per sample.
    table = bytes(((v & c) and 1) | ((v & d) and 2) for v in range(256))
    lines = raw.translate(table)
    out, cur, bits = [], None, []
    prev = None

    def end():
        nonlocal cur
        if cur is not None and cur["acks"]:
            out.append(cur)
        cur = None

    for m in re.finditer(rb"(.)\1*", lines, re.S):
        v = m.group(0)[0]
        if prev is None:
            prev = v
            continue
        p_scl, p_sda, n_scl, n_sda = prev & 1, prev >> 1, v & 1, v >> 1
        t = m.start() / rate
        if p_scl and n_scl and p_sda and not n_sda:            # START or repeated START
            end()
            cur, bits = {"t": t, "addr": None, "read": None, "data": [], "acks": []}, []
        elif p_scl and n_scl and not p_sda and n_sda:          # STOP
            end()
        elif not p_scl and n_scl and cur is not None:          # clock rises: sample SDA
            bits.append(n_sda)
            if len(bits) == 9:
                byte = int("".join(map(str, bits[:8])), 2)
                ack = bits[8] == 0
                if cur["addr"] is None:
                    cur["addr"], cur["read"] = byte >> 1, bool(byte & 1)
                else:
                    cur["data"].append(byte)
                cur["acks"].append(ack)
                bits = []
        prev = v
    end()
    return out


def show(xfers):
    for x in xfers:
        acks = "".join("A" if a else "N" for a in x["acks"])
        data = " ".join("%02X" % b for b in x["data"])
        print("%10.6f  0x%02X %s  [%s]  %s" % (x["t"], x["addr"], "R" if x["read"] else "W", acks, data))


if __name__ == "__main__":
    if len(sys.argv) not in (2, 4):
        sys.exit("usage: sr_i2c.py capture.sr [SCL-name SDA-name]")
    show(decode(*sys.argv[1:]))
