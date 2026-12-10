#!/usr/bin/env python3
"""Subtitles for the demo video, from tools/video/voiceover.txt and the timeline
that tools/video/build.sh writes (build/video/timeline.txt).

    tools/video/subs.py

Writes build/video/teleprompter.srt (the lines as they are said, to read from
while recording) and build/video/captions.srt (the same, spelled normally, to
upload to YouTube as captions), and prints the words per second of each block.

SPDX-License-Identifier: Apache-2.0
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "build", "video")
LEAD = 0.4          # a block starts this long into its segment
GAP = 0.25          # and ends this long before the next block
MAX_CUE = 86        # characters per subtitle


def timeline():
    segs, end = [], None
    for line in open(os.path.join(OUT, "timeline.txt")):
        m = re.match(r"\s*([\d.]+)\s+(card|replay)\s+(\S+) \(([\d.]+)s\)", line)
        if m:
            segs.append((float(m.group(1)), m.group(3), float(m.group(4))))
        elif line.strip().endswith("end"):
            end = float(line.split()[0])
    return segs, end


def blocks():
    out, name = {}, None
    for line in open(os.path.join(ROOT, "tools", "video", "voiceover.txt")):
        line = line.strip()
        if line.startswith("#") or not line:
            continue
        if line.startswith("== "):
            name = line[3:].strip()
            out[name] = ""
        elif name:
            out[name] = (out[name] + " " + line).strip()
    return out


def cues(text):
    """Split a block into subtitles of at most MAX_CUE characters, at sentence or clause ends."""
    parts = re.findall(r"[^.,:;?!]+[.,:;?!]?", text)
    res, cur = [], ""
    for p in parts:
        p = p.strip()
        if cur and len(cur) + 1 + len(p) > MAX_CUE:
            res.append(cur)
            cur = p
        else:
            cur = (cur + " " + p).strip()
    if cur:
        res.append(cur)
    return res


def stamp(t):
    ms = int(round(t * 1000))
    return "%02d:%02d:%02d,%03d" % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60, ms % 1000)


def clean(text):
    text = text.replace("Q-N-X eight", "QNX 8").replace("Q-N-X", "QNX")
    return text


def main():
    segs, end = timeline()
    start_of = {name: t for t, name, _ in segs}
    said = blocks()
    order = [name for _, name, _ in segs if name in said]
    missing = [n for n in said if n not in start_of]
    if missing:
        sys.exit("voiceover.txt names segments that build.sh does not have: %s" % ", ".join(missing))
    tele, cap, n = [], [], 0
    for i, name in enumerate(order):
        t0 = start_of[name] + LEAD
        t1 = (start_of[order[i + 1]] if i + 1 < len(order) else end) - GAP
        text = said[name]
        words = len(text.split())
        print("%-18s %5.1f-%5.1f s  %2d words  %.1f words/s%s" % (
            name, t0, t1, words, words / (t1 - t0), "  (fast)" if words / (t1 - t0) > 2.6 else ""))
        parts = cues(text)
        total = sum(len(p) for p in parts)
        t = t0
        for p in parts:
            d = (t1 - t0) * len(p) / total
            n += 1
            tele.append("%d\n%s --> %s\n%s\n" % (n, stamp(t), stamp(t + d - 0.05), p))
            cap.append("%d\n%s --> %s\n%s\n" % (n, stamp(t), stamp(t + d - 0.05), clean(p)))
            t += d
    open(os.path.join(OUT, "teleprompter.srt"), "w").write("\n".join(tele))
    open(os.path.join(OUT, "captions.srt"), "w").write("\n".join(cap))
    print("wrote build/video/teleprompter.srt and build/video/captions.srt")


if __name__ == "__main__":
    main()
