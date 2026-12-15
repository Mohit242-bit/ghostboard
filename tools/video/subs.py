#!/usr/bin/env python3
"""Captions for the demo video, from tools/video/voiceover.txt and the timeline
that tools/video/build.sh writes (build/video/timeline.txt).

    tools/video/subs.py                    timed from the script (for the teleprompter)
    tools/video/subs.py <durations.txt>    timed from the recorded lines (mix.sh does this)

Writes, in build/video/:
  teleprompter.srt, teleprompter.ass   the lines as they are said (Q-N-X); not
                                       when timed from recordings
  captions.srt, captions.ass           the same, spelled normally (QNX)
The .ass files are burned into the video by build.sh and mix.sh: one line of
small white text in the strip below the picture, like film subtitles, so they
never cover anything. The .srt files are for YouTube, if you upload a version
without burned-in captions.

Without recordings, each block is spread over its slot: from 0.4 s into its
segment to just before the next block. With recordings, each block lasts as
long as its cleaned recording, and if mix.sh also wrote pauses.txt (the pauses
in each recording), every caption changes at the pause nearest to where its
share of the characters would put it, so it changes as the next phrase starts.
Prints the words per second of each block, and warns when a recording would
run into the next one.

With GB_SUBS_FILL=1, a block with no recording yet is still captioned, in
orange and timed from the script, so a preview shows the lines left to record.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "build", "video")
LEAD = 0.4          # a block starts this long into its segment (as in mix.sh)
GAP = 0.25          # and should end this long before the next block
MAX_CUE = 64        # characters per caption: one line in the strip
FAST = 2.6          # words per second above which a block is flagged
SNAP = 1.2          # a caption change moves to a pause at most this far away (s)
LINGER = 0.3        # the last caption of a recorded block stays this much longer
MIN_CUE = 0.8       # a caption shorter than this (s) joins the one before or after

# 1920x1080; the picture ends at y=1000 (build.sh), captions sit in the strip below.
ASS_HEAD = """[Script Info]
ScriptType: v4.00+
PlayResX: 1920
PlayResY: 1080
WrapStyle: 2
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Default,Noto Sans Medium,34,&H00F4F4F4,&H000000FF,&H00000000,&H00000000,0,0,0,0,100,100,0,0,1,1.6,0,2,80,80,19,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""


def timeline():
    segs, end = [], None
    for line in open(os.path.join(OUT, "timeline.txt")):
        m = re.match(r"\s*([\d.]+)\s+(card|replay|clip)\s+(\S+) \(([\d.]+)s\)", line)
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


def split_long(text):
    """Split a clause longer than MAX_CUE at the space nearest its middle, recursively."""
    if len(text) <= MAX_CUE:
        return [text]
    mid = len(text) // 2
    spaces = [i for i, c in enumerate(text) if c == " "]
    cut = min(spaces, key=lambda i: abs(i - mid))
    return split_long(text[:cut]) + split_long(text[cut + 1:])


def cues(text):
    """Split a block into captions of at most MAX_CUE characters: one per
    sentence, and long sentences at clause ends (then at the middle space)."""
    res = []
    for sentence in re.findall(r"[^.?!]+[.?!]?", text):
        sentence = sentence.strip()
        if len(sentence) <= MAX_CUE:
            res.append(sentence)
            continue
        cur = ""
        for p in re.findall(r"[^,:;]+[,:;]?", sentence):
            for q in split_long(p.strip()):
                if cur and len(cur) + 1 + len(q) > MAX_CUE:
                    res.append(cur)
                    cur = q
                else:
                    cur = (cur + " " + q).strip()
        if cur:
            res.append(cur)
    return [r for r in res if r]


def snap(bounds, pauses):
    """Move each caption change (seconds into a recording) to the end of a
    nearby pause, preferring longer pauses, keeping the order and at least
    0.6 s per caption. A change with no pause within SNAP s stays where it is."""
    out, last = [], 0.0
    for b in bounds:
        best, score = None, None
        for ps, pe in pauses:
            if pe - 0.1 < last + 0.6:
                continue
            sc = abs((ps + pe) / 2 - b) - 1.5 * min(pe - ps, 0.6)
            if abs((ps + pe) / 2 - b) <= SNAP and (score is None or sc < score):
                best, score = pe - 0.1, sc
        t = max(best if best is not None else b, last + 0.6)
        out.append(t)
        last = t
    return out


def srt_time(t):
    ms = int(round(t * 1000))
    return "%02d:%02d:%02d,%03d" % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60, ms % 1000)


def ass_time(t):
    cs = int(round(t * 100))
    return "%d:%02d:%02d.%02d" % (cs // 360000, cs // 6000 % 60, cs // 100 % 60, cs % 100)


def spoken_to_written(text):
    return text.replace("Q-N-X eight", "QNX 8").replace("Q-N-X", "QNX").replace("L-E-D", "LED")


def main():
    durations, pauses = {}, {}
    if len(sys.argv) > 1:
        for line in open(sys.argv[1]):
            name, d = line.split()
            durations[name] = float(d)
        pfile = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "pauses.txt")
        if os.path.exists(pfile):
            for line in open(pfile):
                name, a, b = line.split()
                pauses.setdefault(name, []).append((float(a), float(b)))
    segs, end = timeline()
    start_of = {name: t for t, name, _ in segs}
    said = blocks()
    order = [name for _, name, _ in segs if name in said]
    for n in said:
        if n not in start_of:
            print("(%s is not in this cut, its line is left out)" % n)
    events = []                       # (t0, t1, spoken text)
    for i, name in enumerate(order):
        t0 = start_of[name] + LEAD
        slot_end = (start_of[order[i + 1]] if i + 1 < len(order) else end) - GAP
        todo = False
        if durations:
            if name not in durations:
                if not os.environ.get("GB_SUBS_FILL"):
                    print("%-18s no recording, no captions" % name)
                    continue
                print("%-18s no recording: its line is shown in orange, from the script" % name)
                todo = True
                t1 = slot_end
            else:
                t1 = t0 + durations[name]
        else:
            t1 = slot_end
        text = said[name]
        words = len(text.split())
        # The latest a line may end: before the next line starts, or the video ends.
        hard = start_of[order[i + 1]] + LEAD - 0.1 if i + 1 < len(order) else end - 0.05
        note = ""
        if t1 > hard:
            note = "  TOO LONG: %.1f s, at most %.1f s; say it faster" % (t1 - t0, hard - t0)
        elif t1 > slot_end + 0.05:
            note = "  (ends late, but does not overlap)"
        elif words / (t1 - t0) > FAST:
            note = "  (fast)"
        print("%-18s %6.1f-%6.1f s  %2d words  %.1f words/s%s" % (name, t0, t1, words, words / (t1 - t0), note))
        parts = cues(text)
        total = sum(len(p) for p in parts)
        # Where each caption changes, in seconds from t0: by share of characters,
        # then (for a recording) moved to the pause where the next phrase starts.
        cuts, acc = [], 0
        for p in parts[:-1]:
            acc += len(p)
            cuts.append((t1 - t0) * acc / total)
        if name in pauses:
            cuts = snap(cuts, pauses[name])
        edges = [0.0] + cuts + [t1 - t0]
        # A caption too short to read joins its neighbour, if both fit on one line.
        k = 0
        while len(parts) > 1 and k < len(parts):
            if edges[k + 1] - edges[k] >= MIN_CUE:
                k += 1
                continue
            if k > 0 and len(parts[k - 1]) + 1 + len(parts[k]) <= MAX_CUE:
                parts[k - 1:k + 1] = [parts[k - 1] + " " + parts[k]]
                del edges[k]
                k -= 1
            elif k + 1 < len(parts) and len(parts[k]) + 1 + len(parts[k + 1]) <= MAX_CUE:
                parts[k:k + 2] = [parts[k] + " " + parts[k + 1]]
                del edges[k + 1]
            else:
                k += 1
        for k, p in enumerate(parts):
            a, b = t0 + edges[k], t0 + edges[k + 1] - 0.05
            if durations and k == len(parts) - 1:
                b = min(b + LINGER, hard)
            events.append((a, b, ("{\\c&H57A6FF&}" if todo else "") + p))
    files = [("captions", spoken_to_written)]
    if not durations:                     # the teleprompter follows the script, not a take
        files.insert(0, ("teleprompter", lambda s: s))
    for name, fix in files:
        srt = ["%d\n%s --> %s\n%s\n" % (i + 1, srt_time(a), srt_time(b), fix(re.sub(r"\{[^}]*\}", "", p)))
               for i, (a, b, p) in enumerate(events)]
        open(os.path.join(OUT, name + ".srt"), "w").write("\n".join(srt))
        ass = ["Dialogue: 0,%s,%s,Default,,0,0,0,,%s" % (ass_time(a), ass_time(b), fix(p)) for a, b, p in events]
        open(os.path.join(OUT, name + ".ass"), "w").write(ASS_HEAD + "\n".join(ass) + "\n")
    print("wrote build/video/%s" % ", ".join(n + ".srt/.ass" for n, _ in files))


if __name__ == "__main__":
    main()
