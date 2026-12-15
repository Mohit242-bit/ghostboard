#!/usr/bin/env python3
"""Decode the nibbles written to an HD44780 display in 4-bit mode from a
sigrok session file (.sr): RS and D4-D7 as they were just before each
falling edge of E, which is when the controller latches them.

Standard library only.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import re
import sys

import sr_i2c


def decode(path, rs="RS", e="E", data=("D4", "D5", "D6", "D7")):
    """Return a list of (rs, nibble) in the order the display latched them."""
    rate, names, raw = sr_i2c.load(path)
    lower = {k.lower(): v for k, v in names.items()}
    bit = lambda n: 1 << lower[n.lower()]
    b_rs, b_e, b_d = bit(rs), bit(e), [bit(n) for n in data]
    # Bits 0-3 the nibble, bit 4 RS, bit 5 E: then walk runs of equal values.
    table = bytes(sum(1 << i for i, m in enumerate(b_d) if v & m) | (16 if v & b_rs else 0) | (32 if v & b_e else 0)
                  for v in range(256))
    out, prev = [], None
    for m in re.finditer(rb"(.)\1*", raw.translate(table), re.S):
        v = m.group(0)[0]
        if prev is not None and prev & 32 and not v & 32:
            out.append((prev >> 4 & 1, prev & 15))
        prev = v
    return out


if __name__ == "__main__":
    for rs, nib in decode(sys.argv[1]):
        print("%s %X" % ("D" if rs else "C", nib))
