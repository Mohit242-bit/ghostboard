#!/usr/bin/env python3
"""Explain why a QNX program is waiting, from pidin's thread states.

    pidin -F "%a %b %N %J %B" | why.py <program>

On QNX, a program that sends a message waits until the receiver replies:
pidin shows its thread SEND blocked (not received yet) or REPLY blocked
(received, no reply yet), and the process it waits for. This follows that
chain from <program> to the process at the end, and reports a deadlock if
the chain comes back to a process already in it.

Used by `tools/ghost why`. `why.py --self-test` checks it without a target.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import re
import sys

LINE = re.compile(r"^\s*(\d+)\s+(\d+)\s+(\S+)\s+([A-Z_]+)\s*(.*?)\s*$")
WAITS = {"SEND": "to receive its message", "REPLY": "to reply"}


def parse(text):
    """{pid: {"name": str, "threads": [(tid, state, blocked)]}}"""
    procs = {}
    for line in text.splitlines():
        m = LINE.match(line)
        if not m:
            continue  # the header, or a line we do not understand
        pid, tid, name, state, blocked = m.groups()
        p = procs.setdefault(int(pid), {"name": name, "threads": []})
        p["threads"].append((int(tid), state, blocked))
    return procs


def label(procs, pid):
    p = procs.get(pid)
    return "%s (pid %d)" % (p["name"] if p else "process", pid)


def waits_on(thread):
    """The pid a SEND or REPLY blocked thread waits for, else None."""
    tid, state, blocked = thread
    if state in WAITS and blocked.split()[0].isdigit():
        return int(blocked.split()[0])
    return None


def summary(p):
    counts = {}
    for _, state, _ in p["threads"]:
        counts[state] = counts.get(state, 0) + 1
    return ", ".join("%d %s" % (n, s) for s, n in sorted(counts.items()))


def follow(procs, pid, path, via, out, seen):
    """Explain process pid, reached from the chain path by a wait of kind via."""
    p = procs.get(pid)
    if p is None:
        out.append("%s is not in pidin's list: it may have just exited." % label(procs, pid))
        return
    if any(state == "STOPPED" for _, state, _ in p["threads"]):
        out.append("%s is stopped. Everything that waits for it waits until it continues (SIGCONT)."
                   % label(procs, pid))
        return
    edges = [(t, waits_on(t)) for t in p["threads"]]
    edges = [(t, target) for t, target in edges if target is not None]
    if not edges:
        line = "%s is not waiting for another process (threads: %s)." % (label(procs, pid), summary(p))
        if via == "REPLY":
            line += " It has the message and has not replied yet."
        out.append(line)
        return
    for (tid, state, _), target in edges:
        if (pid, tid) in seen:
            continue
        seen.add((pid, tid))
        who = label(procs, pid) if len(p["threads"]) == 1 else "%s thread %d" % (label(procs, pid), tid)
        if target in path or target == pid:
            out.append("%s is waiting for %s %s, which is already in this chain: this is a deadlock."
                       % (who, label(procs, target), WAITS[state]))
            continue
        out.append("%s is waiting for %s %s." % (who, label(procs, target), WAITS[state]))
        follow(procs, target, path + [pid], state, out, seen)


def matches(name, program):
    """pidin shows a long name by its last characters: temp-humidity-sht3x as emp-humidity-sht3x."""
    return name == program or (len(name) >= 15 and program.endswith(name))


def explain(text, program):
    procs = parse(text)
    program = program.rstrip("/").rsplit("/", 1)[-1]
    starts = [pid for pid, p in procs.items() if matches(p["name"], program)]
    if not starts:
        return ["No process named %s is running." % program]
    for pid in starts:
        procs[pid]["name"] = program
    out = []
    for pid in sorted(starts):
        follow(procs, pid, [], None, out, set())
    return out


def self_test():
    """Check the explanations on pidin output, without a target."""
    frozen = """     pid tid name               STATE       Blocked
 3534871   1 ghostd             RECEIVE        2
 3534871   2 ghostd             MUTEX          (0x42daf10068) 3534871-05 #0
 3534871   3 ghostd             STOPPED
 3534871   4 ghostd             REPLY          163853
 3534871   5 ghostd             STOPPED
 3534874   1 i2c-ghost          REPLY          3534871
 3571737   1 my-sht3x           REPLY          3534874
"""
    cases = [
        (frozen, "my-sht3x", [
            "my-sht3x (pid 3571737) is waiting for i2c-ghost (pid 3534874) to reply.",
            "i2c-ghost (pid 3534874) is waiting for ghostd (pid 3534871) to reply.",
            "ghostd (pid 3534871) is stopped. Everything that waits for it waits until it continues (SIGCONT).",
        ]),
        ("  100   1 alpha  REPLY  200\n  200   1 beta   SEND   300\n  300   1 gamma  REPLY  100\n", "alpha", [
            "alpha (pid 100) is waiting for beta (pid 200) to reply.",
            "beta (pid 200) is waiting for gamma (pid 300) to receive its message.",
            "gamma (pid 300) is waiting for alpha (pid 100) to reply, which is already in this chain: this is a deadlock.",
        ]),
        ("  100   1 alpha  REPLY  200\n  200   1 beta   RECEIVE  1\n  200   2 beta   RECEIVE  1\n", "alpha", [
            "alpha (pid 100) is waiting for beta (pid 200) to reply.",
            "beta (pid 200) is not waiting for another process (threads: 2 RECEIVE). It has the message and has not replied yet.",
        ]),
        ("  100   1 alpha  NANOSLEEP\n", "alpha", [
            "alpha (pid 100) is not waiting for another process (threads: 1 NANOSLEEP).",
        ]),
        ("  100   1 alpha  REPLY  200\n", "alpha", [
            "alpha (pid 100) is waiting for process (pid 200) to reply.",
            "process (pid 200) is not in pidin's list: it may have just exited.",
        ]),
        ("", "alpha", ["No process named alpha is running."]),
        ("  100   1 emp-humidity-sht3x REPLY  200\n  200   1 i2c-ghost  STOPPED\n",
         "/data/ghostboard/samples/temp-humidity-sht3x", [
            "temp-humidity-sht3x (pid 100) is waiting for i2c-ghost (pid 200) to reply.",
            "i2c-ghost (pid 200) is stopped. Everything that waits for it waits until it continues (SIGCONT).",
        ]),
    ]
    failed = 0
    for text, program, want in cases:
        got = explain(text, program)
        if got != want:
            failed += 1
            print("FAIL %s:\n  got  %s\n  want %s" % (program, got, want))
    print("%d chains, %d failed" % (len(cases), failed))
    return 1 if failed else 0


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    if len(sys.argv) != 2:
        sys.exit('usage: pidin -F "%a %b %N %J %B" | why.py <program>')
    for line in explain(sys.stdin.read(), sys.argv[1]):
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
