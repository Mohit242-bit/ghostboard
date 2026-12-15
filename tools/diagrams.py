#!/usr/bin/env python3
"""Draw the README's diagrams as SVG, in a light and a dark version.

    tools/diagrams.py            # writes docs/media/*.svg
    tools/diagrams.py --png DIR  # also renders the light versions to PNG (needs google-chrome)

Every figure is built from the data below, so it can be redrawn when a number
changes. Colours: blue is QNX's code, orange is GhostBoard's, and the status
colours (green, yellow, orange, red) always come with a word, never alone.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import html
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "docs", "media")

SANS = "-apple-system,BlinkMacSystemFont,'Segoe UI','Noto Sans',Helvetica,Arial,sans-serif"
MONO = "ui-monospace,SFMono-Regular,'SF Mono',Menlo,Consolas,'Liberation Mono',monospace"

THEMES = {
    "light": {
        "text": "#1f2328", "muted": "#59636e", "line": "#6e7781", "bg": "#ffffff",
        "qnx": "#eaf3fe", "qnx_s": "#257de0",
        "gb": "#fff0e7", "gb_s": "#e8611f",
        "neutral": "#f6f8fa", "neutral_s": "#d0d7de",
        "fault": "#fdecec", "fault_s": "#dc3c3d",
        "good": "#0aac23", "warning": "#fbb315", "serious": "#f18a59", "critical": "#dc3c3d",
        "tint": 0.16, "na": "#f6f8fa",
        "pr": "#257de0", "issue": "#f47230", "merged": "#00b894", "ready": "#8c959f",
    },
    "dark": {
        "text": "#e6edf3", "muted": "#9198a1", "line": "#8b949e", "bg": "#0d1117",
        "qnx": "#0f2440", "qnx_s": "#338ced",
        "gb": "#3a1f12", "gb_s": "#e76624",
        "neutral": "#161b22", "neutral_s": "#3d444d",
        "fault": "#3a1414", "fault_s": "#dc3c3d",
        "good": "#0aac23", "warning": "#fbb315", "serious": "#f18a59", "critical": "#dc3c3d",
        "tint": 0.24, "na": "#161b22",
        "pr": "#338ced", "issue": "#e76624", "merged": "#00a888", "ready": "#6e7681",
    },
}


def esc(s):
    return html.escape(str(s), quote=True)


class Svg:
    def __init__(self, w, h, theme, title, desc):
        self.w, self.h, self.t = w, h, THEMES[theme]
        self.parts = []
        self.title, self.desc = title, desc

    def add(self, s):
        self.parts.append(s)

    def rect(self, x, y, w, h, fill, stroke=None, sw=1.2, r=8, dash=None, extra=""):
        st = ' stroke="%s" stroke-width="%s"' % (stroke, sw) if stroke else ""
        da = ' stroke-dasharray="%s"' % dash if dash else ""
        self.add('<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="%s"%s%s%s/>'
                 % (x, y, w, h, r, fill, st, da, extra))

    def text(self, x, y, s, size=13, weight=400, color=None, mono=False, anchor="start", italic=False):
        fam = MONO if mono else SANS
        it = ' font-style="italic"' if italic else ""
        self.add('<text x="%g" y="%g" font-family="%s" font-size="%g" font-weight="%d" fill="%s" text-anchor="%s"%s>%s</text>'
                 % (x, y, fam, size, weight, color or self.t["text"], anchor, it, esc(s)))

    def lines(self, x, y, items, size=13, gap=None, **kw):
        gap = gap or round(size * 1.38)
        for i, s in enumerate(items):
            if isinstance(s, tuple):
                txt, opts = s
                o = dict(kw)
                o.update(opts)
                self.text(x, y + i * gap, txt, size=o.pop("size", size), **o)
            else:
                self.text(x, y + i * gap, s, size=size, **kw)

    def arrow(self, x1, y1, x2, y2, color=None, dash=None, sw=1.6, head=True):
        c = color or self.t["line"]
        da = ' stroke-dasharray="%s"' % dash if dash else ""
        mk = ' marker-end="url(#ah-%s)"' % c.lstrip("#") if head else ""
        self.markers.add(c)
        self.add('<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="%s" stroke-width="%s"%s%s/>'
                 % (x1, y1, x2, y2, c, sw, da, mk))

    def render(self):
        defs = "".join(
            '<marker id="ah-%s" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">'
            '<path d="M0,0 L10,5 L0,10 z" fill="%s"/></marker>' % (c.lstrip("#"), c) for c in sorted(self.markers))
        return ('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" role="img" aria-labelledby="t d">'
                '<title id="t">%s</title><desc id="d">%s</desc><defs>%s</defs>%s</svg>\n'
                % (self.w, self.h, self.w, self.h, esc(self.title), esc(self.desc), defs, "".join(self.parts)))


def new(w, h, theme, title, desc):
    s = Svg(w, h, theme, title, desc)
    s.markers = set()
    return s


# ---------------------------------------------------------------- architecture

def architecture(theme):
    s = new(1280, 780, theme, "How GhostBoard works",
            "QNX's 31 hardware samples, unmodified, open the Raspberry Pi's device paths. GhostBoard answers them "
            "with its own drivers, or QNX's own Raspberry Pi 4 I2C and SPI drivers run unchanged on register-level "
            "models of the BCM2711's I2C and SPI controllers. Behind both sit 25 part models and a seeded fault "
            "engine, all running on QNX 8.0. A web bench, a phone, an AI agent and the checks sit around it.")
    t = s.t
    s.text(24, 38, "How GhostBoard works", size=22, weight=700)
    # legend
    lx = 640
    for fill, stroke, label in ((t["qnx"], t["qnx_s"], "QNX's code, built unchanged"),
                                (t["gb"], t["gb_s"], "GhostBoard"),
                                (t["fault"], t["fault_s"], "faults, on command")):
        s.rect(lx, 22, 18, 18, fill, stroke, r=4)
        s.text(lx + 26, 36, label, size=13, color=t["muted"])
        lx += 44 + len(label) * 7.4
    # QNX box
    s.rect(20, 64, 900, 696, "none", t["line"], sw=1.2, r=12, dash="6 5")
    s.text(38, 88, "QNX 8.0 on QEMU x86_64 (also builds for aarch64le). Everything in this box runs on QNX.",
           size=12.5, color=t["muted"])

    # row A: samples
    s.rect(40, 104, 860, 76, t["qnx"], t["qnx_s"])
    s.text(60, 132, "QNX's 31 hardware samples, unmodified", size=16, weight=700)
    s.text(60, 160, "led-blink  led-button  rotary-encoder  light-sensor-bh1750  temp-humidity-sht3x  "
                    "pca9685  mcp3008-joystick  max7219 ...", size=12.5, mono=True, color=t["muted"])

    cols = {"gpio": (40, 250), "i2c": (310, 300), "spi": (630, 270)}
    # row B: device paths
    for key, label in (("gpio", "/dev/gpio/msg"), ("i2c", "/dev/i2c1"), ("spi", "/dev/io-spi/spi0")):
        x, w = cols[key]
        s.arrow(x + w / 2, 180, x + w / 2, 208)
        s.rect(x, 210, w, 38, t["neutral"], t["neutral_s"], r=19)
        s.text(x + w / 2, 234, label, size=14, mono=True, anchor="middle", weight=600)

    # row C: drivers
    y0, h0 = 290, 112
    # gpio
    s.arrow(165, 248, 165, y0 - 2)
    s.rect(40, y0, 250, h0, t["gb"], t["gb_s"])
    s.text(58, y0 + 28, "ghostd", size=16, weight=700, mono=True)
    s.lines(58, y0 + 52, ["GPIO resource manager", "resmgr_attach(), io_msg",
                          "edges sent as pulses"], size=12.5, color=t["muted"])
    lanes = [  # x, w, kind, name, lines
        (310, 140, "gb", "i2c-ghost", ["DDK, libi2c-master", "sends each transfer", "to ghostd: MsgSend()"]),
        (470, 140, "qnx", "i2c-bcm2711", ["QNX's Pi 4 I2C", "driver, from QNX's", "BSP, unchanged"]),
        (630, 125, "gb", "spi-ghost", ["DDK, libio-spi", "each transfer by", "MsgSend()"]),
        (775, 125, "qnx", "spi-bcm2711", ["QNX's Pi 4 SPI", "driver, from QNX's", "BSP, unchanged"]),
    ]
    for x, w, kind, name, lines in lanes:
        fill, stroke = (t["gb"], t["gb_s"]) if kind == "gb" else (t["qnx"], t["qnx_s"])
        s.rect(x, y0, w, h0, fill, stroke, sw=1.2 if kind == "gb" else 2)
        s.text(x + 12, y0 + 28, name, size=14.5, weight=700, mono=True)
        s.lines(x + 12, y0 + 52, lines, size=12, color=t["muted"])
    # forks from the device paths
    for (px, pw), (l1, l2) in (((310, 300), (380, 540)), ((630, 270), (692, 837))):
        cx = px + pw / 2
        s.add('<path d="M%g 248 V 262 H %g V %g M %g 262 H %g V %g" fill="none" stroke="%s" stroke-width="1.6" '
              'marker-end="url(#ah-%s)"/>' % (cx, l1, y0 - 2, cx, l2, y0 - 2, t["line"], t["line"].lstrip("#")))
        s.add('<path d="M%g 262 H %g V %g" fill="none" stroke="%s" stroke-width="1.6" marker-end="url(#ah-%s)"/>'
              % (cx, l1, y0 - 2, t["line"], t["line"].lstrip("#")))
        s.markers.add(t["line"])
        s.text(cx, 278, "or", size=12, color=t["muted"], anchor="middle", italic=True)

    # shims and register models under the QNX lanes: the driver's register
    # reads and writes, its mapping and its interrupt waits go to the model
    ym, hm = 470, 118
    for x, w, shim, name, src, lines in (
            (470, 140, "bsc_shim.h", "BSC1 model", "src/bsp/bsc.c", ["16-byte FIFO", "C, S, DLEN, A, CLKT", "interrupt line"]),
            (775, 125, "spi_shim.h", "SPI0 model", "src/bsp/spi.c", ["two 64-byte FIFOs", "CS, CLK, DLEN", "interrupt, DMA"])):
        cx = x + w / 2
        s.arrow(cx, y0 + h0, cx, 410)
        s.rect(x + 6, 412, w - 12, 42, t["neutral"], t["neutral_s"], r=6)
        s.text(cx, 429, "qcc -include", size=11, mono=True, anchor="middle", color=t["muted"])
        s.text(cx, 446, shim, size=12, mono=True, anchor="middle", weight=700)
        s.arrow(cx, 454, cx, ym - 2)
        s.rect(x, ym, w, hm, t["gb"], t["gb_s"], sw=2.4)
        s.text(x + 12, ym + 26, name, size=15, weight=700)
        s.text(x + 12, ym + 46, src, size=11.5, mono=True, color=t["muted"])
        s.lines(x + 12, ym + 70, lines, size=12, color=t["muted"])

    # row E: the board
    yb, hb = 620, 124
    for x in (165, 380, 692):
        s.arrow(x, y0 + h0, x, yb - 2)
    s.text(175, 540, "same process", size=11.5, color=t["muted"])
    s.text(392, 540, "MsgSend()", size=11.5, mono=True, color=t["muted"])
    s.text(704, 540, "MsgSend()", size=11.5, mono=True, color=t["muted"])
    for x in (540, 837):
        s.arrow(x, ym + hm, x, yb - 2)
    s.text(550, 608, "bytes: MsgSend()", size=11.5, color=t["muted"])
    s.text(827, 608, "bytes: MsgSend()", size=11.5, color=t["muted"], anchor="end")
    s.rect(40, yb, 860, hb, t["gb"], t["gb_s"])
    s.text(58, yb + 28, "ghostd: the board", size=16, weight=700)
    s.lines(58, yb + 52, ["25 part models: BH1750, SHT3x, BNO055, ICM-20948, PCF8591,",
                          "HD44780 LCD, PCA9685, motor HAT, MCP3008, MAX7219, LED strips,",
                          "buttons, relay, PIR, ultrasonic, rotary encoder, keypad ..."],
            size=12.5, color=t["muted"])
    s.rect(600, yb + 14, 284, hb - 28, t["fault"], t["fault_s"], sw=2)
    s.text(616, yb + 40, "fault engine, seeded", size=14, weight=700)
    s.lines(616, yb + 62, ["unplug, nack, bitflip, stuck, glitch", "controller: clkt, preempt"],
            size=12, color=t["muted"])
    # a pulse on the fault engine
    s.add('<circle cx="866" cy="%g" r="6" fill="%s"><animate attributeName="opacity" values="1;0.15;1" dur="1.6s" '
          'repeatCount="indefinite"/></circle>' % (yb + 34, t["fault_s"]))

    # around it
    boxes = [
        (104, 150, "Web bench", ["served by ghostd over HTTP", "browser and phone: tilt the", "phone and the IMU tilts",
                                 "bus log, register trace,", "replays with no QNX"]),
        (276, 132, "AI agent, by MCP", ["tools/ghost_mcp.py:", "run samples, set inputs,", "inject faults,",
                                         "read the bus log"]),
        (430, 166, "Checks", ["31 of 31 samples pass", "19 of 19 through QNX's", "own Pi 4 drivers",
                              "7 of 7 real-chip recordings", "279 host checks, fuzzing"]),
        (618, 126, "tools/ghost", ["up, deploy, fault,", "why: follow a chain of", "blocked processes"]),
    ]
    for y, h, name, lines in boxes:
        s.rect(950, y, 310, h, t["neutral"], t["neutral_s"])
        s.text(968, y + 28, name, size=15, weight=700)
        s.lines(968, y + 52, lines, size=12.5, color=t["muted"])
    # ghostd to the web bench (HTTP) and to the MCP server
    s.add('<path d="M900 660 H 932 V 179 H 946 M 932 342 H 946" fill="none" stroke="%s" stroke-width="1.6" '
          'marker-end="url(#ah-%s)"/>' % (t["line"], t["line"].lstrip("#")))
    s.add('<path d="M932 342 H 946" fill="none" stroke="%s" stroke-width="1.6" marker-end="url(#ah-%s)"/>'
          % (t["line"], t["line"].lstrip("#")))
    s.markers.add(t["line"])

    # a transfer travelling QNX's own driver path
    s.add('<circle r="6" fill="%s" stroke="%s" stroke-width="2"><animateMotion dur="5s" repeatCount="indefinite" '
          'path="M 460 182 L 460 210 L 460 262 L 540 262 L 540 290 L 540 402 L 540 433 L 540 470 L 540 588 '
          'L 540 640"/></circle>' % (t["qnx_s"], t["bg"]))
    return s.render()


# ---------------------------------------------------------------- defect map

def defects(theme, spi_pr=None):
    t = THEMES[theme]
    status = {
        "pr": (t["pr"], "pull request sent"),
        "issue": (t["issue"], "issue filed"),
        "merged": (t["merged"], "fixed in QNX's merge"),
        "ready": (t["ready"], "fix written, not sent yet"),
    }
    q = ("pr", "PR #%d" % spi_pr) if spi_pr else ("ready", "fix in spi-fixes.patch")
    rows = [
        ("QNX's Raspberry Pi 4 BSP drivers", "qnx/bsp_raspberrypi-bcm2711-rpi4", [
            ("O", "I2C driver", ["a finished transfer is", "reported as failed"], "pr", "PR #2"),
            ("P", "I2C driver", ["a clock-stretch timeout", "is reported as success"], "pr", "PR #2"),
            ("Q", "SPI driver", ["each chip select gets the", "clock rate set last"], q[0], q[1]),
        ]),
        ("The I2C and SPI libraries every sample links", "qnx/Raspberry-Pi-Hardware-Component-Samples", [
            ("A", "I2C, SPI library", ["a lock is never released", "when the driver restarts"], "pr", "PR #3"),
            ("B", "I2C, SPI library", ["keeps a dead descriptor", "after a driver restart"], "pr", "PR #3"),
        ]),
        ("Sample programs (H to N: found before QNX released them)", "qnx/Raspberry-Pi-Hardware-Component-Samples", [
            ("C", "SHT3x sample", ["corrupted readings", "printed as valid"], "pr", "PR #4"),
            ("D", "BH1750, PCF8591", ["exit on the first", "failed read"], "issue", "issue #7"),
            ("E", "MCP3008 joystick", ["a missing chip reads", "as a stick position"], "pr", "PR #5"),
            ("F", "ultrasonic", ["one lost echo", "hangs it"], "issue", "issue #8"),
            ("G", "relay", ["a short tap leaves the", "12 V magnet on"], "pr", "PR #6"),
            ("H", "PCA9685 servo", ["without -f, the channel", "is never set"], "pr", "PR #11"),
            ("I", "PCA9685 servo", ["-a 0x41 selects", "I2C address 0"], "pr", "PR #11"),
            ("J", "PCA9685 servo", ["below 24 Hz it runs fast", "and reports success"], "pr", "PR #11"),
            ("K", "PCA9685 servo", ["the soft reset", "resets nothing"], "pr", "PR #11"),
            ("L", "PCA9685 servo", ["channels end with equal", "ON and OFF counts"], "pr", "PR #11"),
            ("M", "motor library", ["10 % reverse", "ran at 90 %"], "merged", "issue #9"),
            ("N", "stepper library", ["stepping backwards", "lurches forwards"], "pr", "PR #12"),
        ]),
    ]
    # Four cards a row keeps the drawing narrow, so its text stays readable
    # where a README or a Devpost story scales it down.
    per_row, cw, ch, gap, x0 = 4, 196, 104, 12, 22
    top = 126
    y = top
    heights = []
    for _, _, cards in rows:
        n = (len(cards) + per_row - 1) // per_row
        heights.append(n)
    width = 2 * x0 + per_row * cw + (per_row - 1) * gap
    total_h = top + sum(34 + n * (ch + gap) + 14 for n in heights) + 10
    s = new(width, total_h, theme, "17 defects GhostBoard found, and where they are",
            "Three in QNX's Raspberry Pi 4 BSP drivers, two in the I2C and SPI libraries the samples link, and "
            "twelve in the sample programs. Each card gives the defect and what was sent to QNX.")
    s.text(24, 38, "17 defects, and where they are", size=22, weight=700)
    s.text(24, 62, "In QNX's sample code and Pi 4 BSP drivers, none in the QNX OS.", size=13.5, color=t["muted"])
    s.text(24, 80, "Found by breaking GhostBoard's virtual parts and controllers on purpose.", size=13.5, color=t["muted"])
    lx = 24
    for key in ("pr", "issue", "merged", "ready"):
        c, label = status[key]
        s.add('<circle cx="%g" cy="104" r="6" fill="%s"/>' % (lx + 6, c))
        s.text(lx + 18, 109, label, size=13, color=t["muted"])
        lx += 40 + len(label) * 7.2
    for (label, repo, cards), n in zip(rows, heights):
        s.text(x0, y + 22, label, size=15, weight=700)
        s.text(x0 + 8 + len(label) * 8.3, y + 22, repo, size=12, mono=True, color=t["muted"])
        y += 34
        for i, (letter, comp, desc, st, tag) in enumerate(cards):
            cx = x0 + (i % per_row) * (cw + gap)
            cy = y + (i // per_row) * (ch + gap)
            s.rect(cx, cy, cw, ch, t["neutral"], t["neutral_s"])
            s.text(cx + 14, cy + 30, letter, size=24, weight=800, color=t["qnx_s"] if label.startswith("QNX's") else t["text"])
            s.text(cx + 44, cy + 27, comp, size=13, weight=700)
            s.lines(cx + 14, cy + 52, desc, size=12.5, gap=17, color=t["text"])
            c = status[st][0]
            s.add('<circle cx="%g" cy="%g" r="5" fill="%s"/>' % (cx + 19, cy + ch - 15, c))
            s.text(cx + 30, cy + ch - 10.5, tag, size=12, color=t["muted"])
        y += n * (ch + gap) + 14
    return s.render()


# ---------------------------------------------------------------- fault campaign

CAMPAIGN = [  # program, note, unplugged, nack, bitflip, stuck, glitch
    ("light-sensor-bh1750", "", "exits!", "exits!", "silent", "stale", None),
    ("temp-humidity-sht3x", "", "detected", "detected", "silent", "stale", None),
    ("temp-humidity-sht3x", "with the CRC fix", "detected", "detected", "detected", "stale", None),
    ("pcf8591-10kpot", "", "exits!", "exits!", "silent", "stale", None),
    ("imu-bno055", "", "detected", "detected", "silent", "stale", None),
    ("mcp3008-joystick", "", "silent", "silent", "silent", "stale", None),
    ("mcp3008-joystick", "with the null-bit check", "detected", "detected", "partly", "stale", None),
    ("mcp9808", "GhostBoard's example", "detected", "detected", "tolerated", "stale", None),
    ("ultrasonic", "", "silent!", None, None, None, "silent!"),
    ("pir-sensor", "", "tolerated", None, None, None, "silent"),
]
OUTCOME = {  # key: (status, line 1, line 2)
    "tolerated": ("good", "tolerated", ""),
    "detected": ("good", "detected", ""),
    "stale": ("warning", "stale", ""),
    "exits!": ("serious", "exits", "no recovery"),
    "partly": ("serious", "corrupted,", "partly reported"),
    "silent": ("critical", "silent", "corruption"),
    "silent!": ("critical", "silent corruption,", "no recovery"),
}


def campaign(theme):
    t = THEMES[theme]
    faults = ["unplugged", "nack", "bitflip", "stuck", "glitch"]
    lw, cw, rh, top = 250, 150, 46, 128
    w = 24 + lw + cw * len(faults) + 24
    h = top + rh * len(CAMPAIGN) + 96
    s = new(w, h, theme, "Fault campaign: what each sample did when a part failed",
            "Ten programs on QNX 8.0, each run against each fault GhostBoard can put in a part. Green: correct "
            "(tolerated or detected). Yellow: stale. Orange: exits, or partly reported. Red: silent corruption, a "
            "wrong value printed as valid. Blank: the fault does not apply to that part.")
    s.text(24, 38, "Fault campaign: what each sample did when a part failed", size=21, weight=700)
    s.text(24, 62, "QNX 8.0, samples unmodified, faults seeded so a run repeats exactly. Blank: the fault does "
                   "not apply to that part.", size=13.5, color=t["muted"])
    for i, f in enumerate(faults):
        s.text(24 + lw + i * cw + cw / 2, top - 14, f, size=14, weight=700, anchor="middle")
    for r, (prog, note, *cells) in enumerate(CAMPAIGN):
        y = top + r * rh
        if note:
            s.text(24, y + 20, prog, size=13, mono=True)
            s.text(24, y + 37, note, size=12, color=t["muted"])
        else:
            s.text(24, y + 28, prog, size=13, mono=True)
        for i, cell in enumerate(cells):
            x = 24 + lw + i * cw
            if cell is None:
                s.rect(x + 3, y + 3, cw - 6, rh - 6, t["na"], None, r=5)
                continue
            st, l1, l2 = OUTCOME[cell]
            c = t[st]
            s.add('<rect x="%g" y="%g" width="%g" height="%g" rx="5" fill="%s" fill-opacity="%s"/>'
                  % (x + 3, y + 3, cw - 6, rh - 6, c, t["tint"]))
            s.add('<rect x="%g" y="%g" width="5" height="%g" rx="2" fill="%s"/>' % (x + 3, y + 3, rh - 6, c))
            if l2:
                s.text(x + 16, y + 20, l1, size=12.5, weight=600)
                s.text(x + 16, y + 36, l2, size=12, color=t["muted"])
            else:
                s.text(x + 16, y + 28, l1, size=12.5, weight=600)
    ly = top + rh * len(CAMPAIGN) + 34
    lx = 24
    for st, label in (("good", "correct: tolerated or detected"), ("warning", "stale: kept the old value"),
                      ("serious", "exits, or partly reported"), ("critical", "silent: a wrong value printed as valid")):
        s.add('<rect x="%g" y="%g" width="16" height="16" rx="3" fill="%s"/>' % (lx, ly - 13, t[st]))
        s.text(lx + 24, ly, label, size=13, color=t["muted"])
        lx += 50 + len(label) * 6.9
    s.text(24, ly + 30, "Some cells are limits of the part, not defects: the BH1750 and BNO055 send no checksum, "
                        "so no program can catch a flipped bit from them.", size=12.5, color=t["muted"])
    return s.render()


# ---------------------------------------------------------------- defect O

def lost_wakeup(theme):
    t = THEMES[theme]
    s = new(1040, 700, theme, "Defect O: a lost wake-up in QNX's Pi 4 I2C driver",
            "The thread that starts a transfer is held for 2 ms before it waits. The controller finishes, the "
            "interrupt thread signals the condition variable, and nobody is waiting yet, so the signal is lost. "
            "The first thread then waits out its timeout and reports an I/O error for a transfer that worked. "
            "The fix waits only while the transfer is still running, checked under the mutex.")
    s.text(24, 38, "Defect O: a transfer that worked is reported as failed", size=21, weight=700)
    s.text(24, 62, "QNX's i2c-bcm2711, unchanged, on GhostBoard's BSC1 model, with  ghost bsc preempt 2000",
           size=13.5, color=t["muted"])
    lanes = [(190, "thread that starts", "the transfer", "qnx"), (520, "BSC1 controller", "(GhostBoard's model)", "gb"),
             (850, "interrupt thread", "of the driver", "qnx")]
    for x, a, b, kind in lanes:
        fill, stroke = (t["qnx"], t["qnx_s"]) if kind == "qnx" else (t["gb"], t["gb_s"])
        s.rect(x - 120, 86, 240, 56, fill, stroke, sw=1.8)
        s.text(x, 110, a, size=14, weight=700, anchor="middle")
        s.text(x, 129, b, size=12.5, color=t["muted"], anchor="middle")
        s.add('<line x1="%g" y1="142" x2="%g" y2="600" stroke="%s" stroke-width="1.4" stroke-dasharray="5 5"/>'
              % (x, x, t["neutral_s"]))
    # 1 start
    s.arrow(190, 180, 518, 180)
    s.text(354, 172, "write C: start the transfer", size=12.5, anchor="middle", mono=False)
    # held
    s.rect(176, 196, 28, 170, t["neutral"], t["line"], r=4, dash="4 3")
    s.text(214, 224, "held 2 ms: a higher-", size=12.5, color=t["muted"])
    s.text(214, 241, "priority thread runs", size=12.5, color=t["muted"])
    # controller done
    s.rect(506, 210, 28, 60, t["gb"], t["gb_s"], r=4)
    s.text(546, 236, "bytes out, S.DONE", size=12.5, color=t["muted"])
    s.arrow(534, 268, 848, 268)
    s.text(690, 260, "interrupt", size=12.5, anchor="middle")
    s.rect(836, 280, 28, 64, t["qnx"], t["qnx_s"], r=4)
    s.text(826, 300, "txrx = IDLE, lock,", size=12.5, color=t["muted"], anchor="end")
    s.text(826, 317, "status = DONE", size=12.5, color=t["muted"], anchor="end")
    # lost signal
    s.arrow(836, 336, 214, 336, color=t["critical"], dash="6 4", sw=2)
    s.text(525, 328, "pthread_cond_signal(): nobody is waiting yet, so it is lost", size=12.5, anchor="middle",
           color=t["critical"], weight=600)
    s.add('<path d="M203 326 l14 14 M217 326 l-14 14" stroke="%s" stroke-width="2.4"/>' % t["critical"])
    # waits
    s.rect(176, 380, 28, 112, t["fault"], t["critical"], r=4)
    s.text(214, 400, "lock, pthread_cond_timedwait():", size=12.5)
    s.text(214, 417, "waits for a signal that already came", size=12.5, color=t["muted"])
    s.text(214, 486, "timeout: I/O error, for a transfer that worked", size=13, weight=700, color=t["critical"])
    # fix
    s.rect(24, 548, 992, 120, t["neutral"], t["neutral_s"])
    s.add('<rect x="24" y="548" width="6" height="120" rx="3" fill="%s"/>' % t["good"])
    s.text(46, 576, "The fix (src/bsp/fixes.patch, sent to QNX as BSP pull request #2)", size=14, weight=700)
    s.text(46, 600, "wait only while the transfer is still running:", size=13, color=t["muted"])
    s.text(46, 624, "while (dev->txrx != BCM2711_I2C_IDLE && err == EOK) err = pthread_cond_timedwait(...);",
           size=12.5, mono=True)
    s.text(46, 650, "and set IDLE under the mutex, so the signal can no longer be missed. 10 readings, no errors.",
           size=13, color=t["muted"])
    return s.render()


FIGURES = {
    "architecture": architecture,
    "defects": defects,
    "campaign": campaign,
    "lost-wakeup": lost_wakeup,
}


def main(argv):
    spi_pr = 3  # the SPI fix, sent to QNX's BSP as pull request 3
    if "--spi-pr" in argv:
        spi_pr = int(argv[argv.index("--spi-pr") + 1])
    png_dir = argv[argv.index("--png") + 1] if "--png" in argv else None
    os.makedirs(OUT, exist_ok=True)
    written = []
    for name, fn in FIGURES.items():
        for theme in ("light", "dark"):
            svg = fn(theme, spi_pr) if name == "defects" else fn(theme)
            path = os.path.join(OUT, "%s%s.svg" % (name, "" if theme == "light" else "-dark"))
            with open(path, "w", encoding="utf-8") as f:
                f.write(svg)
            written.append(path)
    print("\n".join(os.path.relpath(p, ROOT) for p in written))
    if png_dir:
        chrome = shutil.which("google-chrome") or shutil.which("chromium")
        os.makedirs(png_dir, exist_ok=True)
        for name in FIGURES:
            src = os.path.join(OUT, name + ".svg")
            head = open(src, encoding="utf-8").read(400)
            w = int(head.split('width="')[1].split('"')[0])
            h = int(head.split('height="')[1].split('"')[0])
            page = os.path.join(png_dir, name + ".html")
            with open(page, "w", encoding="utf-8") as f:
                f.write('<html><body style="margin:0;background:#fff"><img src="file://%s"></body></html>' % src)
            out = os.path.join(png_dir, name + ".png")
            subprocess.run([chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars",
                            "--force-device-scale-factor=2", "--window-size=%d,%d" % (w, h),
                            "--screenshot=" + out, "file://" + page],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            print(out)


if __name__ == "__main__":
    main(sys.argv[1:])
