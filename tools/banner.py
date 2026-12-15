#!/usr/bin/env python3
"""Draw the README banner, in a light and a dark version: the film's ghost, the name,
one line and four facts.

    tools/banner.py    # writes docs/media/banner.svg and banner-dark.svg

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import os
def ghost(ink, fill, pink):
    INK = f'stroke="{ink}" stroke-linejoin="round" stroke-linecap="round"'
    pins = "".join(f'<rect x="{-62 + i*16}" y="-150" width="9" height="20" rx="2" fill="#f3c443" {INK} stroke-width="2.5"/>' for i in range(8))
    def eye(x, y, r=26):
        return (f'<ellipse cx="{x}" cy="{y}" rx="{r}" ry="{r*1.12:.1f}" fill="#fff" {INK} stroke-width="5"/>'
                f'<circle cx="{x}" cy="{y + r*.1:.1f}" r="{r*.52:.1f}" fill="{ink}"/><circle cx="{x - r*.2:.1f}" cy="{y - r*.15:.1f}" r="{r*.17:.1f}" fill="#fff"/>')
    return (f'<path d="M-110 50 V-30 C-110 -100 -60 -140 0 -140 C60 -140 110 -100 110 -30 V70 q-18 34 -37 0 q-18 -30 -36 0 q-19 34 -37 0 q-18 -30 -37 0 q-18 34 -36 0 q-19 -30 -37 0 Z" fill="{fill}" {INK} stroke-width="7"/>'
            f'<rect x="-72" y="-138" width="144" height="16" rx="4" fill="{ink}"/>{pins}'
            f'{eye(-35, -40)}{eye(35, -40)}'
            f'<ellipse cx="-64" cy="2" rx="16" ry="9" fill="{pink}" opacity=".55"/><ellipse cx="64" cy="2" rx="16" ry="9" fill="{pink}" opacity=".55"/>'
            f'<path d="M-14 8 Q0 19 14 8" fill="none" {INK} stroke-width="5"/>')
def banner(dark):
    bg, ink, text, sub, chipbg, chipfg, accent = (
        ("#1b1f3d", "#23284f", "#fbf6ea", "#c9cde6", "#2a2f5c", "#fbf6ea", "#7fd1c4") if dark else
        ("#f3ead7", "#23284f", "#23284f", "#4a4f78", "#fbf6ea", "#23284f", "#2a9d8f"))
    font = "font-family=\"'Segoe UI', Helvetica, Arial, sans-serif\""
    facts = [("31 / 31", "QNX samples, unmodified"), ("2", "QNX Pi 4 drivers, unchanged"),
             ("17", "defects found, fixes sent"), ("8 + 3", "pull requests + issues to QNX")]
    x0, w, gap = 330, 222, 14
    chips = ""
    for i, (big, small) in enumerate(facts):
        x = x0 + i * (w + gap)
        chips += (f'<rect x="{x}" y="218" width="{w}" height="74" rx="12" fill="{chipbg}" stroke="{ink if not dark else "#3a4075"}" stroke-width="2"/>'
                  f'<text x="{x + 16}" y="252" {font} font-size="28" font-weight="700" fill="{accent}">{big}</text>'
                  f'<text x="{x + 16}" y="278" {font} font-size="14.5" fill="{chipfg}">{small}</text>')
    title = "GhostBoard: virtual Raspberry Pi hardware for QNX 8.0. QNX's 31 hardware samples and its own Pi 4 I2C and SPI drivers run unchanged; 17 defects found, 8 pull requests and 3 issues sent to QNX."
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1280 320" width="1280" height="320" role="img" aria-label="{title}">
<title>{title}</title>
<rect width="1280" height="320" rx="18" fill="{bg}"/>
<g transform="translate(160 178) scale(.86)">{ghost(ink, "#e4f4ec", "#e8608f")}</g>
<text x="330" y="104" {font} font-size="62" font-weight="700" fill="{text}">GhostBoard</text>
<text x="330" y="146" {font} font-size="24" fill="{text}">Virtual Raspberry Pi hardware for QNX 8.0, down to the Pi's own</text>
<text x="330" y="178" {font} font-size="24" fill="{text}">I2C and SPI controllers. Every part can fail on command.</text>
{chips}
</svg>
'''
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "media")
for name, dark in (("banner.svg", False), ("banner-dark.svg", True)):
    with open(os.path.join(OUT, name), "w", encoding="utf-8") as f:
        f.write(banner(dark))
