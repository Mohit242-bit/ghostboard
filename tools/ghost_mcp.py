#!/usr/bin/env python3
"""ghost-mcp: GhostBoard as tools for an AI coding agent (Model Context Protocol).

An agent that writes QNX hardware code can run it here against virtual
parts: start a board, run a program on QNX, change what the sensors see,
inject faults, read every bus transfer, and grade the program's robustness.
Real actuators are not something to let an agent experiment on; virtual
ones are, and every fault is reproducible from a seed.

Register it with an MCP client, for example Claude Code, with the
.mcp.json in the repository root. It speaks JSON-RPC 2.0 over stdio and
uses only the Python standard library. It talks only to the local target
(tools/ghost: SSH and HTTP on 127.0.0.1) and offers no general shell.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import re
import subprocess
import sys
import urllib.parse
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GHOST = os.path.join(ROOT, "tools", "ghost")
HTTP = "http://127.0.0.1:%s" % os.environ.get("GHOST_HTTP_PORT", "8080")
NAME = re.compile(r"^[A-Za-z0-9_.+-]{1,64}$")
FAULTS = ["none", "unplugged", "nack", "bitflip", "stuck", "glitch"]


class ToolError(Exception):
    pass


def ghost(*args, timeout=120):
    r = subprocess.run([GHOST, *args], capture_output=True, text=True, timeout=timeout, stdin=subprocess.DEVNULL)
    if r.returncode:
        raise ToolError((r.stderr or r.stdout).strip() or "tools/ghost %s failed" % args[0])
    return r.stdout


def api(path):
    try:
        with urllib.request.urlopen(HTTP + path, timeout=10) as r:
            return r.read().decode()
    except urllib.error.HTTPError as e:
        raise ToolError(e.read().decode().strip() or str(e))
    except OSError as e:
        raise ToolError("GhostBoard is not reachable (%s). Start it with start_board." % e)


def safe(name, what):
    if not isinstance(name, str) or not NAME.match(name):
        raise ToolError("invalid %s: %r" % (what, name))
    return name


# ------------------------------------------------------------------ tools

def t_list_boards(_):
    boards = sorted(f[:-5] for f in os.listdir(os.path.join(ROOT, "boards")) if f.endswith(".conf"))
    progs = ghost("sh", "ls /data/ghostboard/samples 2>/dev/null; true").split()
    return "Boards: %s\nPrograms on the target: %s" % (", ".join(boards), ", ".join(progs) or "(none; run tools/ghost deploy)")


def t_start_board(a):
    return ghost("start", safe(a["board"], "board")).strip()


def t_board_state(_):
    b = json.loads(api("/api/state"))
    lines = ["Board '%s'" % b["title"]]
    for p in b["parts"]:
        where = ""
        if "i2c" in p:
            where = " i2c%d 0x%02X" % (p["i2c"]["bus"], p["i2c"]["addr"])
        elif "spi" in p:
            where = " spi%d.%d" % (p["spi"]["bus"], p["spi"]["dev"])
        elif p["pins"]:
            where = " GPIO " + ",".join(map(str, p["pins"]))
        fault = "" if p["fault_name"] == "none" else "  [fault: %s, rate %.2f, %d applied]" % (
            p["fault_name"], p["fault_rate"], p["injected"])
        lines.append("- %s (%s)%s%s: %s" % (p["name"], p["type"], where, fault, json.dumps(p["s"])[:400]))
    return "\n".join(lines)


def t_set_input(a):
    q = urllib.parse.urlencode({"part": safe(a["part"], "part"), "key": safe(a["key"], "key"), "value": float(a["value"])})
    api("/api/set?" + q)
    return "%s.%s = %s" % (a["part"], a["key"], a["value"])


def t_inject_fault(a):
    fault = a["fault"]
    if fault not in FAULTS:
        raise ToolError("fault must be one of " + ", ".join(FAULTS))
    part = safe(a["part"], "part")
    if "rate" in a:
        api("/api/set?" + urllib.parse.urlencode({"part": part, "key": "fault_rate", "value": float(a["rate"])}))
    if "seed" in a:
        api("/api/set?" + urllib.parse.urlencode({"part": part, "key": "fault_seed", "value": int(a["seed"])}))
    api("/api/set?" + urllib.parse.urlencode({"part": part, "key": "fault", "value": fault}))
    return "%s: fault %s" % (part, fault)


def t_read_bus_log(a):
    rows = json.loads(api("/api/log?after=0"))
    n = max(1, min(int(a.get("last", 40)), 200))
    return "\n".join("%.3f %s" % (r["t"], r["text"]) for r in rows[-n:]) or "(no bus traffic yet)"


def t_run_program(a):
    prog = safe(a["program"], "program")
    secs = max(1, min(int(a.get("seconds", 4)), 60))
    args = a.get("args", "")
    if not re.match(r"^[A-Za-z0-9_ .=-]{0,80}$", args):
        raise ToolError("invalid args")
    # Run on a terminal so output arrives line by line, stop it after `secs`.
    cmd = ("cd /data/ghostboard/run 2>/dev/null || mkdir -p /data/ghostboard/run && cd /data/ghostboard/run; "
           "/data/ghostboard/samples/%s %s & p=$!; sleep %d; kill $p 2>/dev/null; sleep 0.3; kill -9 $p 2>/dev/null; true"
           % (prog, args, secs))
    r = subprocess.run([GHOST, "tty", cmd], capture_output=True, text=True, timeout=secs + 30, stdin=subprocess.DEVNULL)
    out = r.stdout.replace("\r\n", "\n")
    return out[-6000:] or "(the program printed nothing)"


def t_install_program(a):
    """Copy a QNX binary built on the host (qcc) to the target's program directory."""
    path = os.path.abspath(a["path"])
    if not path.startswith(ROOT + os.sep) or not os.path.isfile(path):
        raise ToolError("path must be a file inside the repository")
    name = safe(a.get("name") or os.path.basename(path), "name")
    ghost("sh", "rm -f /data/ghostboard/samples/%s" % name)
    key = os.path.join(ROOT, ".dev", "id_ed25519")
    r = subprocess.run(["scp", "-O", "-q", "-i", key, "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
                        "-o", "LogLevel=ERROR", "-P", os.environ.get("GHOST_SSH_PORT", "2222"), path,
                        "root@127.0.0.1:/data/ghostboard/samples/%s" % name], capture_output=True, text=True, timeout=60)
    if r.returncode:
        raise ToolError(r.stderr.strip() or "copy failed")
    return "installed as /data/ghostboard/samples/%s" % name


def t_run_campaign(a):
    words = [safe(w, "program") for w in a.get("programs", [])]
    r = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "chaos", "campaign.py"), *words],
                       capture_output=True, text=True, timeout=1800, stdin=subprocess.DEVNULL)
    return (r.stdout + r.stderr)[-8000:]


def obj(props, required=()):
    return {"type": "object", "properties": props, "required": list(required), "additionalProperties": False}


S = {"type": "string"}
TOOLS = [
    ("list_boards", "List the board files and the QNX programs installed on the target.", obj({}), t_list_boards),
    ("start_board", "Start GhostBoard on the QNX target with a board file (the virtual parts and their wiring).",
     obj({"board": S}, ["board"]), t_start_board),
    ("board_state", "Show every virtual part: its bus address or pins, its state, and any injected fault.", obj({}), t_board_state),
    ("set_input", "Change what a virtual part senses, e.g. part=climate key=temp value=31.5, or press a button.",
     obj({"part": S, "key": S, "value": {"type": "number"}}, ["part", "key", "value"]), t_set_input),
    ("inject_fault", "Break a part on purpose: unplugged, nack (loose wire), bitflip (noise), stuck (frozen), glitch (noisy input), or none.",
     obj({"part": S, "fault": {"type": "string", "enum": FAULTS}, "rate": {"type": "number", "minimum": 0, "maximum": 1},
          "seed": {"type": "integer", "minimum": 1}}, ["part", "fault"]), t_inject_fault),
    ("read_bus_log", "Read the latest I2C/SPI transfers and part events, as the virtual hardware saw them.",
     obj({"last": {"type": "integer", "minimum": 1, "maximum": 200}}), t_read_bus_log),
    ("run_program", "Run a program installed on the QNX target for some seconds and return what it printed.",
     obj({"program": S, "seconds": {"type": "integer", "minimum": 1, "maximum": 60}, "args": S}, ["program"]), t_run_program),
    ("install_program", "Copy a QNX binary you built in the repository (with qcc) to the target, so run_program can run it.",
     obj({"path": S, "name": S}, ["path"]), t_install_program),
    ("run_campaign", "Run the fault-injection campaign for programs whose name contains the given words; returns the grades.",
     obj({"programs": {"type": "array", "items": S}}), t_run_campaign),
]


def handle(msg):
    method, mid = msg.get("method"), msg.get("id")
    if method == "initialize":
        return {"protocolVersion": msg.get("params", {}).get("protocolVersion", "2025-06-18"),
                "capabilities": {"tools": {}},
                "serverInfo": {"name": "ghostboard", "version": "1.0"},
                "instructions": "GhostBoard is virtual Raspberry Pi hardware for QNX 8.0. Start a board, run QNX programs "
                                "against it, change sensor inputs, inject faults, and read the bus log."}
    if method == "ping":
        return {}
    if method == "tools/list":
        return {"tools": [{"name": n, "description": d, "inputSchema": s} for n, d, s, _ in TOOLS]}
    if method == "tools/call":
        p = msg.get("params", {})
        fn = {n: f for n, _, _, f in TOOLS}.get(p.get("name"))
        if not fn:
            raise LookupError("unknown tool %r" % p.get("name"))
        try:
            text, err = fn(p.get("arguments") or {}), False
        except (ToolError, KeyError, ValueError, subprocess.TimeoutExpired) as e:
            text, err = "error: %s" % e, True
        return {"content": [{"type": "text", "text": text}], "isError": err}
    if mid is None:
        return None             # a notification
    raise LookupError("unknown method %r" % method)


def main():
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            continue
        try:
            result = handle(msg)
            if msg.get("id") is None:
                continue
            reply = {"jsonrpc": "2.0", "id": msg["id"], "result": result}
        except LookupError as e:
            if msg.get("id") is None:
                continue
            reply = {"jsonrpc": "2.0", "id": msg["id"], "error": {"code": -32601, "message": str(e)}}
        sys.stdout.write(json.dumps(reply) + "\n")
        sys.stdout.flush()


if __name__ == "__main__":
    main()
