#!/usr/bin/env python3
"""GhostBoard conformance suite.

Runs QNX's official hardware sample programs, unmodified, on a QNX 8.0 target
with GhostBoard in place of the hardware, and checks two things for each one:
what the program printed, and what the virtual parts ended up doing.

Usage:
    tools/ghost up && tools/ghost deploy
    tests/conformance/run.py              # run everything
    tests/conformance/run.py servo lcd    # run tests whose name contains a word
    tests/conformance/run.py --markdown build/conformance.md

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import re
import subprocess
import sys
import threading
import time
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GHOST = os.path.join(ROOT, "tools", "ghost")
HTTP = "http://127.0.0.1:%s" % os.environ.get("GHOST_HTTP_PORT", "8080")
RUN_DIR = "/data/ghostboard/run"


class Failure(Exception):
    pass


def ghost(*args, timeout=60):
    r = subprocess.run([GHOST, *args], capture_output=True, text=True, timeout=timeout, stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        raise Failure("ghost %s failed: %s" % (" ".join(args), (r.stderr or r.stdout).strip()))
    return r.stdout


def state():
    with urllib.request.urlopen(HTTP + "/api/state", timeout=5) as r:
        return json.load(r)


def part(name):
    for p in state()["parts"]:
        if p["name"] == name:
            return p["s"]
    raise Failure("no part named %s" % name)


def pin(n):
    return state()["pins"][n]


def setv(part_name, key, value):
    url = "%s/api/set?part=%s&key=%s&value=%s" % (HTTP, part_name, key, value)
    with urllib.request.urlopen(url, timeout=5) as r:
        r.read()


def buslog():
    with urllib.request.urlopen(HTTP + "/api/log?after=0", timeout=5) as r:
        return [e["text"] for e in json.load(r)]


class Sample:
    """One run of a sample program on the target.

    The program runs on a terminal (ssh -tt), as it would when a person starts
    it, so its printf output arrives line by line instead of sitting in a
    buffer until the program exits.
    """

    def __init__(self, name, args="", prio=None):
        self.name = name
        self.buf = []
        ghost("sh", "mkdir -p %s && rm -f %s/*.dat" % (RUN_DIR, RUN_DIR))
        on = "on -p %d " % prio if prio else ""
        self.proc = subprocess.Popen(
            [GHOST, "tty", "cd %s && exec %s/data/ghostboard/samples/%s %s" % (RUN_DIR, on, name, args)],
            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for chunk in iter(lambda: self.proc.stdout.read1(4096), b""):
            self.buf.append(chunk.decode("utf-8", "replace").replace("\r\n", "\n"))

    def output(self):
        return "".join(self.buf)

    def stop(self):
        # Closing the terminal hangs up the program, like closing a console window.
        self.proc.terminate()
        try:
            self.proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.proc.kill()
        ghost("sh", "slay -f %s >/dev/null 2>&1; true" % self.name)
        self.reader.join(timeout=2)
        return self.output()


def wait_for(what, fn, timeout=8.0, period=0.1):
    """Poll fn until it returns something true. Fail with a readable message otherwise."""
    end = time.time() + timeout
    last = None
    while time.time() < end:
        last = fn()
        if last:
            return last
        time.sleep(period)
    raise Failure("timed out waiting for: %s" % what)


def collect(fn, seconds, period=0.05):
    """Sample fn repeatedly; return the list of distinct values in order seen."""
    seen = []
    end = time.time() + seconds
    while time.time() < end:
        v = fn()
        if not seen or seen[-1] != v:
            seen.append(v)
        time.sleep(period)
    return seen


def expect(cond, message):
    if not cond:
        raise Failure(message)


def out_has(sample, pattern, timeout=8.0):
    return wait_for("output matching /%s/" % pattern, lambda: re.search(pattern, sample.output()), timeout, 0.25)


# --------------------------------------------------------------------------
# Tests. Each takes nothing, raises Failure on a mismatch, and returns a short
# sentence describing what was verified (it goes into the conformance table).
# --------------------------------------------------------------------------

def t_led_blink():
    s = Sample("led-blink")
    seen = collect(lambda: part("led1")["on"], 2.4)
    s.stop()
    expect(True in seen and False in seen, "LED never changed state: %s" % seen)
    expect(len(seen) >= 4, "expected about 4 toggles in 2.4 s, saw %s" % seen)
    return "LED on GPIO16 toggles every 0.5 s"


def t_led_button():
    s = Sample("led-button")
    time.sleep(0.6)
    expect(part("led1")["on"] is False, "LED should start off")
    for _ in range(2):
        setv("btn1", "pressed", 1)
        wait_for("LED on while the button is held", lambda: part("led1")["on"], 3)
        time.sleep(0.4)
        expect(part("led1")["on"] is True, "LED should stay on while the button is held")
        setv("btn1", "pressed", 0)
        wait_for("LED off when the button is released", lambda: not part("led1")["on"], 3)
        time.sleep(0.4)
    s.stop()
    return "button edges arrive as pulses; the LED is on while the button is held and off when it is released"


def t_relay():
    s = Sample("eletromagnet-relay")
    time.sleep(0.8)
    expect(part("relay")["on"] is False, "the magnet should start off")
    setv("btn", "click", 400)                       # hold the button for 0.4 s
    out_has(s, r"Magnet activated")
    out_has(s, r"Magnet deactivated", 3)
    expect(part("relay")["on"] is False, "the magnet should be off after a long press")
    time.sleep(0.5)
    setv("btn", "click", 40)                        # a quick 40 ms tap
    out_has(s, r"Magnet activated[\s\S]*Magnet deactivated[\s\S]*Magnet activated", 3)
    time.sleep(1.0)
    latched = part("relay")["on"]
    s.stop()
    # The sample ignores edges within 100 ms of the last one, so the release of
    # a short tap is lost and the magnet stays energized. See finding G in the README.
    expect(latched is True, "expected the sample's documented-against behaviour: magnet latched on after a 40 ms tap")
    return "button edges toggle the relay; a 0.4 s press energizes then releases it, a 40 ms tap leaves it latched on (finding G)"


def t_relay_fixed():
    """QNX's relay sample with docs/upstream/0004 applied: the magnet follows the button."""
    s = Sample("eletromagnet-relay-fixed")
    time.sleep(0.8)
    for hold in (400, 40, 15):
        setv("btn", "click", hold)
        time.sleep(0.6)
        expect(part("relay")["on"] is False, "magnet still on after a %d ms press" % hold)
    act = part("relay")["activations"]
    s.stop()
    expect(act == 3, "expected 3 activations, saw %d" % act)
    return "with patch 0004 the magnet is on only while the button is held: off after 400, 40 and 15 ms presses"


def t_led_rgb():
    s = Sample("led-rgb")
    seen = collect(lambda: (part("rgb")["r"], part("rgb")["g"], part("rgb")["b"]), 6.6, 0.1)
    s.stop()
    for want, colour in [((1, 0, 0), "red"), ((0, 1, 0), "green"), ((0, 0, 1), "blue"), ((1, 1, 0), "yellow"),
                         ((1, 1, 1), "white")]:
        expect(want in seen, "never showed %s; saw %s" % (colour, seen))
    return "RGB LED cycles red, green, blue, yellow, white"


def t_pir():
    s = Sample("pir-sensor")
    out_has(s, r"No Motion")
    expect(part("led1")["on"] is False, "LED should be off without motion")
    setv("pir", "motion", 1)
    out_has(s, r"Motion Detected!!!")
    wait_for("LED on", lambda: part("led1")["on"], 2)
    setv("pir", "motion", 0)
    wait_for("LED off again", lambda: not part("led1")["on"], 2)
    s.stop()
    return "PIR input read by polling; LED follows motion"


def t_seg7():
    s = Sample("7-segment-display")
    seen = collect(lambda: part("display")["char"], 4.4, 0.1)
    s.stop()
    digits = "".join(c for c in seen if c.isdigit())
    expect("0123" in digits, "expected to see 0,1,2,3 in order, saw %r" % digits)
    return "segments decode to the digits 0, 1, 2, 3 in order"


def t_seg7x4():
    s = Sample("4-digit-7-segment")
    time.sleep(1.0)
    a = part("display")["text"]
    time.sleep(1.0)
    b = part("display")["text"]
    s.stop()
    expect(a.isdigit() and b.isdigit(), "display did not show four digits: %r then %r" % (a, b))
    expect(int(b) > int(a), "counter did not advance: %r then %r" % (a, b))
    return "multiplexed digits read back as a rising 4-digit counter (%s then %s)" % (a, b)


def t_keypad():
    s = Sample("keypad-numeric")
    out_has(s, r"Keypad ready")
    for index, key in [(5, "5"), (12, r"\*"), (3, "A")]:
        setv("keypad", "key", index)
        out_has(s, r"Key Pressed: %s" % key, 6)
        time.sleep(0.6)
    s.stop()
    return "matrix scan finds the keys 5, * and A"


def t_rotary():
    s = Sample("rotary-encoder")
    time.sleep(0.8)
    setv("knob", "turn", 3)
    out_has(s, r"Rotated to 3")
    setv("knob", "turn", -2)
    out_has(s, r"Rotated to 1\n(?![\s\S]*Rotated to 3\n[\s\S]*Rotated to 3)")
    setv("knob", "press", 150)
    out_has(s, r"Button Pressed")
    out = s.stop()
    counts = [int(x) for x in re.findall(r"Rotated to (-?\d+)", out)]
    expect(counts == [1, 2, 3, 2, 1], "expected 1,2,3,2,1 got %s" % counts)
    return "quadrature edges count 3 steps clockwise then 2 back; switch press detected"


def t_ultrasonic():
    # Single readings in a VM jitter by a few centimetres (vCPU scheduling
    # delays the echo edges by up to a few hundred microseconds), so judge
    # the median of five readings, as you would with a real noisy sensor.
    def median_after(s, start):
        def ready():
            vals = [float(v) for v in re.findall(r"Distance: ([\d.]+) cm", s.output()[start:])]
            return vals[1:6] if len(vals) >= 6 else None      # skip one reading that may straddle the change
        vals = sorted(wait_for("five readings", ready, 10, 0.25))
        return vals[2]
    s = Sample("ultrasonic")
    d1 = median_after(s, 0)
    expect(abs(d1 - 50) <= 3, "set 50 cm, median of five readings was %.2f cm" % d1)
    setv("sonar", "distance", 120)
    d2 = median_after(s, len(s.output()))
    s.stop()
    expect(abs(d2 - 120) <= 3, "set 120 cm, median of five readings was %.2f cm" % d2)
    # Report pass/fail only: no timing figures measured on QNX are published (see README, licence note).
    return "echo pulse timing: distances set to 50 cm and 120 cm read back within 3 cm (median of five readings)"


def t_servo():
    s = Sample("servo")
    seen = collect(lambda: round(part("servo")["angle"]), 3.2, 0.1)
    s.stop()
    seen = [a for a in seen if a > 0]
    expect(len(seen) >= 4, "servo barely moved: %s" % seen)
    expect(seen == sorted(seen), "angle should rise during the first sweep: %s" % seen)
    # The sample rounds duty to 1/1024 of a 20 ms period: one step is 1.76 degrees.
    expect(all(min(a % 10, 10 - a % 10) <= 2 for a in seen), "angles should be near multiples of 10: %s" % seen)
    return "PWM duty decodes to a sweep in 10 degree steps, within the 1.76 degree PWM resolution (%s...)" % seen[:5]


def t_motor():
    s = Sample("motor-driver")
    out_has(s, r"Setting speed to 20%", 10)
    time.sleep(0.3)
    m = part("motors")
    s.stop()
    # The sample's "left forward" drives BIN2 high: the left motor is mounted mirrored.
    expect(abs(m["a"] - 0.2) < 0.02 and abs(m["b"] + 0.2) < 0.02, "expected A at +20%% and B at -20%%, got %s" % m)
    return "H-bridge inputs and PWM enable decode to 20% drive on both motors"


def t_bh1750():
    s = Sample("light-sensor-bh1750")
    out_has(s, r"lux: 300\b")
    setv("light", "lux", 1234)
    out_has(s, r"lux: 1234\b")
    s.stop()
    return "lux reads 300 then 1234 after the slider moves"


def t_sht3x():
    s = Sample("temp-humidity-sht3x")
    m = out_has(s, r"Temp: ([\d.]+)°C, Humidity: ([\d.]+)%")
    expect(abs(float(m.group(1)) - 24.5) < 0.02 and abs(float(m.group(2)) - 45.0) < 0.02, "got %s" % m.group(0))
    setv("climate", "temp", 31.25)
    setv("climate", "humidity", 80)
    out_has(s, r"Temp: 31\.2[45]°C, Humidity: (79\.99|80\.00)%")
    s.stop()
    return "temperature and humidity match the set values to 0.01 (with CRC)"


def t_pcf_pot():
    s = Sample("pcf8591-10kpot")
    out_has(s, r"New 10K POT value: 128")
    setv("adc", "ain0", 200)
    out_has(s, r"New 10K POT value: 200")
    s.stop()
    return "ADC channel 0 reads 128 then 200"


def t_pcf_led():
    s = Sample("pcf8591-led-control")
    setv("adc", "ain0", 77)
    out_has(s, r"Outputting value to DAC \(255 = 3\.3V\): 77")
    wait_for("DAC output 77", lambda: part("adc")["aout"] == 77 and part("adc")["aout_on"], 3)
    s.stop()
    return "ADC value is copied to the DAC output"


def t_pcf_gg():
    s = Sample("pcf8591-ggboard")
    out_has(s, r"New 10K POT value: 128")
    out_has(s, r"New 5537 Photoresistor value: 90")
    out_has(s, r"New MF58 Thermistor value: 60")
    out_has(s, r"New AIN3 value: 30")
    out_has(s, r"New input values:\s+128 90 60 30")
    s.stop()
    return "four channels and the auto-increment block read all correct"


def t_lcd():
    s = Sample("lcd-1602")
    wait_for("line 1", lambda: part("lcd")["lines"][0] == "Hello, world!   ", 6)
    expect(part("lcd")["backlight"], "backlight should be on")
    seen = collect(lambda: part("lcd")["lines"][1], 3.0, 0.1)
    s.stop()
    expect(any("C on QNX!" in line for line in seen), "marquee text never fully visible: %s" % seen[:6])
    expect(len(seen) >= 4, "marquee did not scroll: %s" % seen)
    return "HD44780 4-bit init, 'Hello, world!' on line 1, scrolling 'C on QNX!' on line 2"


def t_sn3218():
    s = Sample("sn3218a-rgb-led")
    out_has(s, r"each show a unique color")
    ch = wait_for("test pattern", lambda: part("leds")["ch"] if any(part("leds")["ch"]) else None, 3)
    rgb = [tuple(ch[i * 3:i * 3 + 3]) for i in range(6)]
    expect(len(set(rgb)) == 6, "six LEDs should show six different colours: %s" % rgb)
    seen = collect(lambda: tuple(part("leds")["ch"][0:3]), 5.2, 0.1)
    s.stop()
    for want in [(255, 0, 0), (0, 255, 0), (0, 0, 255)]:
        expect(want in seen, "LED0 never showed %s: %s" % (want, seen))
    return "six distinct test colours, then all LEDs cycle red, green, blue"


def t_bno055():
    setv("imu", "heading", 90)
    setv("imu", "roll", 10)
    setv("imu", "pitch", -5)
    s = Sample("imu-bno055")
    out_has(s, r"BNO055 Chip ID: 0xA0")
    out_has(s, r"Euler \(H,R,P\):\s+90\.00,\s+10\.00,\s+-5\.00 deg", 10)
    m = out_has(s, r"Gravity Vector \(m/s\^2\): X=\s*([-\d.]+), Y=\s*([-\d.]+), Z=\s*([-\d.]+)")
    g = [float(x) for x in m.groups()]
    expect(abs((g[0] ** 2 + g[1] ** 2 + g[2] ** 2) ** 0.5 - 9.81) < 0.05, "gravity magnitude wrong: %s" % g)
    setv("imu", "heading", 181)
    out_has(s, r"Euler \(H,R,P\):\s+181\.00")
    s.stop()
    return "chip id, calibration, Euler angles and gravity vector follow the set pose"


def t_icm20948():
    s = Sample("imu-icm20948")
    out_has(s, r"GYRO", 8)
    setv("imu", "gz", 10)
    # The sample assumes +/-500 dps scaling while it configures +/-250 dps, so it
    # prints twice the true rate. See the README findings.
    m = out_has(s, r"GYRO: X=\s*([-\d.]+) dps, Y=\s*([-\d.]+) dps, Z=\s*(19\.\d+|20\.\d+) dps", 8)
    s.stop()
    return "WHO_AM_I, bank select, wake-up and raw accel/gyro reads (sample prints %s dps for a true 10)" % m.group(3)


def t_max7219():
    s = Sample("led-max7219-matrix")
    seen = collect(lambda: tuple(part("matrix")["rows"]), 1.4, 0.02)
    s.stop()
    lit = [r for r in seen if 255 in r]
    expect(len(lit) >= 4, "expected rows to light one after another, saw %d lit frames" % len(lit))
    expect(all(sum(1 for v in r if v) == 1 for r in lit), "exactly one row should be lit at a time")
    return "each of the 8 rows lights in turn"


def t_mcp3008():
    s = Sample("mcp3008-joystick")
    out_has(s, r"Joystick X:\s+512, Y:\s+512")
    setv("joystick", "x", 1000)
    setv("joystick", "y", 20)
    out_has(s, r"Joystick X:\s+1000, Y:\s+20\b")
    s.stop()
    return "10-bit ADC returns 512/512 centred, then 1000/20"


def t_joystick_game():
    s = Sample("joystick-matrix-game")
    wait_for("matrix switched on with something drawn", lambda: part("matrix")["on"] and any(part("matrix")["rows"]), 6)
    a = tuple(part("matrix")["rows"])
    setv("joystick", "x", 1023)
    wait_for("picture changes when the stick moves", lambda: tuple(part("matrix")["rows"]) != a, 4)
    s.stop()
    return "two SPI devices on one bus: the stick moves the picture on the matrix"


def strip_test(name):
    def run():
        s = Sample(name)
        wait_for("first frame", lambda: part("strip")["frames"] > 0, 6)
        frames = collect(lambda: tuple(part("strip")["leds"][:32]), 1.5, 0.05)
        s.stop()
        colours = set(c for f in frames for c in f)
        expect(len(colours) >= 3, "strip shows fewer than 3 colours: %s" % [hex(c) for c in colours])
        return "WS281x frames decode from the SPI bit stream (%d colours seen on the first 32 LEDs)" % len(colours)
    return run


def t_fault_unplug():
    """Not an official sample: checks the unplug fault with one."""
    s = Sample("light-sensor-bh1750")
    out_has(s, r"lux: 300\b")
    setv("light", "fault", 1)
    out_has(s, r"Failed to read", 4)
    s.stop()
    expect(any("unplugged" in line for line in buslog()), "bus log should explain the NACK")
    return "unplugging the sensor makes the bus NACK and the sample report the failure"


def t_rover():
    """GhostBoard's own example: a QNX robot program in the virtual arena."""
    s = Sample("rover")
    out_has(s, r"rover: ready")
    time.sleep(12)
    r = part("rover")
    out = s.output()
    expect(r["odometer"] > 1.5, "robot drove only %.2f m in 12 s" % r["odometer"])
    expect(len(re.findall(r"turning", out)) >= 2, "robot never turned away from a wall")
    expect(r["collisions"] == 0, "robot hit something %d time(s)" % r["collisions"])
    setv("sonar", "fault", 1)
    out_has(s, r"no echo, stopped", 4)
    time.sleep(0.3)
    expect(part("motors") == {"a": 0.0, "b": 0.0}, "motors should be off when the sonar is unplugged")
    setv("sonar", "fault", 0)
    out_has(s, r"echo is back", 4)
    s.stop()
    return "drove %.1f m avoiding walls with sonar and compass; stops when the sonar is unplugged, resumes after" % r["odometer"]


def t_chip_mcp9808():
    """GhostBoard's own example: a driver written from the datasheet, against a declarative chip."""
    s = Sample("mcp9808")
    out_has(s, r"manufacturer id 0x0054 ok")
    out_has(s, r"mcp9808: 25\.0000 C")
    setv("temp", "temp", -12.5)
    out_has(s, r"mcp9808: -12\.5000 C")
    setv("temp", "temp", 100.0625)
    out_has(s, r"mcp9808: 100\.0625 C")
    s.stop()
    return "chip file mcp9808.chip: datasheet decoding gives 25, -12.5 and 100.0625 C exactly"


def t_crash_recovery():
    """Microkernel fault isolation: kill a driver process, SLM restarts it, the program carries on."""
    s = Sample("mcp9808")
    out_has(s, r"25\.0000 C")
    setv("temp", "temp", 30)
    out_has(s, r"30\.0000 C")
    ghost("crash", "i2c-ghost")
    out_has(s, r"read failed", 5)
    setv("temp", "temp", 31.5)
    out_has(s, r"31\.5000 C", 10)          # the restarted I2C driver serves the same board
    ghost("crash", "ghostd")
    time.sleep(1.5)
    wait_for("ghostd back", lambda: part("temp")["keys"][0]["value"] == 25, 10)
    setv("temp", "temp", 42.5)
    out_has(s, r"42\.5000 C", 10)          # the I2C driver reconnected to the new ghostd by itself
    s.stop()
    return "killed i2c-ghost, then ghostd: SLM restarted each, the program recovered both times (30, 31.5, 42.5 C)"




def threads():
    """pidin, one dict per thread: pid, name, state, and the pid it is blocked on (or "")."""
    rows = []
    for line in ghost("sh", 'pidin -F "%a %b %N %J %B"').splitlines():
        f = line.split()
        if len(f) >= 4 and f[0].isdigit():
            rows.append({"pid": f[0], "name": f[2], "state": f[3], "on": f[4] if len(f) > 4 else ""})
    return rows


def t_freeze():
    """Synchronous message passing: a frozen ghostd holds i2c-ghost, which holds the program; thawed, all go on."""
    s = Sample("temp-humidity-sht3x")
    try:
        out_has(s, r"Temp: 24\.50")
        ghost("freeze", "ghostd")
        try:
            time.sleep(1.5)
            rows = threads()
            ghostd = {r["pid"] for r in rows if r["name"].endswith("ghostd")}
            i2c = {r["pid"] for r in rows if r["name"].endswith("i2c-ghost")}
            sample = [r for r in rows if "sht3x" in r["name"]]
            expect(len(ghostd) == 1 and len(i2c) == 1 and sample, "pidin does not show ghostd, i2c-ghost and the sample")
            expect(any(r["state"] == "STOPPED" for r in rows if r["pid"] in ghostd), "ghostd is not stopped")
            expect(any(r["pid"] in i2c and r["state"] in ("SEND", "REPLY") and r["on"] in ghostd for r in rows),
                   "i2c-ghost is not blocked on ghostd")
            expect(any(r["state"] in ("SEND", "REPLY") and r["on"] in i2c for r in sample),
                   "the sample is not blocked on i2c-ghost")
            printed = len(s.output())
            time.sleep(1.5)
            expect(len(s.output()) == printed, "the sample kept printing while ghostd was frozen")
            why = ghost("why", "temp-humidity-sht3x")
            expect(re.search(r"temp-humidity-sht3x \(pid \d+\) is waiting for i2c-ghost \(pid \d+\)", why)
                   and re.search(r"i2c-ghost \(pid \d+\) is waiting for ghostd \(pid \d+\)", why)
                   and re.search(r"ghostd \(pid \d+\) is stopped", why),
                   "ghost why does not follow the chain to the stopped ghostd: %r" % why)
        finally:
            ghost("thaw", "ghostd")
        setv("climate", "temp", 31.5)
        out_has(s, r"Temp: 31\.50", 5)
    finally:
        s.stop()
    return ("froze ghostd: the sample waited REPLY blocked on i2c-ghost, and i2c-ghost on ghostd (pidin), "
            "and ghost why followed that chain to the stopped ghostd; thawed, it went on and read 31.50 C")


def prio_threads():
    """pidin, one dict per thread: pid, name, priority, state, and the pid it is blocked on (or "")."""
    rows = []
    for line in ghost("sh", 'pidin -F "%a %b %N %p %J %B"').splitlines():
        f = line.split()
        if len(f) >= 5 and f[0].isdigit() and re.match(r"\d+", f[3]):
            rows.append({"pid": f[0], "name": f[2], "prio": int(re.match(r"\d+", f[3]).group()),
                         "state": f[4], "on": f[5] if len(f) > 5 else ""})
    return rows


def t_priority():
    """Priority inheritance: the I2C driver serves a program at the program's own priority."""
    idle = sorted({r["prio"] for r in prio_threads() if r["name"].endswith("i2c-ghost")})
    expect(idle and 42 not in idle, "i2c-ghost is at priority %s before any program uses it" % idle)
    s = Sample("temp-humidity-sht3x", prio=42)
    try:
        out_has(s, r"Temp: 24\.50")
        ghost("freeze", "ghostd")
        try:
            time.sleep(1.0)
            rows = prio_threads()
            ghostd = {r["pid"] for r in rows if r["name"].endswith("ghostd")}
            sample = [r for r in rows if "sht3x" in r["name"]]
            serving = [r for r in rows if r["name"].endswith("i2c-ghost") and r["state"] in ("SEND", "REPLY")
                       and r["on"] in ghostd]
            expect(sample and any(r["prio"] == 42 for r in sample), "pidin does not show the sample at priority 42")
            expect(serving, "no i2c-ghost thread is waiting on ghostd")
            expect(serving[0]["prio"] == 42, "the i2c-ghost thread serving the sample runs at %d, not at the "
                                             "sample's 42" % serving[0]["prio"])
        finally:
            ghost("thaw", "ghostd")
        setv("climate", "temp", 31.5)
        out_has(s, r"Temp: 31\.50", 5)
    finally:
        s.stop()
    return ("idle, i2c-ghost's thread is at priority %s; serving a sample started at priority 42, it runs at 42 "
            "(pidin, with ghostd frozen mid-call), then the sample reads 31.50 C" % ", ".join(str(x) for x in idle))


def t_least_privilege():
    """ghostd gives up root once its names are registered, and still serves everything."""
    rows = [l.split() for l in ghost("sh", "pidin -p ghostd user").splitlines()]
    ids = [r[2:8] for r in rows if len(r) >= 8 and r[1].endswith("ghostd")]
    expect(len(ids) == 1, "ghostd is not running")
    expect(all(x == "1100" for x in ids[0]), "ghostd runs with uid, gid, euid, egid, suid, sgid %s, not 1100" % " ".join(ids[0]))
    log = ghost("sh", "cat /data/ghostboard/ghostd.log")
    expect("running as uid 1100; spawn, fork, setuid, path space" in log, "ghostd did not report locking root's abilities")
    s = Sample("temp-humidity-sht3x")
    out_has(s, r"Temp: 24\.50")
    setv("climate", "temp", 28)
    out_has(s, r"Temp: 28\.00", 5)
    s.stop()
    return "ghostd runs as uid and gid 1100 with root's abilities locked (pidin, and its own check), and still serves I2C and the bench"

# ---- The PCA9685 and motor HAT samples QNX merged on Dec 10, 2026 (#1, #10) ----

def servo(ch):
    for x in part("servos")["servos"]:
        if x["ch"] == ch:
            return x
    raise Failure("no servo on channel %d" % ch)


def t_pca9685():
    """QNX's PCA9685 servo controller, run as its README runs it."""
    s = Sample("pca9685-servo-controller", "-f 50 0 0 305")
    wait_for("servo 0 to get a pulse train", lambda: servo(0)["signal"], 6)
    p, a0 = part("servos"), servo(0)["angle"]
    s.stop()
    expect(abs(p["freq"] - 50.0) < 0.1, "PWM at %.2f Hz, expected 50" % p["freq"])
    expect(abs(a0 - 89.0) < 1.0, "servo 0 at %.1f degrees, expected 89 (1.49 ms)" % a0)
    s = Sample("pca9685-servo-controller", "-f 50 1 0 410")
    wait_for("servo 1 to get a pulse train", lambda: servo(1)["signal"], 6)
    a1 = servo(1)["angle"]
    s.stop()
    expect(abs(a1 - 135.0) < 1.0, "servo 1 at %.1f degrees, expected 135 (2.00 ms)" % a1)
    return "50 Hz PWM; servo 0 turns to 89 degrees (305 counts, 1.49 ms), servo 1 to 135 degrees (410 counts, 2.00 ms)"


def t_dc_motor():
    """QNX's Adafruit DC motor sample: motor 3 forwards, then backwards."""
    s = Sample("adafruit-dc-motor-test")
    seen = collect(lambda: round(part("hat")["dc"][0]["speed"]), 4.5, 0.05)
    s.stop()
    fwd = [v for v in seen if v > 0]
    back = [-v for v in seen if v < 0]
    expect(fwd and min(fwd) >= 24 and max(fwd) <= 40, "forward speeds %s, expected 25 to 39 %%" % fwd)
    # The sample asks for -75 % rising to -60 %. On the development branch the
    # motor ran at 25 to 40 % instead (finding M); the merged library has abs().
    expect(back and min(back) >= 59 and max(back) <= 76, "backward speeds %s, expected 75 down to 60 %%" % back)
    return "motor 3 runs forwards at %d to %d %% and backwards at %d to %d %%, as the sample asks" % (
        min(fwd), max(fwd), max(back), min(back))


def t_stepper():
    """QNX's Adafruit stepper sample: 200 full steps forwards, then 200 back."""
    s = Sample("adafruit-stepper-test")
    wait_for("the sample to finish", lambda: s.proc.poll() is not None, 30, 0.2)
    st = part("hat")["steppers"][0]
    s.stop()
    expect(st["slips"] == 0, "the field flipped half a turn %d times" % st["slips"])
    expect(abs(st["steps"]) < 0.01, "rotor ended %.2f steps from the start" % st["steps"])
    expect(st["reversals"] == 1, "the rotor changed direction %d times, expected once" % st["reversals"])
    expect(st["fwd"] >= 200 and st["back"] >= 200, "moves: %d forward, %d back" % (st["fwd"], st["back"]))
    return "stepper port 1 turns 200 full steps (one revolution) forwards and back to the start, no stall"


def t_pca9685_findings():
    """Findings H to L in the PCA9685 sample, and the same runs with docs/upstream/0005."""
    notes = []
    # H: no -f on a fresh chip. Auto-increment is still off, all four bytes land in LED0_ON_L.
    s = Sample("pca9685-servo-controller", "0 0 305")
    out_has(s, "Setting pin=0")
    time.sleep(0.3)
    p = part("servos")
    s.stop()
    expect(not p["autoinc"] and p["duty"][0] == 0, "expected auto-increment off and channel 0 still off")
    expect(any("all 4 data bytes went to LED0_ON_L" in l for l in buslog()), "no auto-increment note in the bus log")
    notes.append("H: without -f, auto-increment is off and channel 0 stays off")
    # I: -a 0x40 is read with atoi(): address 0, the general call address.
    s = Sample("pca9685-servo-controller", "-a 0x40 -f 50 0 0 305")
    out_has(s, "Failed to init")
    s.stop()
    expect(any("0x00 general call" in l for l in buslog()), "expected the writes to go to address 0x00")
    notes.append("I: -a 0x40 writes to address 0x00")
    # J: -f 20 wraps PRE_SCALE.
    s = Sample("pca9685-servo-controller", "-f 20 0 0 305")
    out_has(s, "Setting pin=0")
    f = part("servos")["freq"]
    s.stop()
    expect(abs(f - 124.6) < 0.5, "PWM at %.1f Hz after -f 20, expected the wrapped 124.6" % f)
    notes.append("J: -f 20 runs at %.1f Hz" % f)
    # K, L: soft reset writes LED0_ON_L; destroy() leaves ON = OFF on every channel.
    ghost("start", "pca9685-servo-controller")
    s = Sample("pca9685-servo-controller", "-f 50 0 0 305")
    wait_for("the sample to finish", lambda: s.proc.poll() is not None, 8, 0.2)
    s.stop()
    log = buslog()
    expect(not any("general call" in l for l in log), "the sample sent a general call")
    expect(any("i2c1 0x40 servos: write [06 00]" in l for l in log), "no write of 0 to register 0x06")
    expect(any("16 channels now have equal ON and OFF counts" in l for l in log), "no equal-counts note")
    notes.append("K: the soft reset is a write of 0 to LED0_ON_L; L: all 16 channels end with ON = OFF")
    # The same runs with patch 0005.
    ghost("start", "pca9685-servo-controller")
    s = Sample("pca9685-servo-controller-fixed", "0 0 305")
    out_has(s, "Setting pin=0")
    time.sleep(0.3)
    p = part("servos")
    s.stop()
    expect(p["autoinc"] and abs(p["duty"][0] - 305 / 4096) < 1e-4, "fixed build: channel 0 not at 305 counts")
    s = Sample("pca9685-servo-controller-fixed", "-a 0x40 -f 50 1 0 410")
    wait_for("servo 1 to get a pulse train", lambda: servo(1)["signal"], 6)
    a1 = servo(1)["angle"]
    s.stop()
    expect(abs(a1 - 135.0) < 1.0, "fixed build with -a 0x40: servo 1 at %.1f" % a1)
    log = buslog()
    expect(any("software reset (SWRST)" in l for l in log), "fixed build: no software reset")
    expect(not any("equal ON and OFF" in l for l in log), "fixed build: equal counts programmed")
    s = Sample("pca9685-servo-controller-fixed", "-f 20 0 0 305")
    out_has(s, "Failed to set frequency")
    s.stop()
    return "; ".join(notes) + ". With patch 0005 (pull request to QNX) all five are gone"


def t_motor_kit_findings():
    """Finding M as first reported and as QNX merged it; finding N, and the same runs with docs/upstream/0006."""
    def speeds(prog, throttles):
        ghost("start", "adafruit-dc-motor")
        s = Sample(prog, "3 " + " ".join(map(str, throttles)))
        got = []
        for t in throttles:
            out_has(s, "throttle %d: set" % t)
            time.sleep(0.5)
            got.append(round(part("hat")["dc"][0]["speed"]))
        s.stop()
        return got

    asked = [100, -100, -75, -10]
    got = speeds("motor-throttle", asked)
    expect(got == [100, 0, -25, -90], "QNX library: throttles %s gave speeds %s" % (asked, got))
    fixed = speeds("motor-throttle-merged", asked)
    expect(fixed == asked, "merged library: throttles %s gave speeds %s" % (asked, fixed))

    def steps(prog, style, n):
        ghost("start", "adafruit-stepper")
        s = Sample(prog, "%s %d" % (style, n))
        out_has(s, "stepped")
        time.sleep(0.3)
        st = part("hat")["steppers"][0]
        s.stop()
        return st

    bad = steps("stepper-steps", "interleave", -8)
    expect(bad["fwd"] > 0, "QNX library: no forward move while stepping backwards")
    dbl = steps("stepper-steps", "double", -4)
    good = steps("stepper-steps-fixed", "interleave", -8)
    expect(good["fwd"] == 0 and good["slips"] == 0 and abs(good["steps"] + 4) < 0.01,
           "patched library: interleave -8 moved %s" % good)
    gdbl = steps("stepper-steps-fixed", "double", -4)
    expect(abs(gdbl["steps"] + 3.5) < 0.01 and gdbl["fwd"] == 0, "patched library: double -4 moved %s" % gdbl)
    return ("M: throttle 100, -100, -75, -10 drove at %s %% on the development branch, %s as QNX merged it; N: 8 half steps back lurch forward %d times "
            "and stall %d time(s), 4 double steps back end at %.1f steps instead of -3.5 (patched: clean, %.1f)"
            % (got, fixed, bad["fwd"], bad["slips"], dbl["steps"], gdbl["steps"]))


TESTS = [
    # name, board, QNX sample directory, function
    ("led-blink", "led-blink", "led-blink", t_led_blink),
    ("led-button", "led-button", "led-button", t_led_button),
    ("eletromagnet-relay", "eletromagnet-relay", "eletromagnet-relay", t_relay),
    ("led-rgb", "led-rgb", "led-rgb-4-wire", t_led_rgb),
    ("pir-sensor", "pir-sensor", "pir-sensor", t_pir),
    ("7-segment-display", "7-segment-display", "7-segment-display", t_seg7),
    ("4-digit-7-segment", "4-digit-7-segment", "4-digit-7-segment-display", t_seg7x4),
    ("keypad-numeric", "keypad-numeric", "keypad-numeric", t_keypad),
    ("rotary-encoder", "rotary-encoder", "rotary-encoder", t_rotary),
    ("ultrasonic", "ultrasonic", "hc-sr04_ultrasonic_sensor", t_ultrasonic),
    ("servo", "servo", "servo", t_servo),
    ("motor-driver", "motor-driver", "motor-controller", t_motor),
    ("light-sensor-bh1750", "light-sensor-bh1750", "light-sensor-bh-1750", t_bh1750),
    ("temp-humidity-sht3x", "temp-humidity-sht3x", "temp-humidity-sht3x", t_sht3x),
    ("pcf8591-10kpot", "pcf8591", "pcf8591", t_pcf_pot),
    ("pcf8591-led-control", "pcf8591", "pcf8591", t_pcf_led),
    ("pcf8591-ggboard", "pcf8591", "pcf8591", t_pcf_gg),
    ("lcd-1602", "lcd-1602", "lcd-1602", t_lcd),
    ("sn3218a-rgb-led", "sn3218a-rgb-led", "sn3218a-rgb-led", t_sn3218),
    ("imu-bno055", "imu-bno055", "adafruit-imu-bno055", t_bno055),
    ("imu-icm20948", "imu-icm20948", "imu-icm20948", t_icm20948),
    ("led-max7219-matrix", "led-max7219-matrix", "led-max7219-matrix-8x8", t_max7219),
    ("mcp3008-joystick", "mcp3008-joystick", "mcp-3008-joystick", t_mcp3008),
    ("joystick-matrix-game", "joystick-matrix-game", "joystick-matrix-game", t_joystick_game),
    ("ws281x-rainbow", "ws281x-rainbow", "led-strip-matrix", strip_test("ws281x-rainbow")),
    ("fastled-rgb-set", "fastled", "led-strip-matrix", strip_test("fastled-rgb-set")),
    ("fastled-color-temp", "fastled", "led-strip-matrix", strip_test("fastled-color-temp")),
    ("fastled-demo-reel", "fastled", "led-strip-matrix", strip_test("fastled-demo-reel")),
    ("pca9685-servo-controller", "pca9685-servo-controller", "pca9685-servo-controller", t_pca9685),
    ("adafruit-dc-motor-test", "adafruit-dc-motor", "adafruit-dc-stepper-hat", t_dc_motor),
    ("adafruit-stepper-test", "adafruit-stepper", "adafruit-dc-stepper-hat", t_stepper),
]
EXTRA = [
    ("fault-unplug", "light-sensor-bh1750", "(GhostBoard feature)", t_fault_unplug),
    ("rover", "rover", "(GhostBoard feature)", t_rover),
    ("chip-mcp9808", "chip-mcp9808", "(GhostBoard feature)", t_chip_mcp9808),
    ("crash-recovery", "chip-mcp9808", "(GhostBoard feature)", t_crash_recovery),
    ("freeze", "temp-humidity-sht3x", "(GhostBoard feature)", t_freeze),
    ("least-privilege", "temp-humidity-sht3x", "(GhostBoard feature)", t_least_privilege),
    ("priority-inheritance", "temp-humidity-sht3x", "(GhostBoard feature)", t_priority),
    ("relay-fixed", "eletromagnet-relay", "(GhostBoard feature)", t_relay_fixed),
    ("pca9685-findings", "pca9685-servo-controller", "(GhostBoard feature)", t_pca9685_findings),
    ("motor-kit-findings", "adafruit-dc-motor", "(GhostBoard feature)", t_motor_kit_findings),
]



def main():
    args = sys.argv[1:]
    markdown = None
    if "--markdown" in args:
        i = args.index("--markdown")
        markdown = args[i + 1]
        del args[i:i + 2]
    tests = [t for t in TESTS + EXTRA if not args or any(a in t[0] for a in args)]
    results = []
    for name, board, sample_dir, fn in tests:
        sys.stdout.write("%-24s " % name)
        sys.stdout.flush()
        t0 = time.time()
        try:
            ghost("start", board)
            note = fn()
            ok = True
        except Failure as e:
            ok, note = False, str(e)
        except Exception as e:  # a crash in the harness is a failure too
            ok, note = False, "%s: %s" % (type(e).__name__, e)
        finally:
            try:
                ghost("sh", "slay -f %s >/dev/null 2>&1; true" % name)
            except Exception:
                pass
        results.append((name, sample_dir, ok, note))
        print("%s  %4.1fs  %s" % ("PASS" if ok else "FAIL", time.time() - t0, note))
    try:
        ghost("stop")
    except Exception:
        pass

    official = [r for r in results if r[1] != "(GhostBoard feature)"]
    passed = sum(1 for r in official if r[2])
    dirs = sorted(set(r[1] for r in official))
    dirs_ok = [d for d in dirs if all(r[2] for r in official if r[1] == d)]
    print("\n%d of %d official sample programs pass (%d of %d sample projects)."
          % (passed, len(official), len(dirs_ok), len(dirs)))


    if markdown:
        with open(markdown, "w") as f:
            f.write("# Conformance results\n\n")
            f.write("Generated by `tests/conformance/run.py` on %s. Do not edit by hand.\n\n" % time.strftime("%Y-%m-%d"))
            f.write("Target: QNX 8.0, QEMU " + os.environ.get("ARCH", "x86_64") + ". Samples: `github.com/qnx/Raspberry-Pi-Hardware-Component-Samples` at `4d3db29`, "
                    "built unmodified.\n\n")
            f.write("**%d of %d official sample programs pass** (%d of %d sample projects).\n\n"
                    % (passed, len(official), len(dirs_ok), len(dirs)))

            f.write("| Program | QNX sample project | Result | What was checked |\n|---|---|---|---|\n")
            for name, sample_dir, ok, note in results:
                f.write("| `%s` | %s | %s | %s |\n" % (name, sample_dir, "pass" if ok else "**FAIL**",
                                                      note.replace("|", "\\|").replace("\n", " ")))
    return 0 if all(r[2] for r in results) else 1


if __name__ == "__main__":
    sys.exit(main())
