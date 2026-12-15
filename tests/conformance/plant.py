#!/usr/bin/env python3
"""Plant bugs in QNX's own samples: does GhostBoard catch them?

GhostBoard is meant to test hardware programs before there is hardware. That
is worth something only if a program that is wrong fails its test. This
script plants one bug at a time in one of QNX's unmodified samples, of the
kind a person writing such a sample makes: a part on the wrong pin, two wires
swapped, a datasheet factor left out, a register at the wrong address. It
builds the sample with the bug the way tools/build-samples.sh builds it, puts
it on the target in place of the real one, runs that sample's conformance
check, and puts the real sample back. A bug is caught if the check fails.

Usage:
    make samples && tools/ghost up && tools/ghost deploy
    tests/conformance/plant.py [--markdown docs/planted-sample-bugs.md]

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
GHOST = os.path.join(ROOT, "tools", "ghost")
H = "third_party/hcs"
GPIO = H + "/common/rpi_gpio/rpi_gpio.c"
I2C = H + "/common/rpi_i2c/rpi_i2c.c"
SPI = H + "/common/rpi_spi/rpi_spi.c"
INC = ["-I" + H + d for d in ("/common/system/gpio", "/common/rpi_gpio/public", "/common/rpi_i2c/public",
                              "/common/rpi_spi/public")]

# what the bug does, the sample (program and check), its source, the library it links, the line, the line with the bug
BUGS = [
    ("the LED is driven on the wrong pin", "led-blink", "led-blink/c/src/led-blink.c", GPIO,
     "#define GPIO_PIN GPIO16", "#define GPIO_PIN GPIO26"),
    ("the button is read on the wrong pin", "led-button", "led-button/c/src/led-button.c", GPIO,
     "#define BUTTON_GPIO_PIN GPIO20", "#define BUTTON_GPIO_PIN GPIO21"),
    ("the motion sensor is read on the wrong pin", "pir-sensor", "pir-sensor/c/src/pir-sensor.c", GPIO,
     "#define GPIO_PIR_PIN       21", "#define GPIO_PIR_PIN       12"),
    ("two keypad columns are swapped", "keypad-numeric", "keypad-numeric/c/src/keypad-numeric.c", GPIO,
     "#define COL_PINS  {12, 16, 20, 21}", "#define COL_PINS  {12, 20, 16, 21}"),
    ("the encoder's two wires are swapped", "rotary-encoder", "rotary-encoder/c/src/rotary-encoder.c", GPIO,
     "#define CLK_GPIO GPIO17\n #define DT_GPIO GPIO18", "#define CLK_GPIO GPIO18\n #define DT_GPIO GPIO17"),
    ("one segment of the display is on the wrong pin", "7-segment-display",
     "7-segment-display/c/src/7-segment-display.c", GPIO, "#define SEG_G GPIO6", "#define SEG_G GPIO5"),
    ("the relay is driven on the wrong pin", "eletromagnet-relay", "eletromagnet-relay/c/src/eletromagnet-relay.c",
     GPIO, "#define RELAY_GPIO_PIN GPIO17", "#define RELAY_GPIO_PIN GPIO27"),
    ("the echo's round trip is not halved", "ultrasonic", "hc-sr04_ultrasonic_sensor/c/src/Ultrasonic.c", GPIO,
     "*distance = (pulse_duration_us * SPEED_OF_SOUND_CM_PER_US) / 2.0;",
     "*distance = pulse_duration_us * SPEED_OF_SOUND_CM_PER_US;"),
    ("the speed of sound at 15 °C, not 20 °C: distances 0.9 % short", "ultrasonic",
     "hc-sr04_ultrasonic_sensor/c/src/Ultrasonic.c", GPIO,
     "#define SPEED_OF_SOUND_CM_PER_US 0.0343", "#define SPEED_OF_SOUND_CM_PER_US 0.0340"),
    ("the servo's 0-degree pulse width is left out", "servo", "servo/c/src/servo.c", GPIO,
     "2.5 + (angle * (MAX_ANGLE_180_PERCENT - MIN_ANGLE_0_PERCENT) / 180.0)",
     "(angle * (MAX_ANGLE_180_PERCENT - MIN_ANGLE_0_PERCENT) / 180.0)"),
    ("the datasheet's 1.2 lux factor is left out", "light-sensor-bh1750",
     "light-sensor-bh-1750/c/src/light-sensor-bh-1750.c", I2C, "return lux / 1.2;", "return lux;"),
    ("the temperature formula of another Sensirion sensor (SHT2x)", "temp-humidity-sht3x",
     "temp-humidity-sht3x/c/src/temp-humidity-sht3x.c", I2C,
     "float temperature = -45.0f + 175.0f * (float)rawTemp / 65535.0f;",
     "float temperature = -46.85f + 175.72f * (float)rawTemp / 65535.0f;"),
    ("the ADC reads input 1, not input 0", "pcf8591-10kpot", "pcf8591/pcf8591-10kpot/c/pcf8591-10kpot.c", I2C,
     "#define PCF8591_AIN0 0x40", "#define PCF8591_AIN0 0x41"),
    ("the display's second line is at a 4-line display's address", "lcd-1602", "lcd-1602/c/src/lcd-1602.c", I2C,
     "#define LCD_LINE_2 0xC0", "#define LCD_LINE_2 0x90"),
    ("Euler angles are scaled as radians, not degrees", "imu-bno055", "adafruit-imu-bno055/c/src/imu-bno055.c",
     I2C, "#define BNO055_EULER_DIVISOR    16.0", "#define BNO055_EULER_DIVISOR    900.0"),
    ("the LED driver's update latch is at the wrong register", "sn3218a-rgb-led",
     "sn3218a-rgb-led/c/src/sn3218a-rgb-led.c", I2C,
     "#define REG_UPDATE         0x16", "#define REG_UPDATE         0x15"),
    ("the ADC is asked for a differential reading, not single-ended", "mcp3008-joystick",
     "mcp-3008-joystick/c/src/mcp-3008-joystick.c", SPI,
     "write_buffer[1] = (MCP3008_SGL_DIFF | channel) << 4;", "write_buffer[1] = channel << 4;"),
    ("the matrix's scan-limit register is at the wrong address", "led-max7219-matrix",
     "led-max7219-matrix-8x8/c/src/led-max7219-matrix-8x8.c", SPI,
     "#define CMD_SCANLIMIT  0x0B", "#define CMD_SCANLIMIT  0x0D"),
]

# Why a bug that was not caught was not.
NOT_CAUGHT = {
    "the speed of sound at 15 °C, not 20 °C: distances 0.9 % short":
        "not caught: at 50 and 120 cm the readings are 0.4 and 1.1 cm short, inside the check's 3 cm",
}


def ghost(*args, timeout=300):
    r = subprocess.run([GHOST] + list(args), capture_output=True, text=True, timeout=timeout)
    if r.returncode != 0:
        raise RuntimeError("ghost %s failed: %s" % (" ".join(args), (r.stderr or r.stdout).strip()))
    return r.stdout


def build(tmp, name, rel, lib, old, new):
    """Build one sample as tools/build-samples.sh does, with one line changed. Returns the binary."""
    path = os.path.join(ROOT, H, rel)
    src = open(path).read()
    assert src.count(old) == 1, "%s: the line to change is not there once: %s" % (rel, old)
    mutated = os.path.join(tmp, os.path.basename(rel))
    with open(mutated, "w") as f:
        f.write(src.replace(old, new))
    out = os.path.join(tmp, name)
    cmd = ["qcc", "-Vgcc_ntox86_64", "-O1", "-w"] + INC + ["-I" + os.path.dirname(os.path.join(H, rel)),
                                                         mutated, lib, "-o", out, "-lm"]
    r = subprocess.run(["bash", "-c", 'source "$QNX_ENV" >/dev/null 2>&1; exec "$@"', "qcc"] + cmd, cwd=ROOT,
                       capture_output=True, text=True,
                       env=dict(os.environ, QNX_ENV=os.path.expanduser("~/qnx800/qnxsdp-env.sh")))
    if r.returncode != 0:
        raise RuntimeError("%s did not build with the bug: %s" % (name, (r.stderr or r.stdout)[-400:]))
    return out


def check(name):
    """Run the sample's conformance check. Returns (passed, what it said when it failed)."""
    r = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), name], capture_output=True, text=True,
                       timeout=300)
    failed = [re.sub(r"^\S+\s+FAIL\s+[\d.]+s\s+", "", l.strip()) for l in r.stdout.splitlines() if " FAIL " in l]
    return r.returncode == 0, (failed[0] if failed else "exit %d" % r.returncode)


def main():
    args = sys.argv[1:]
    markdown = args[args.index("--markdown") + 1] if "--markdown" in args else None
    tmp = tempfile.mkdtemp(prefix="ghostboard-sample-plant-")
    real = os.path.join(ROOT, "build", "x86_64", "samples")
    rows = []
    try:
        for what, name, rel, lib, old, new in BUGS:
            sys.stdout.write("%-64s " % what)
            sys.stdout.flush()
            binary = build(tmp, name, rel, lib, old, new)
            ghost("put", binary)
            try:
                passed, said = check(name)
            finally:
                ghost("put", os.path.join(real, name))
                os.remove(binary)
            rows.append({"bug": what, "sample": name, "file": rel, "old": old, "new": new, "caught": not passed,
                         "how": "" if passed else said})
            print("caught" if not passed else "NOT caught", flush=True)
    finally:
        try:
            ghost("stop")
        except Exception:
            pass
        shutil.rmtree(tmp, ignore_errors=True)
    caught = sum(r["caught"] for r in rows)
    print("\n%d of %d bugs planted in QNX's samples were caught by GhostBoard's conformance checks."
          % (caught, len(rows)))
    if os.path.isdir(os.path.join(ROOT, "build")):
        with open(os.path.join(ROOT, "build", "sample-plant.json"), "w") as f:
            json.dump({"caught": caught, "total": len(rows), "rows": rows}, f, indent=1)
    if markdown:
        write_markdown(markdown, rows)
    return 0 if caught == len(rows) else 1


def write_markdown(path, rows):
    caught = sum(r["caught"] for r in rows)
    samples = sorted(set(r["sample"] for r in rows))
    with open(path, "w") as f:
        f.write("# Bugs planted in QNX's samples\n\n")
        # REUSE-IgnoreStart
        f.write("<!-- SPDX-FileCopyrightText: 2026 Mohit Rawat -->\n")
        f.write("<!-- SPDX-License-Identifier: Apache-2.0 -->\n\n")
        # REUSE-IgnoreEnd
        f.write("Written by [`tests/conformance/plant.py`](../tests/conformance/plant.py). GhostBoard is meant to "
                "test hardware programs before there is hardware, so a program that is wrong has to fail its test. "
                "One bug at a time, of the kind a person writing such a sample makes, was planted in one of QNX's "
                "unmodified samples. The sample was built with it as `tools/build-samples.sh` builds it, put on the "
                "target in place of the real one, and its conformance check was run. The real sample went back "
                "afterwards.\n\n")
        f.write("**%d of %d bugs in %d of QNX's samples were caught.**\n\n" % (caught, len(rows), len(samples)))
        f.write("| The bug | Sample | The line, changed | What the check said |\n|---|---|---|---|\n")
        for r in rows:
            new = r["new"].replace("\n", " ").replace("|", "\\|")
            said = (r["how"] if r["caught"] else NOT_CAUGHT.get(r["bug"], "not caught")).replace("|", "\\|")
            f.write("| %s | `%s` | `%s` | %s |\n" % (r["bug"], r["sample"], new, said))


if __name__ == "__main__":
    sys.exit(main())
