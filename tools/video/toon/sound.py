#!/usr/bin/env python3
"""The film's sound: the narration, sound effects and music, all made here.

    python3 tools/video/toon/sound.py <timeline.json> <out.wav>

timeline.json comes from toon.html (gbRender.timeline()): when each scene
starts, when its line is said, and its sound cues. The narration is
build/video/toon/voice/<scene>.wav (voice.py). The effects and the music are
synthesised below from sine waves and noise, so there is nothing to license:
a soft electric-piano groove (Fmaj7, Em7, Dm7, Cmaj7) whose four-bar intro
ends exactly when the title appears, and which ducks under the voice.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import sys

import numpy as np
import soundfile as sf
from scipy.signal import butter, resample_poly, sosfilt

SR = 48000
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
rng = np.random.default_rng(7)


def t_(d):
    return np.arange(int(d * SR)) / SR


def lp(x, f, order=2):
    return sosfilt(butter(order, f, "low", fs=SR, output="sos"), x)


def hp(x, f, order=2):
    return sosfilt(butter(order, f, "high", fs=SR, output="sos"), x)


def bp(x, lo, hi, order=2):
    return sosfilt(butter(order, [lo, hi], "band", fs=SR, output="sos"), x)


def env(n, a=.005, r=.05):
    """Attack and release ramps over n samples."""
    e = np.ones(n)
    na, nr = min(n, int(a * SR)), min(n, int(r * SR))
    if na: e[:na] = np.linspace(0, 1, na)
    if nr: e[-nr:] *= np.linspace(1, 0, nr)
    return e


def norm(x, peak=.9):
    m = np.max(np.abs(x)) or 1
    return x / m * peak


# ------------------------------------------------------------------ effects
def sfx_pop():
    t = t_(.12); f = 900 * np.exp(-t * 28) + 260
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 34)
    return norm(x + .3 * hp(rng.standard_normal(len(t)), 2000) * np.exp(-t * 200), .8)


def sfx_tick():
    t = t_(.05)
    return norm(np.sin(2 * np.pi * 2600 * t) * np.exp(-t * 120) + .4 * np.sin(2 * np.pi * 5200 * t) * np.exp(-t * 200), .5)


def sfx_click():
    t = t_(.09)
    x = .6 * lp(rng.standard_normal(len(t)), 3000) * np.exp(-t * 160) + np.sin(2 * np.pi * 140 * t) * np.exp(-t * 50)
    return norm(x, .8)


def sfx_whoosh():
    t = t_(.55); n = rng.standard_normal(len(t))
    shape = np.sin(np.pi * np.clip(t / .55, 0, 1)) ** 2
    lo = bp(n, 300, 1400) * shape; hi = bp(n, 1500, 5000) * shape ** 3
    return norm(lo + .5 * hi, .6)


def sfx_stamp():
    t = t_(.35)
    thump = np.sin(2 * np.pi * np.cumsum(90 * np.exp(-t * 9) + 45) / SR) * np.exp(-t * 16)
    slap = lp(rng.standard_normal(len(t)), 2500) * np.exp(-t * 45)
    return norm(thump + .7 * slap, .95)


def sfx_boing():
    t = t_(.7); f = 220 + 160 * np.exp(-t * 4) * np.sin(2 * np.pi * 9 * t)
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 4.5)
    return norm(x, .55)


def sfx_whir():
    t = t_(4.6); f = 140 + 300 * (1 - np.exp(-t * 2.2))
    ph = 2 * np.pi * np.cumsum(f) / SR
    x = sum(np.sin(k * ph) / k for k in range(1, 7))
    rattle = bp(rng.standard_normal(len(t)), 800, 3000) * (.5 + .5 * np.sin(ph * 3))
    y = lp(x, 2200) + .25 * rattle
    y *= np.clip(t / .3, 0, 1) * np.clip((4.6 - t) / 1.2, 0, 1)
    return norm(y, .45)


def sfx_shimmer():
    out = np.zeros(int(1.1 * SR))
    for i, m in enumerate([84, 88, 91, 96, 100]):
        t = t_(.8); f = 440 * 2 ** ((m - 69) / 12)
        x = (np.sin(2 * np.pi * f * t) + .3 * np.sin(4 * np.pi * f * t)) * np.exp(-t * 6)
        a = int(i * .06 * SR); out[a:a + len(x)] += x
    return norm(out, .4)


def sfx_zap():
    t = t_(.5); f = 1400 * np.exp(-t * 7) + 90
    saw = 2 * ((np.cumsum(f) / SR) % 1) - 1
    buzz = saw * (np.sign(np.sin(2 * np.pi * 60 * t)) * .5 + .5)
    crack = hp(rng.standard_normal(len(t)), 1500) * (rng.random(len(t)) > .7)
    x = (lp(buzz, 4000) + .6 * crack) * np.exp(-t * 6)
    return norm(x, .85)


def sfx_thunder():
    t = t_(2.2); n = rng.standard_normal(len(t))
    x = lp(n, 220, 4) * (np.clip(t / .08, 0, 1) * np.exp(-t * 1.6)) * (1 + .6 * lp(rng.standard_normal(len(t)), 6))
    return norm(x, .8)


def sfx_flip():
    out = np.zeros(int(.6 * SR))
    for i in range(5):
        t = t_(.05); x = bp(rng.standard_normal(len(t)), 1500, 6000) * np.exp(-t * 80)
        a = int(i * .1 * SR); out[a:a + len(x)] += x
    return norm(out, .4)


def sfx_ding():
    t = t_(1.4)
    x = np.sin(2 * np.pi * 1318.5 * t) * np.exp(-t * 3) + .4 * np.sin(2 * np.pi * 2637 * t) * np.exp(-t * 5) + .2 * np.sin(2 * np.pi * 3955 * t) * np.exp(-t * 8)
    return norm(x, .45)


SFX = {k[4:]: v() for k, v in dict(globals()).items() if k.startswith("sfx_")}


# ------------------------------------------------------------------ music
def midi(m):
    return 440 * 2 ** ((m - 69) / 12)


def epiano(f, d, vel):
    t = t_(d + .5)
    idx = 1.6 * np.exp(-t * 5) + .2
    x = sum(np.sin(2 * np.pi * ff * t + idx * np.sin(2 * np.pi * ff * t)) for ff in (f, f * 1.0025)) / 2
    x += .12 * np.sin(2 * np.pi * f * 4.02 * t) * np.exp(-t * 14)
    e = np.exp(-t * 1.5) * np.clip(t / .004, 0, 1) * np.clip((d + .5 - t) / .5, 0, 1)
    return x * e * vel


def bass(f, d, vel):
    t = t_(d + .08)
    x = np.sin(2 * np.pi * f * t) + .25 * np.sin(4 * np.pi * f * t) + .1 * np.sin(6 * np.pi * f * t)
    return np.tanh(1.6 * x) * np.clip(t / .006, 0, 1) * np.exp(-t * 1.2) * np.clip((d + .08 - t) / .08, 0, 1) * vel


def kick():
    t = t_(.32); f = 110 * np.exp(-t * 22) + 44
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 9)


def clap():
    t = t_(.22); n = bp(rng.standard_normal(len(t)), 900, 4500)
    e = np.exp(-t * 26) + .5 * np.exp(-((t - .012) ** 2) / 1e-5) + .4 * np.exp(-((t - .024) ** 2) / 1e-5)
    return n * e * .7


def hat(open_=False):
    t = t_(.3 if open_ else .05)
    return hp(rng.standard_normal(len(t)), 7000) * np.exp(-t * (14 if open_ else 90)) * .35


def music(total, intro):
    out = np.zeros((int((total + 4) * SR), 2))
    bar = intro / 4                      # four bars of intro: the groove lands on the title
    beat = bar / 4
    chords = [([53, 57, 60, 64], 41), ([52, 55, 59, 62], 40), ([50, 53, 57, 60], 38), ([48, 52, 55, 59], 36)]
    K, CL, H, HO = kick(), clap(), hat(), hat(True)

    def put(x, at, gain=1., pan=0.):
        a = int(at * SR)
        if a >= len(out): return
        x = x[:len(out) - a]
        out[a:a + len(x), 0] += x * gain * (1 - pan) ** .5
        out[a:a + len(x), 1] += x * gain * (1 + pan) ** .5

    nbars = int(total / bar) + 1
    for b in range(nbars):
        t0 = b * bar
        notes, root = chords[b % 4]
        last = t0 >= total - 3.5
        full = intro - .01 <= t0 and not last
        # Electric piano: a stab on 1, a push on the "and" of 2, a light touch on 4.
        for at, d, v in ((0, 1.3, .9), (1.5, .9, .65), (3, .6, .45)) if not last else ((0, 3.2, .9),):
            for i, m in enumerate(notes):
                put(epiano(midi(m), d * beat, v * (.75 + .08 * i)), t0 + at * beat + i * .006, .16, -.25 + i * .15)
        if last:
            put(bass(midi(41), 3.0, .9), t0, .3)
            break
        if full:
            for at, d, m in ((0, 1.4, root), (2, .4, root), (2.5, .4, root + 12), (3.5, .3, root + 7)):
                put(bass(midi(m), d * beat, 1), t0 + at * beat, .32)
            for at in (0, 2, 2.75):
                put(K, t0 + at * beat, .5)
            for at in (1, 3):
                put(CL, t0 + at * beat, .2, .1)
        for i in range(8):                # hats on the eighths, swung
            at = t0 + (i * .5 + (.06 if i % 2 else 0)) * beat
            if full or b >= 2:
                put(HO if (i == 7 and b % 2) else H, at, .22 if full else .14, .4)
    # A soft pad under it all, for warmth.
    pad = np.zeros(len(out))
    for b in range(nbars):
        notes, _ = chords[b % 4]
        t = t_(bar + .6)
        x = sum(np.sin(2 * np.pi * midi(m + 12) * t) + .3 * np.sin(2 * np.pi * midi(m + 12) * 1.004 * t) for m in notes)
        x *= np.clip(t / .5, 0, 1) * np.clip((bar + .6 - t) / .6, 0, 1)
        a = int(b * bar * SR)
        pad[a:a + len(x)] += x[:max(0, len(pad) - a)]
    pad = lp(pad, 1800) * .018
    out[:, 0] += pad; out[:, 1] += pad
    # The intro is muffled; it opens up on the title.
    tt = np.arange(len(out)) / SR
    muff = np.stack([lp(out[:, c], 900) for c in (0, 1)], 1)
    k = np.clip((tt - intro + .6) / .6, 0, 1)[:, None]
    out = muff * (1 - k) + out * k
    return out[:int(total * SR)]


def main():
    tl = json.load(open(sys.argv[1]))
    total = tl["total"]
    n = int(total * SR)
    voice = np.zeros(n)
    for sc in tl["scenes"]:
        p = os.path.join(ROOT, "build/video/toon/voice", sc["name"] + ".wav")
        if not os.path.exists(p): continue
        v, r = sf.read(p)
        v = resample_poly(v, SR, r)
        a = int(sc["voice"] * SR)
        voice[a:a + len(v)] += v[:max(0, n - a)]
    voice = hp(voice, 70)
    voice = norm(voice, .9)
    fx = np.zeros((n, 2))
    for sc in tl["scenes"]:
        for at, name, gain in sc["sfx"]:
            x = SFX[name]; a = int(at * SR)
            if a < 0 or a >= n: continue
            x = x[:n - a] * gain * .28
            fx[a:a + len(x), 0] += x; fx[a:a + len(x), 1] += x
    title = next(s for s in tl["scenes"] if s["name"] == "title")["start"] + .3
    mus = music(total, title)
    mus = mus / (np.sqrt(np.mean(mus ** 2)) or 1) * .036          # a bed, well under the voice
    # Duck the music under the voice: fast down, slow back up.
    lvl = np.sqrt(np.maximum(lp(voice ** 2, 8), 0))
    duck = 1 - .6 * np.clip(lvl / (np.percentile(lvl[lvl > 1e-3], 60) if np.any(lvl > 1e-3) else 1), 0, 1)
    duck = lp(duck, 3)
    mus *= duck[:, None]
    # Fade the music out with the last scene.
    tt = np.arange(n) / SR
    mus *= np.clip((total - tt) / 2.5, 0, 1)[:, None]
    mix = mus + fx + np.stack([voice, voice], 1) * .8
    if os.environ.get("GB_STEMS"):         # each part on its own, to check the balance
        for k, v in (("music", mus), ("fx", fx), ("voice", np.stack([voice, voice], 1) * .8)):
            sf.write(sys.argv[2].replace(".wav", f"-{k}.wav"), v.astype(np.float32), SR, subtype="FLOAT")
    mix = np.tanh(mix * 1.1) / 1.1
    sf.write(sys.argv[2], mix.astype(np.float32), SR, subtype="FLOAT")
    print(f"wrote {sys.argv[2]}: {total:.1f} s; music in at the title ({title:.2f} s, bar {title / 4:.3f} s)")


main()
