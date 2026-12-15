#!/usr/bin/env python3
"""Run a hardware test script against a program on QNX, with no hardware.

A scenario is a plain text file. One command per line, '#' starts a comment:

    board led-button                 # which board file to load (boards/<name>.conf)
    run led-button                   # start a deployed sample program
    wait 0.5                         # seconds
    set btn1 click 120               # change an input: part key value
    expect led1.on == true within 2  # a part's state, polled until true or timeout
    expect output ~ lux: 300 within 5   # program output matches a regex
    stop                             # stop the program (done automatically at the end)

Operators for `expect`: == != < > <= >= and ~ (regex, output only).
Part state keys are the ones shown in the bench (GET /api/state): led1.on,
climate.temp, rover.collisions, ...

    tests/conformance/scenario.py scenarios/*.scn      # exit status 1 if any fails

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import operator
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import run as H  # the conformance harness: Sample, ghost(), part(), setv()

OPS = {"==": operator.eq, "!=": operator.ne, "<": operator.lt, ">": operator.gt, "<=": operator.le, ">=": operator.ge}


def coerce(text):
    if text in ("true", "false"):
        return text == "true"
    try:
        return float(text) if "." in text else int(text)
    except ValueError:
        return text.strip('"')


def run_scenario(path):
    sample = None
    t0 = time.time()
    try:
        for n, raw in enumerate(open(path), 1):
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            words = line.split()
            cmd, args = words[0], words[1:]
            where = "%s:%d: %s" % (os.path.basename(path), n, line)
            try:
                if cmd == "board":
                    H.ghost("start", args[0])
                elif cmd == "run":
                    sample = H.Sample(args[0], " ".join(args[1:]))
                elif cmd == "wait":
                    time.sleep(float(args[0]))
                elif cmd == "set":
                    H.setv(args[0], args[1], args[2])
                elif cmd == "stop":
                    if sample:
                        sample.stop()
                        sample = None
                elif cmd == "expect":
                    timeout = 0.0
                    if "within" in args:
                        i = args.index("within")
                        timeout = float(args[i + 1])
                        args = args[:i]
                    if args[0] == "output":
                        pattern = " ".join(args[2:])
                        H.wait_for("output ~ " + pattern, lambda: sample and re.search(pattern, sample.output()), max(timeout, 0.1), 0.2)
                    else:
                        part, key = args[0].split(".", 1)
                        op, want = OPS[args[1]], coerce(" ".join(args[2:]))
                        H.wait_for("%s.%s %s %s" % (part, key, args[1], want), lambda: op(H.part(part)[key], want), max(timeout, 0.1))
                else:
                    raise H.Failure("unknown command '%s'" % cmd)
            except (H.Failure, IndexError, KeyError) as e:
                return False, "%s -> %s" % (where, e)
        return True, "%.1fs" % (time.time() - t0)
    finally:
        if sample:
            sample.stop()


def main():
    files = sys.argv[1:]
    if not files:
        print(__doc__)
        return 2
    bad = 0
    for f in files:
        ok, msg = run_scenario(f)
        print("%-4s %-34s %s" % ("PASS" if ok else "FAIL", os.path.basename(f), msg))
        bad += not ok
    try:
        H.ghost("stop")
    except Exception:
        pass
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
