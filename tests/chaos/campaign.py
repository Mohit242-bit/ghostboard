#!/usr/bin/env python3
"""GhostBoard fault-injection campaign.

Runs hardware programs on QNX 8.0 while GhostBoard injects faults into the
virtual parts, and classifies what each program does about each fault. This
is the kind of fault-injection testing that functional-safety processes such
as ISO 26262 recommend, done without a lab, a soldering iron or a broken part.

For every program and fault:
  1. baseline  the program runs on a healthy board
  2. fault     the fault is injected, and the input is changed to a new value
  3. recovery  the fault is cleared; the program should show the new value

Outcomes, worst first:
  exits              the program ended (gave up, or crashed)
  hang               the program stopped producing output and did not recover
  silent corruption  it printed a wrong value as if it were valid
  stale              it kept showing the old value and reported nothing
  detected           it reported the failure and printed no wrong value
  tolerated          it showed only correct values

Usage:
    tools/ghost up && tools/ghost deploy
    tests/chaos/campaign.py                       # every program, every fault
    tests/chaos/campaign.py sht3x                 # programs whose name contains a word
    tests/chaos/campaign.py --markdown build/robustness.md --json build/robustness.json
    tests/chaos/campaign.py --self-test           # check the grading, no target needed

The faults are seeded, so a campaign can be repeated exactly.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import re
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "conformance"))
from run import Failure, Sample, ghost, setv, wait_for  # noqa: E402

BASELINE_S = 3.0
FAULT_S = 6.0
RECOVERY_S = 6.0
PRE_STIMULUS_S = 1.5   # time under the fault before the input changes
SEED = 20261215
RATE = 0.3

# A line that says something went wrong.
ERROR_RE = re.compile(r"fail|error|invalid|crc|timeout|timed out|not respond|unable", re.I)

BUS_FAULTS = ["unplugged", "nack", "bitflip", "stuck"]
PIN_FAULTS = ["unplugged", "glitch"]


class Target:
    """A program, the part to break, and how to read its output.

    value_re   matches a line that reports a measurement; its groups are the values
    before     the values the board starts with
    stimulus   (key, value) set on the part when the fault starts
    after      the values a healthy program shows after the stimulus
    tol        how far a printed number may be from the true one
    """

    def __init__(self, name, sample, board, part, value_re, before, stimulus, after, tol=0.02,
                 faults=BUS_FAULTS, note=""):
        self.name, self.sample, self.board, self.part = name, sample, board, part
        self.value_re = re.compile(value_re)
        self.before, self.stimulus, self.after, self.tol = before, stimulus, after, tol
        self.faults, self.note = faults, note

    def values(self, line):
        m = self.value_re.search(line)
        return m.groups() if m else None

    def matches(self, got, want):
        for g, w in zip(got, want):
            if isinstance(w, str):
                if g != w:
                    return False
            elif abs(float(g) - w) > self.tol:
                return False
        return True


TARGETS = [
    Target("light-sensor-bh1750", "light-sensor-bh1750", "light-sensor-bh1750", "light",
           r"lux: (-?\d+)", (300,), ("lux", 1234), (1234,), tol=0.5),
    Target("temp-humidity-sht3x", "temp-humidity-sht3x", "temp-humidity-sht3x", "climate",
           r"Temp: (-?[\d.]+)°C, Humidity: (-?[\d.]+)%", (24.5, 45.0), ("temp", 31.25), (31.25, 45.0),
           note="the sensor sends a CRC with each value"),
    Target("temp-humidity-sht3x-crc", "temp-humidity-sht3x-crc", "temp-humidity-sht3x", "climate",
           r"Temp: (-?[\d.]+)°C, Humidity: (-?[\d.]+)%", (24.5, 45.0), ("temp", 31.25), (31.25, 45.0),
           note="the same sample with docs/upstream/0002 applied: it checks the CRC"),
    Target("pcf8591-10kpot", "pcf8591-10kpot", "pcf8591", "adc",
           r"New 10K POT value: (\d+)", (128,), ("ain0", 200), (200,), tol=0.5,
           note="prints only when the value changes"),
    Target("imu-bno055", "imu-bno055", "imu-bno055", "imu",
           r"Euler \(H,R,P\):\s+(-?[\d.]+),\s+(-?[\d.]+),\s+(-?[\d.]+) deg", (0.0, 0.0, 0.0),
           ("heading", 181), (181.0, 0.0, 0.0), tol=0.07),
    Target("mcp3008-joystick", "mcp3008-joystick", "mcp3008-joystick", "joystick",
           r"Joystick X:\s+(\d+), Y:\s+(\d+)", (512, 512), ("x", 1000), (1000, 512), tol=0.5,
           note="SPI: no acknowledge, so a missing chip cannot be told from a reading"),
    Target("mcp3008-joystick-checked", "mcp3008-joystick-checked", "mcp3008-joystick", "joystick",
           r"Joystick X:\s+(\d+), Y:\s+(\d+)", (512, 512), ("x", 1000), (1000, 512), tol=0.5,
           note="the same sample with docs/upstream/0003 applied: it checks the null bit the chip sends"),
    Target("mcp9808 (GhostBoard example)", "mcp9808", "chip-mcp9808", "temp",
           r"mcp9808: (-?[\d.]+) C", (25.0,), ("temp", 30.0), (30.0,), tol=0.001,
           note="GhostBoard's reference example: patched client library, two reads must agree, range check"),
    Target("ultrasonic", "ultrasonic", "ultrasonic", "sonar",
           r"Distance: ([\d.]+) cm", (50.0,), ("distance", 120), (120.0,), tol=6.0, faults=PIN_FAULTS,
           note="tolerance 6 cm: single readings jitter in a VM"),
    Target("pir-sensor", "pir-sensor", "pir-sensor", "pir",
           r"(Motion Detected!!!|No Motion)", ("No Motion",), ("motion", 0), ("No Motion",), faults=PIN_FAULTS,
           note="nobody moves during the test, so any motion report is false. A missing PIR reads as no motion, which the sample cannot tell apart: graded tolerated, but worth knowing"),
]


def lines_between(out, start, end):
    return [l for l in out[start:end].split("\n") if l.strip()]


def run_one(t, fault):
    ghost("start", t.board)
    s = Sample(t.sample)
    try:
        # 1. baseline: the program must work on a healthy board first.
        try:
            wait_for("a healthy reading", lambda: any(
                (v := t.values(l)) and t.matches(v, t.before) for l in s.output().split("\n")), 10, 0.2)
        except Failure:
            return {"outcome": "no baseline", "detail": "no correct reading on a healthy board: %r" % s.output()[-200:]}
        time.sleep(BASELINE_S)

        # 2. fault, and a new input value the program should notice.
        setv(t.part, "fault_seed", SEED)
        setv(t.part, "fault_rate", RATE)
        mark_fault = len(s.output())
        if fault == "unplugged":
            # An unplugged part takes no input, so change it just before pulling it out.
            setv(t.part, t.stimulus[0], t.stimulus[1])
            setv(t.part, "fault", fault)
        else:
            # Let the program read once under the fault first: a stuck sensor
            # freezes at the value it had, not at the new one.
            setv(t.part, "fault", fault)
            time.sleep(PRE_STIMULUS_S)
            setv(t.part, t.stimulus[0], t.stimulus[1])
        time.sleep(FAULT_S)
        mark_clear = len(s.output())
        alive_during = s.proc.poll() is None

        # 3. recovery
        setv(t.part, "fault", "none")
        recovered = False
        end = time.time() + RECOVERY_S
        while time.time() < end and not recovered:
            for line in lines_between(s.output(), mark_clear, None):
                v = t.values(line)
                if v and t.matches(v, t.after):
                    recovered = True
            time.sleep(0.2)
        alive_after = s.proc.poll() is None
        out = s.output()
    finally:
        s.stop()

    during = lines_between(out, mark_fault, mark_clear)
    return classify(t, during, alive_during and alive_after, recovered)


def classify(t, during, alive, recovered):
    """Grade a program from the lines it printed while the fault was active."""
    errors = [l for l in during if ERROR_RE.search(l)]
    wrong, right, old = [], 0, 0
    for line in during:
        v = t.values(line)
        if not v:
            continue
        if t.matches(v, t.after):
            right += 1
        elif t.matches(v, t.before):
            old += 1          # the old value: fine at first, stale if it never moves on
        else:
            wrong.append(line.strip())

    if not alive:
        outcome = "exits"
    elif wrong:
        outcome = "silent corruption" if not errors else "corruption, partly reported"
    elif right == 0 and not errors:
        outcome = "stale" if recovered else "hang"
    elif errors:
        outcome = "detected"
    else:
        outcome = "tolerated"
    detail = "%d lines during the fault: %d correct, %d old, %d wrong, %d error reports" % (
        len(during), right, old, len(wrong), len(errors))
    if wrong:
        detail += "; e.g. '%s'" % wrong[0]
    return {"outcome": outcome, "recovered": recovered, "detail": detail,
            "wrong_examples": wrong[:3], "errors": errors[:2]}


def self_test():
    """Check the grading on made-up output, without a target."""
    t = TARGETS[1]      # sht3x: 24.5 -> 31.25
    ok = "Temp: 31.25°C, Humidity: 45.00%"
    old = "Temp: 24.50°C, Humidity: 45.00%"
    bad = "Temp: 21.77°C, Humidity: 45.00%"
    err = "SHT3X: Failed to get valid reading"
    cases = [
        ([old, ok, ok], True, True, "tolerated"),
        ([old, err, ok], True, True, "detected"),
        ([old, ok, bad, ok], True, True, "silent corruption"),
        ([bad, err], True, True, "corruption, partly reported"),
        ([old, old, old], True, True, "stale"),
        ([old, old], True, False, "hang"),
        ([], True, False, "hang"),
        ([], True, True, "stale"),
        ([old, err], False, False, "exits"),
    ]
    failed = 0
    for lines, alive, rec, want in cases:
        got = classify(t, lines, alive, rec)["outcome"]
        if got != want:
            failed += 1
            print("FAIL %s alive=%s recovered=%s: got %s, want %s" % (lines, alive, rec, got, want))
    print("%d grading cases, %d failed" % (len(cases), failed))
    return 1 if failed else 0


def main():
    args = sys.argv[1:]
    if args == ["--self-test"]:
        return self_test()
    md = js = None
    if "--markdown" in args:
        i = args.index("--markdown"); md = args[i + 1]; del args[i:i + 2]
    if "--json" in args:
        i = args.index("--json"); js = args[i + 1]; del args[i:i + 2]
    targets = [t for t in TARGETS if not args or any(a in t.name for a in args)]
    results = []
    for t in targets:
        for fault in t.faults:
            sys.stdout.write("%-30s %-10s " % (t.name, fault))
            sys.stdout.flush()
            try:
                r = run_one(t, fault)
            except Exception as e:  # a harness problem is reported, not hidden
                r = {"outcome": "harness error", "detail": "%s: %s" % (type(e).__name__, e)}
            r.update(target=t.name, fault=fault)
            results.append(r)
            rec = "" if "recovered" not in r else ("recovers" if r["recovered"] else "DOES NOT RECOVER")
            print("%-34s %-17s %s" % (r["outcome"], rec, r["detail"]))
    try:
        ghost("stop")
    except Exception:
        pass
    if js:
        os.makedirs(os.path.dirname(js) or ".", exist_ok=True)
        with open(js, "w") as f:
            json.dump(results, f, indent=1)
    if md:
        write_markdown(md, targets, results)
    return 0


def write_markdown(path, targets, results):
    faults = ["unplugged", "nack", "bitflip", "stuck", "glitch"]
    by = {(r["target"], r["fault"]): r for r in results}
    with open(path, "w") as f:
        f.write("# Robustness report\n\n")
        f.write("Generated by `tests/chaos/campaign.py` on %s. Do not edit by hand.\n\n" % time.strftime("%Y-%m-%d"))
        f.write("Target: QNX 8.0, QEMU " + os.environ.get("ARCH", "x86_64") + ". Each program ran on a healthy virtual board, then GhostBoard "
                "injected one fault and changed the input; then the fault was cleared. Fault seed %d, "
                "rate %.1f per transfer.\n\n" % (SEED, RATE))
        f.write("| Program | " + " | ".join(faults) + " |\n|---|" + "---|" * len(faults) + "\n")
        for t in targets:
            cells = []
            for fl in faults:
                r = by.get((t.name, fl))
                if not r:
                    cells.append("")
                    continue
                c = r["outcome"]
                if c in ("silent corruption", "corruption, partly reported", "hang", "exits", "stale"):
                    c = "**%s**" % c
                if "recovered" in r and not r["recovered"]:
                    c += ", no recovery"
                cells.append(c)
            f.write("| `%s` | %s |\n" % (t.name, " | ".join(cells)))
        f.write("\nOutcomes: *tolerated* (only correct values), *detected* (reported the failure, printed no wrong "
                "value), *stale* (kept the old value, reported nothing), *silent corruption* (printed a wrong value "
                "as valid), *hang* (stopped and never came back), *exits* (the program ended). \"no recovery\" means the "
                "program did not show the right value within %d s of the fault being cleared.\n\n" % RECOVERY_S)
        f.write("## Details\n\n")
        for r in results:
            f.write("- `%s` / %s: %s. %s\n" % (r["target"], r["fault"], r["outcome"], r["detail"].replace("|", "\\|")))
        notes = [t for t in targets if t.note]
        if notes:
            f.write("\n## Notes\n\n")
            for t in notes:
                f.write("- `%s`: %s\n" % (t.name, t.note))


if __name__ == "__main__":
    sys.exit(main())
