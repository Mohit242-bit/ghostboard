#!/usr/bin/env python3
"""Record a GhostBoard session on a QNX target, for replay without QNX.

A recording holds everything the bench showed: the board state as ghostd
streamed it, every bus log line, what each program printed on its terminal,
and captions, all with timestamps. The bench page replays it with
?replay=<file>, so anyone can watch a real QNX run in a browser.

Usage:
    tools/ghost up && tools/ghost deploy
    tools/record_session.py                 # every scene
    tools/record_session.py sht3x crash     # scenes whose name contains a word

Writes docs/demo/recordings/<scene>.json and docs/demo/recordings/index.json.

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

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests", "conformance"))
from run import GHOST, HTTP, ghost, setv  # noqa: E402

OUT = os.path.join(ROOT, "docs", "demo", "recordings")
MIN_FRAME_S = 0.04          # at most 25 board frames a second


class Recorder:
    def __init__(self, name, title):
        self.name, self.title = name, title
        self.t0 = time.time()
        self.frames, self.log, self.out, self.captions = [], [], [], []
        self.stop_flag = False
        self.log_after = 0
        self.procs = []
        self.mark = 0
        self.check = None       # (line, time) -> note for a printed line that is wrong, or None
        self.lock = threading.Lock()

    def now(self):
        return round(time.time() - self.t0, 3)

    # The board, as ghostd streams it to the bench.
    def _stream(self):
        while not self.stop_flag:
            try:
                with urllib.request.urlopen(HTTP + "/api/events", timeout=10) as r:
                    last, last_key = 0.0, None
                    clock = None        # (wall time, board time) of the first frame
                    for raw in r:
                        if self.stop_flag:
                            return
                        line = raw.decode("utf-8", "replace").strip()
                        if not line.startswith("data: "):
                            continue
                        st = json.loads(line[6:])
                        # Timestamp with ghostd's own clock: a frame may arrive late,
                        # but its board time says when the state really changed.
                        if clock is None or st["time"] < clock[1]:
                            clock = (self.now(), st["time"])
                        t = round(clock[0] + st["time"] - clock[1], 3)
                        key = json.dumps([st["pins"], st["parts"]], sort_keys=True)
                        if key == last_key:
                            continue
                        frame = {"t": t, "title": st["title"], "pins": st["pins"], "parts": st["parts"]}
                        with self.lock:
                            if self.frames and t - last < MIN_FRAME_S:
                                # A burst: keep the newest state at the burst's start
                                # time, never drop it (an LED change right after a
                                # button edge must not be lost).
                                frame["t"] = self.frames[-1]["t"]
                                self.frames[-1] = frame
                            else:
                                self.frames.append(frame)
                                last = t
                        last_key = key
            except Exception:
                time.sleep(0.2)     # ghostd restarting, for example

    def _pull_log(self):
        try:
            with urllib.request.urlopen("%s/api/log?after=%d" % (HTTP, self.log_after), timeout=5) as r:
                rows = json.load(r)
        except Exception:
            return
        t = self.now()
        with self.lock:
            for e in rows:
                self.log_after = max(self.log_after, e["seq"])
                self.log.append({"t": t, "text": e["text"]})

    def _logs(self):
        while not self.stop_flag:
            self._pull_log()
            time.sleep(0.1)

    def start(self):
        threading.Thread(target=self._stream, daemon=True).start()
        threading.Thread(target=self._logs, daemon=True).start()
        time.sleep(0.5)

    # Programs, run on a terminal on the target, output timestamped.
    def run(self, program, args=""):
        ghost("sh", "mkdir -p /data/ghostboard/run")
        cmd = "cd /data/ghostboard/run && exec /data/ghostboard/samples/%s %s" % (program, args)
        p = subprocess.Popen([GHOST, "tty", cmd], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT)
        with self.lock:
            self.out.append({"t": self.now(), "text": "$ %s\n" % program, "cmd": True})
            self.mark = len(self.out)       # wait_out() looks only at what this run prints

        def read():
            for chunk in iter(lambda: p.stdout.read1(4096), b""):
                text = chunk.decode("utf-8", "replace").replace("\r\n", "\n")
                with self.lock:
                    self.out.append({"t": self.now(), "text": text})
        threading.Thread(target=read, daemon=True).start()
        self.procs.append((program, p))
        return p

    def stop_program(self, program):
        running = False
        for name, p in self.procs:
            if name == program and p.poll() is None:
                running = True
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
        ghost("sh", "slay -f %s >/dev/null 2>&1; true" % program)
        if running:     # a program that already exited needs no ^C
            self.out.append({"t": self.now(), "text": "^C\n", "cmd": True})

    def wait_out(self, text, timeout=10.0):
        """Wait until a program on the terminal has printed text."""
        end = time.time() + timeout
        while time.time() < end:
            with self.lock:
                if text in "".join(o["text"] for o in self.out[self.mark:]):
                    return True
            time.sleep(0.05)
        raise RuntimeError("timed out waiting for %r" % text)

    def wait_line(self, pred, timeout=10.0):
        """Wait until the running program prints a line for which pred is true."""
        end = time.time() + timeout
        while time.time() < end:
            with self.lock:
                for line in "".join(o["text"] for o in self.out[self.mark:]).split("\n"):
                    if pred(line):
                        return line
            time.sleep(0.05)
        raise RuntimeError("timed out waiting for a matching line")

    def wait_exit(self, program, timeout=15.0):
        for name, p in self.procs:
            if name == program:
                p.wait(timeout=timeout)

    def caption(self, text):
        self.captions.append({"t": self.now(), "text": text})

    def shell(self, text, *args):
        """A host command shown on the terminal, then run (tools/ghost ...)."""
        self.out.append({"t": self.now(), "text": "$ %s\n" % text, "cmd": True})
        r = ghost(*args)
        if r.strip():
            self.out.append({"t": self.now(), "text": r if r.endswith("\n") else r + "\n"})

    def finish(self):
        for name, _ in self.procs:
            self.stop_program(name)
        time.sleep(0.5)
        self.stop_flag = True
        self._pull_log()
        rec = {
            "name": self.name, "title": self.title,
            "recorded": time.strftime("%Y-%m-%d"),
            "target": "QNX 8.0, QEMU x86_64",
            "duration": self.now(),
            "frames": self.frames, "log": self.log, "out": self.out, "captions": self.captions,
        }
        if self.check:
            # One entry per printed line, so a wrong one can carry a note for the replay.
            lines = []
            for o in self.out:
                if o.get("cmd"):
                    lines.append(o)
                    continue
                pieces = o["text"].split("\n")
                if o["text"].endswith("\n"):
                    pieces.pop()            # the empty piece after the last newline
                for line in pieces:
                    e = {"t": o["t"], "text": line + "\n"}
                    note = self.check(line, o["t"])
                    if note:
                        e["note"] = note
                    lines.append(e)
                if not o["text"].endswith("\n") and lines:
                    lines[-1]["text"] = lines[-1]["text"][:-1]
            rec["out"] = [e for e in lines if e["text"] or e.get("cmd")]
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, self.name + ".json"), "w") as f:
            json.dump(rec, f, separators=(",", ":"))
        return rec


# ---------------------------------------------------------------- scenes

def scene_button():
    ghost("start", "led-button")
    r = Recorder("button", "A button press reaches QNX's led-button sample as a pulse")
    r.start()
    r.caption("QNX's own led-button sample, unmodified, on QNX 8.0. No Raspberry Pi.")
    r.run("led-button")
    time.sleep(2)
    for i, hold in enumerate((900, 400, 900)):
        r.caption("Press %d: each edge reaches the program as a pulse, and the LED is on while the button is held."
                  % (i + 1))
        setv("btn1", "click", hold)
        time.sleep(1.8)
    return r


def scene_sht3x():
    ghost("start", "temp-humidity-sht3x")
    r = Recorder("sht3x-noise", "Electrical noise: QNX's SHT3x sample prints corrupted readings; with a CRC check it does not")
    r.start()
    r.caption("QNX's temp-humidity-sht3x sample reads a virtual SHT3x over I2C.")
    r.run("temp-humidity-sht3x")
    time.sleep(2.5)
    r.caption("Move the temperature: the program follows, to 0.01 °C.")
    for v in (26, 28, 30):
        setv("climate", "temp", v)
        time.sleep(1.0)
    time.sleep(1)
    r.caption("Now inject noise: one bit flipped in half of the readings.")
    setv("climate", "fault_seed", 7)
    setv("climate", "fault_rate", 0.5)

    fault_t = [1e9]

    def wrong(line, t):
        """Only readings printed while the fault is on are checked: the sensor is at 30 °C, 45 %."""
        m = re.search(r"Temp: ([-\d.]+).C, Humidity: ([-\d.]+)%", line)
        if t >= fault_t[0] and m and (abs(float(m.group(1)) - 30.0) > 0.005 or abs(float(m.group(2)) - 45.0) > 0.05):
            return "wrong: the sensor is at 30.00 °C, 45 %"
        return None
    r.check = wrong
    r.shell("tools/ghost fault climate bitflip 0.5", "fault", "climate", "bitflip", "0.5")
    fault_t[0] = r.now()
    with r.lock:
        r.mark = len(r.out)
    r.wait_line(lambda l: wrong(l, 1e9) is not None and "Temp: 30.00" not in l, timeout=12)
    r.caption("Wrong temperatures, printed as valid. The sensor sends a CRC; the sample never checks it.")
    time.sleep(6)
    r.stop_program("temp-humidity-sht3x")
    r.caption("The same sample with a 12-line CRC check (patch 0002, sent to QNX as PR #4):")
    r.run("temp-humidity-sht3x-crc")
    time.sleep(8)
    r.caption("Same seeded fault: every damaged reading is caught and discarded.")
    time.sleep(2)
    ghost("fault", "climate", "none")
    return r


def scene_crash():
    ghost("start", "chip-mcp9808")
    r = Recorder("crash", "Kill the I2C driver: QNX's SLM restarts it, the program carries on")
    r.start()
    r.caption("A temperature sensor read once a second. The I2C driver is a process, supervised by QNX's SLM.")
    r.run("mcp9808")
    time.sleep(3)
    setv("temp", "temp", 30)
    time.sleep(2)
    r.caption("Kill the I2C driver the hard way.")
    r.shell("tools/ghost crash i2c-ghost", "crash", "i2c-ghost")
    time.sleep(2.5)
    r.caption("SLM started a new driver. The program reopened the bus and goes on.")
    setv("temp", "temp", 31.5)
    time.sleep(4)
    return r


def scene_relay():
    ghost("start", "eletromagnet-relay")
    r = Recorder("relay", "A 40 ms tap leaves the relay sample's electromagnet energized")
    r.start()
    r.caption("QNX's eletromagnet-relay sample: the magnet should be on only while the button is held.")
    r.run("eletromagnet-relay")
    time.sleep(2)
    r.caption("Hold the button for 0.4 s: on, then off. Correct.")
    setv("btn", "click", 400)
    time.sleep(2)
    r.caption("Now a quick 40 ms tap...")
    setv("btn", "click", 40)
    time.sleep(2.5)
    r.caption("...and the 12 V magnet stays energized. The release came within the 100 ms debounce and was ignored.")
    time.sleep(2)
    r.stop_program("eletromagnet-relay")
    r.caption("With patch 0004 (PR #6 to QNX), the relay follows the button:")
    r.run("eletromagnet-relay-fixed")
    time.sleep(1.5)
    for hold in (400, 40, 15):
        setv("btn", "click", hold)
        time.sleep(1.2)
    r.caption("Off after every press, however short.")
    time.sleep(1.5)
    return r


def scene_rover():
    ghost("start", "rover")
    r = Recorder("rover", "A QNX control program drives a robot that does not exist")
    r.start()
    r.caption("examples/rover: a QNX program reads the sonar and the compass, and drives two motors.")
    r.run("rover")
    time.sleep(14)
    r.caption("Unplug the sonar: the program stops the motors, and drives on when the echo returns.")
    setv("sonar", "fault", 1)
    time.sleep(3)
    setv("sonar", "fault", 0)
    time.sleep(5)
    return r


def scene_servo():
    ghost("start", "pca9685-servo-controller")
    r = Recorder("servo-pr1", "QNX's PCA9685 servo sample: leave out -f and a channel sticks on")
    r.start()
    r.caption("QNX's PCA9685 servo controller (merged Dec 10 as pull request #1), unmodified on QNX 8.0.")
    r.run("pca9685-servo-controller", "-f 50 0 0 205")
    r.wait_exit("pca9685-servo-controller")
    r.caption("As the README says: 50 Hz, servo 0 to 45 degrees.")
    r.run("pca9685-servo-controller", "-f 50 1 0 410")
    r.wait_exit("pca9685-servo-controller")
    time.sleep(0.5)
    r.caption("Now leave out -f. init() left register auto-increment off, so the 4-byte write lands in one register.")
    time.sleep(1.5)
    r.run("pca9685-servo-controller", "0 0 305")
    r.wait_out("Setting pin=0 to on=0 off=305")
    time.sleep(0.4)
    r.caption("Channel 0 is now at 99.98 % duty: stale values in the registers the write never reached. No servo can follow that.")
    r.wait_exit("pca9685-servo-controller")
    time.sleep(1.0)
    r.caption("With the fix sent to QNX as pull request #11 (auto-increment on from the start):")
    r.run("pca9685-servo-controller-fixed", "0 0 305")
    r.wait_exit("pca9685-servo-controller-fixed")
    r.run("pca9685-servo-controller-fixed", "-f 50 0 0 305")
    r.wait_out("off=305", 10)
    time.sleep(0.3)
    r.caption("The channel gets exactly what was asked for: servo 0 to 89 degrees.")
    r.wait_exit("pca9685-servo-controller-fixed")
    time.sleep(0.8)
    return r


def scene_motor():
    ghost("start", "motor-hat-demo")
    r = Recorder("motor-reverse", "QNX's new motor library, before its merge: 10 % reverse ran at 90 %, full reverse stopped")
    r.start()
    r.caption("QNX's library for the Adafruit DC & Stepper Motor HAT, as it was on its development branch before QNX merged it, on QNX 8.0. The HAT is virtual.")
    r.run("motor-throttle", "3 50 -10 -100")
    r.wait_out("throttle 50: set")
    r.caption("Throttle 50: forwards at 50 %. Correct.")
    r.wait_out("throttle -10: set")
    r.caption("Throttle -10, gentle reverse... the motor runs backwards at 90 %.")
    r.wait_out("throttle -100: set")
    r.caption("Throttle -100, full reverse: the motor stops. A negative duty cycle wrapped when it became a uint16_t.")
    r.wait_exit("motor-throttle")
    r.caption("The library as QNX merged it on Dec 10, with abs() in that line:")
    r.run("motor-throttle-merged", "3 50 -10 -100")
    r.wait_out("throttle -10: set")
    r.caption("-10 % is -10 %.")
    r.wait_out("throttle -100: set")
    r.caption("And full reverse is full reverse.")
    r.wait_exit("motor-throttle-merged")
    time.sleep(0.5)
    return r


def scene_stepper():
    ghost("start", "motor-hat-demo")
    r = Recorder("stepper-backwards", "QNX's stepper library: stepping backwards past the start, it lurches forwards")
    r.start()
    r.caption("Eight half steps backwards from the start, with QNX's motor library as written. Watch the rotor.")
    r.run("stepper-steps", "interleave -8 500")
    r.wait_out("stepped", 15)
    r.caption("It ended in the right place, but lurched forwards on the way and flipped the field once: "
              "C's / rounds toward zero, Python's // rounds down.")
    r.wait_exit("stepper-steps")
    time.sleep(0.5)
    r.caption("The same eight half steps with the fix sent to QNX as pull request #12 (round down, as Python does):")
    r.run("stepper-steps-fixed", "interleave -8 500")
    r.wait_out("stepped", 15)
    r.caption("Backwards all the way.")
    r.wait_exit("stepper-steps-fixed")
    time.sleep(0.5)
    return r


def scene_proof():
    ghost("start", "led-button")
    r = Recorder("qnx-proof", "This is QNX 8.0: GhostBoard's drivers are QNX processes, and QNX's own sample runs unmodified")
    r.start()
    r.caption("A QNX 8.0 target in QEMU. Every command below runs on it.")
    r.shell("uname -a", "sh", "uname -a")
    time.sleep(2.2)
    r.caption("GhostBoard's virtual hardware: three QNX processes, started and watched by QNX's SLM.")
    r.shell('pidin -F "%a %N" | grep -E "slm|ghost"', "sh", 'pidin -F "%a %N" | grep -E "slm|ghost"')
    time.sleep(2.8)
    r.caption("They answer on the Raspberry Pi's own device paths: GPIO, I2C and SPI.")
    r.shell("ls /dev/gpio/msg /dev/i2c1 /dev/io-spi", "sh", "ls /dev/gpio/msg /dev/i2c1 /dev/io-spi")
    time.sleep(2.8)
    r.caption("QNX's own led-button sample, unmodified. Press the virtual button: the LED is on while it is held.")
    r.run("led-button")
    time.sleep(1.5)
    for hold in (900, 900):
        setv("btn1", "click", hold)
        time.sleep(1.7)
    return r


def scene_pi4():
    os.environ["GHOST_I2C"] = "bsp"         # QNX's own Raspberry Pi 4 I2C driver (make bsp)
    try:
        ghost("start", "light-sensor-bh1750")
        ghost("bsc", "none")
        r = Recorder("pi4-driver", "QNX's own Raspberry Pi 4 I2C driver on GhostBoard, and two faults it mishandles")
        r.start()
        r.caption("In place of GhostBoard's I2C driver: QNX's own Raspberry Pi 4 driver, i2c-bcm2711, built unchanged.")
        r.shell('pidin -F "%a %N" | grep -E "ghostd|bcm2711"', "sh", 'pidin -F "%a %N" | grep -E "ghostd|bcm2711"')
        time.sleep(2.2)
        r.caption("It drives our model of the Pi's I2C chip, register by register. The light sensor reads 300 lux.")
        r.run("light-sensor-bh1750")
        r.wait_out("lux: 300")
        time.sleep(2.6)

        moved = [1e9]
        failed = [1e9]

        def wrong(line, t):
            if t >= moved[0] + 0.4 and line.strip() == "lux: 300":
                return "stale: the sensor reads 1234 lux"
            if t >= failed[0] and "Input/output error" in line:
                return "false error: the sensor answered, read [05 C9] = 1234 lux"
            return None
        r.check = wrong
        r.caption("Fault 1: the sensor holds the clock past the controller's timeout. Then the light goes up to 1234 lux.")
        r.shell("tools/ghost bsc clkt", "bsc", "clkt")
        time.sleep(0.8)
        setv("light", "lux", 1234)
        moved[0] = r.now()
        time.sleep(2.2)
        r.caption("No data comes back, yet the driver reports success: the sample keeps printing the old reading.")
        time.sleep(3.4)
        r.stop_program("light-sensor-bh1750")
        r.shell("tools/ghost bsc none", "bsc", "none")
        time.sleep(0.3)
        r.caption("Fault 2: the driver's thread is held for 2 ms just after it starts a transfer.")
        r.run("light-sensor-bh1750")
        r.wait_out("lux: 1234")
        time.sleep(2.4)
        failed[0] = r.now()
        r.shell("tools/ghost bsc preempt 2000", "bsc", "preempt", "2000")
        r.wait_exit("light-sensor-bh1750")
        r.caption("The sensor answered (see the bus log), but the driver missed its own wake-up and reported an error.")
        time.sleep(3.4)
        ghost("bsc", "none")
        r.caption("Both are in the BSP's I2C driver, not in the QNX OS. A 15-line fix removes both.")
        time.sleep(2.8)
        return r
    finally:
        os.environ.pop("GHOST_I2C", None)


def scene_pi4_spi():
    os.environ["GHOST_SPI"] = "bsp"         # QNX's own Raspberry Pi 4 SPI driver (make bsp)
    try:
        ghost("start", "joystick-matrix-game")
        ghost("spi", "none")
        r = Recorder("pi4-spi-driver", "QNX's own Raspberry Pi 4 SPI driver on GhostBoard, and the clock it gets wrong")
        r.start()
        r.caption("In place of GhostBoard's SPI driver: QNX's own Raspberry Pi 4 driver, spi-bcm2711, built unchanged.")
        r.shell('pidin -F "%a %N" | grep -E "ghostd|bcm2711"', "sh", 'pidin -F "%a %N" | grep -E "ghostd|bcm2711"')
        time.sleep(2.2)
        r.caption("It drives our model of the Pi's SPI controller, register by register. QNX's joystick game: "
                  "an MCP3008 and a MAX7219 on one bus.")
        r.run("joystick-matrix-game")
        time.sleep(1.6)
        for x, y in ((1023, 512), (512, 1023), (0, 512), (512, 512)):
            setv("joystick", "x", x)
            setv("joystick", "y", y)
            time.sleep(0.9)
        r.stop_program("joystick-matrix-game")
        time.sleep(0.4)
        r.caption("QNX's joystick sample sets the MCP3008 to 1 MHz, its LED matrix sample sets the MAX7219 to 10 MHz. "
                  "A probe does both, then reads the MCP3008.")
        r.run("spi-rates", "2")
        r.wait_exit("spi-rates")
        time.sleep(1.2)
        r.caption("The bus log: the MCP3008 was read at 10 MHz, faster than it is rated for. "
                  "The controller has one clock for both chip selects, and the driver sets it only at set-up.")
        time.sleep(4.2)
        r.caption("The same probe, on the driver with a 16-line fix that sets each device's own clock at the start of each transfer.")
        os.environ["GHOST_SPI"] = "bsp-fixed"
        r.shell("GHOST_SPI=bsp-fixed tools/ghost start joystick-matrix-game", "start", "joystick-matrix-game")
        with r.lock:
            r.log_after = 0                 # ghostd restarted: its log starts again
        time.sleep(1.0)
        r.run("spi-rates", "2")
        r.wait_exit("spi-rates")
        time.sleep(1.2)
        r.caption("Now the MCP3008 is read at 1 MHz. The defect is in the BSP's SPI driver, not in the QNX OS.")
        time.sleep(3.4)
        return r
    finally:
        os.environ.pop("GHOST_SPI", None)


SCENES = [("qnx-proof", scene_proof), ("button", scene_button), ("sht3x-noise", scene_sht3x), ("crash", scene_crash),
          ("relay", scene_relay), ("rover", scene_rover), ("servo-pr1", scene_servo),
          ("motor-reverse", scene_motor), ("stepper-backwards", scene_stepper), ("pi4-driver", scene_pi4),
          ("pi4-spi-driver", scene_pi4_spi)]


def main():
    args = sys.argv[1:]
    index_path = os.path.join(OUT, "index.json")
    index = {}
    if os.path.exists(index_path):
        index = {s["name"]: s for s in json.load(open(index_path))}
    for name, fn in SCENES:
        if args and not any(a in name for a in args):
            continue
        sys.stdout.write("%-12s " % name)
        sys.stdout.flush()
        rec = fn().finish()
        index[name] = {"name": name, "title": rec["title"], "duration": rec["duration"], "recorded": rec["recorded"]}
        print("%5.1f s, %d frames, %d log lines, %d output chunks" % (
            rec["duration"], len(rec["frames"]), len(rec["log"]), len(rec["out"])))
    ghost("stop")
    order = [n for n, _ in SCENES]
    with open(index_path, "w") as f:
        json.dump(sorted(index.values(), key=lambda s: order.index(s["name"]) if s["name"] in order else 99), f, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
