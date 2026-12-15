#!/usr/bin/env python3
"""Say the film's narration with an open voice model, and time every word.

    ~/.cache/ghostboard-tts/venv/bin/python tools/video/toon/voice.py [voice] [speed]

Reads tools/video/toon/script.txt and writes, in build/video/toon/voice/:
    <scene>.wav     one line per scene, 24 kHz mono
    voice.json      each line's length and when each of its words is said

The voice is Kokoro-82M (Apache-2.0), in the ONNX build that also returns how
long each phoneme lasts (onnx-community/Kokoro-82M-v1.0-ONNX-timestamped), so
the captions and the animations can follow the voice word by word. Text goes
to phonemes with espeak-ng, through the kokoro-onnx package. The model files
are looked for in ~/.cache/ghostboard-tts (model.onnx and <voice>.bin), or
GB_TTS.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import re
import sys

import numpy as np
import onnxruntime as ort
import soundfile as sf
from kokoro_onnx.tokenizer import Tokenizer

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
MODELS = os.environ.get("GB_TTS", os.path.expanduser("~/.cache/ghostboard-tts"))
OUT = os.environ.get("VOICE_OUT", os.path.join(ROOT, "build/video/toon/voice"))
VOICE = sys.argv[1] if len(sys.argv) > 1 else "af_heart"
SPEED = float(sys.argv[2]) if len(sys.argv) > 2 else 1.0
RATE = 24000
RUBBERBAND = b"rubberband" in __import__("subprocess").run(["ffmpeg", "-hide_banner", "-filters"], capture_output=True).stdout
GAP = 0.28          # seconds between sentences

# How a caption word is said, where espeak would get it wrong.
SAY = {
    "QNX": "Q N X", "QNX's": "Q N X's", "I2C": "I two C", "8.0": "eight", "8": "eight",
    "31": "thirty-one", "12": "twelve", "4": "four", "30-degree": "thirty-degree",
    "GhostBoard": "Ghostboard", "GhostBoard's": "Ghostboard's",
    "QEMU": "Q E M U", "i2c-bcm2711": "I two C B C M twenty-seven eleven", "ISO": "I S O", "26262": "two six two six two",
}


def blocks():
    out, cur = {}, None
    for line in open(os.path.join(ROOT, "tools/video/toon/script.txt"), encoding="utf-8"):
        if line.startswith("#"):
            continue
        if line.startswith("=="):
            cur = line[2:].strip()
            out[cur] = ""
        elif cur and line.strip():
            out[cur] += line.strip() + " "
    return {k: v.strip() for k, v in out.items()}


def spoken(word):
    """The caption word as it is said: the SAY form, punctuation kept."""
    m = re.match(r"^(.*?)([,.:;!?]*)$", word)
    core, punct = m.group(1), m.group(2)
    return SAY.get(core, core) + punct


tok = Tokenizer()
sess = ort.InferenceSession(os.path.join(MODELS, "model.onnx"), providers=["CPUExecutionProvider"])
style = np.fromfile(os.path.join(MODELS, VOICE + ".bin"), dtype=np.float32).reshape(-1, 1, 256)


def phon(text):
    return tok.phonemize(text, "en-us").strip()


def sentence(words):
    """Audio for one sentence, and (start, end) in seconds of each caption word."""
    ph = phon(" ".join(spoken(w) for w in words))
    chunks = ph.split()
    # How many phoneme words each caption word turns into, said on its own.
    counts = [max(1, len(phon(spoken(w)).split())) for w in words]
    ids, spans = [0], []
    for i, c in enumerate(chunks):
        a = len(ids)
        ids += tok.tokenize(c, limit=None)
        core = len(tok.tokenize(c.rstrip(",.:;!?"), limit=None))   # the word without its pause
        spans.append((a, a + max(1, core)))
        if i < len(chunks) - 1:
            ids += tok.tokenize(" ", limit=None)
    ids.append(0)
    n = len(ids) - 2
    wav, dur = sess.run(None, {"input_ids": np.array([ids], dtype=np.int64),
                               "style": style[min(n, len(style) - 1)], "speed": np.array([1.0], dtype=np.float32)})
    wav, dur = wav[0], dur[0].astype(float)
    edge = np.concatenate([[0], np.cumsum(dur)]) * (len(wav) / dur.sum()) / RATE   # token i runs edge[i]..edge[i+1]
    if sum(counts) == len(chunks):
        times, k = [], 0
        for c in counts:
            times.append((edge[spans[k][0]], edge[spans[k + c - 1][1]]))
            k += c
    else:
        # The sentence split differently from the words on their own: share
        # its phonemes out by each word's own phoneme count.
        lens = np.array([max(1, len(tok.tokenize(phon(spoken(w)), limit=None))) for w in words], dtype=float)
        a, b = spans[0][0], spans[-1][1]
        cut = np.rint(a + (b - a) * np.concatenate([[0], np.cumsum(lens)]) / lens.sum()).astype(int)
        times = [(edge[cut[i]], edge[max(cut[i] + 1, cut[i + 1])]) for i in range(len(words))]
    return wav, times


def tempo(y, k):
    import subprocess
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        a, b = os.path.join(d, "a.wav"), os.path.join(d, "b.wav")
        sf.write(a, y, RATE)
        filt = f"rubberband=tempo={k}:pitchq=quality" if RUBBERBAND else f"atempo={k}"
        subprocess.run(["ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", a, "-af", filt, b], check=True)
        return sf.read(b, dtype="float32")[0]


def main():
    os.makedirs(OUT, exist_ok=True)
    meta = {"voice": VOICE, "speed": SPEED, "lines": {}}
    for name, text in blocks().items():
        audio, words, t = [], [], 0.0
        for s in re.split(r"(?<=[.!?])\s+", text):
            ws = s.split()
            wav, times = sentence(ws)
            # Trim the model's silence at the ends of the sentence to 60 ms.
            loud = np.nonzero(np.abs(wav) > 0.01)[0]
            a = max(0, loud[0] - int(0.06 * RATE)) if len(loud) else 0
            b = min(len(wav), loud[-1] + int(0.06 * RATE)) if len(loud) else len(wav)
            wav = wav[a:b]
            for w, (s0, s1) in zip(ws, times):
                c = lambda x: round(t + min(len(wav) / RATE, max(0, x - a / RATE)), 3)
                words.append({"w": w, "t0": c(s0), "t1": c(s1)})
            audio.append(wav)
            t += len(wav) / RATE
            audio.append(np.zeros(int(GAP * RATE), dtype=np.float32))
            t += GAP
        y = np.concatenate(audio[:-1])
        if SPEED != 1.0:
            # This export of the model ignores its speed input: speed the line up
            # afterwards, keeping the pitch, and the word times with it.
            y = tempo(y, SPEED)
            for x in words:
                x["t0"], x["t1"] = round(x["t0"] / SPEED, 3), round(x["t1"] / SPEED, 3)
        sf.write(os.path.join(OUT, name + ".wav"), y, RATE)
        meta["lines"][name] = {"text": text, "dur": round(len(y) / RATE, 3), "words": words}
        print(f"{name:10s} {len(y) / RATE:5.1f} s  {len(words):3d} words")
    json.dump(meta, open(os.path.join(OUT, "voice.json"), "w"), indent=1)
    print("total", round(sum(l["dur"] for l in meta["lines"].values()), 1), "s of voice")


main()
