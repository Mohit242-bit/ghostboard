#!/bin/bash
# Build QNX's official hardware samples, unmodified, for the conformance suite.
# Sources come from third_party/hcs (see tools/fetch-third-party.sh).
# SPDX-License-Identifier: Apache-2.0
set -e
ARCH="${1:-x86_64}"
cd "$(dirname "$0")/.."
H=third_party/hcs
OUT=build/$ARCH/samples
mkdir -p "$OUT"
CC="qcc -Vgcc_nto$ARCH -O1 -w"
INC="-I$H/common/system/gpio -I$H/common/rpi_gpio/public -I$H/common/rpi_i2c/public -I$H/common/rpi_spi/public \
     -I$H/common/rpi_ws281x/public -I$H/common/mini_fastled/public -I$H/common/mini_fastled"
GPIO=$H/common/rpi_gpio/rpi_gpio.c
I2C=$H/common/rpi_i2c/rpi_i2c.c
SPI=$H/common/rpi_spi/rpi_spi.c
WS="$H/common/rpi_ws281x/rpi_ws281x.c $SPI"
FASTLED="$(ls $H/common/mini_fastled/*.c) $WS"
ok=0; bad=0
b() { # b <output name> <sources...>
    local name=$1; shift
    if $CC $INC "$@" -o "$OUT/$name" -lm 2>"$OUT/$name.err"; then ok=$((ok+1)); rm -f "$OUT/$name.err"
    else bad=$((bad+1)); echo "FAILED to build $name:"; head -5 "$OUT/$name.err"; fi
}
b led-blink            $H/led-blink/c/src/led-blink.c $GPIO
b led-button           $H/led-button/c/src/led-button.c $GPIO
b led-rgb              $H/led-rgb-4-wire/c/src/led-rgb.c $GPIO
b pir-sensor           $H/pir-sensor/c/src/pir-sensor.c $GPIO
b 7-segment-display    $H/7-segment-display/c/src/7-segment-display.c $GPIO
b 4-digit-7-segment    $H/4-digit-7-segment-display/c/src/4-digit-7-segment-display.c $GPIO
b keypad-numeric       $H/keypad-numeric/c/src/keypad-numeric.c $GPIO
b rotary-encoder       $H/rotary-encoder/c/src/rotary-encoder.c $GPIO
b ultrasonic           $H/hc-sr04_ultrasonic_sensor/c/src/Ultrasonic.c $GPIO
b servo                $H/servo/c/src/servo.c $GPIO
b motor-driver         $H/motor-controller/c/src/drv8833-motor-driver.c $GPIO
b eletromagnet-relay   $H/eletromagnet-relay/c/src/eletromagnet-relay.c $GPIO
b light-sensor-bh1750  $H/light-sensor-bh-1750/c/src/light-sensor-bh-1750.c $I2C
b temp-humidity-sht3x  $H/temp-humidity-sht3x/c/src/temp-humidity-sht3x.c $I2C
b pcf8591-10kpot       $H/pcf8591/pcf8591-10kpot/c/pcf8591-10kpot.c $I2C
b pcf8591-led-control  $H/pcf8591/pcf8591-10kpot-led-control/c/pcf8591-10kpot-led-control.c $I2C
b pcf8591-ggboard      $H/pcf8591/pcf8591-ggboard/c/pcf8591-ggboard.c $I2C
b lcd-1602             $H/lcd-1602/c/src/lcd-1602.c $I2C
b sn3218a-rgb-led      $H/sn3218a-rgb-led/c/src/sn3218a-rgb-led.c $I2C
b imu-bno055           $H/adafruit-imu-bno055/c/src/imu-bno055.c $I2C
b imu-icm20948         $H/imu-icm20948/c/src/imu-icm-20948.c $I2C
b led-max7219-matrix   $H/led-max7219-matrix-8x8/c/src/led-max7219-matrix-8x8.c $SPI
b mcp3008-joystick     $H/mcp-3008-joystick/c/src/mcp-3008-joystick.c $SPI
b joystick-matrix-game $H/joystick-matrix-game/c/src/joystick-matrix-game.c $SPI
b ws281x-rainbow       $H/led-strip-matrix/rpi-ws281x-rainbow/rpi_ws281x_rainbow.c $WS
b fastled-rgb-set      $H/led-strip-matrix/mini_fastled/rgb-set-demo/rgb-set-demo.c $FASTLED
b fastled-color-temp   $H/led-strip-matrix/mini_fastled/color-temperature/color-temperature.c $FASTLED
b fastled-demo-reel    $H/led-strip-matrix/mini_fastled/demo-reel-100/demo-reel-100.c $FASTLED
# GhostBoard's own examples build against a patched copy of the client
# libraries (docs/upstream/*.patch). The official samples above use the
# libraries exactly as QNX ships them.
P=build/patched
rm -rf "$P" && mkdir -p "$P" && cp -r $H/common $H/temp-humidity-sht3x $H/mcp-3008-joystick $H/eletromagnet-relay "$P/" && (cd "$P" && for f in ../../docs/upstream/*.patch; do patch -s -p1 < "$f"; done)
GPIO=$P/common/rpi_gpio/rpi_gpio.c
I2C=$P/common/rpi_i2c/rpi_i2c.c
INC="-I$P/common/system/gpio -I$P/common/rpi_gpio/public -I$P/common/rpi_i2c/public -I$P/common/rpi_spi/public"
# GhostBoard's own example: a robot program built only on QNX's client libraries.
b rover                examples/rover/rover.c $GPIO $I2C
b mcp9808              examples/chip-demo/mcp9808.c $I2C
# Samples with a fix applied (docs/upstream/0002 to 0004), built against the
# official libraries so the fix is the only difference: the tests compare
# each with the original.
b temp-humidity-sht3x-crc $P/temp-humidity-sht3x/c/src/temp-humidity-sht3x.c $H/common/rpi_i2c/rpi_i2c.c
b mcp3008-joystick-checked $P/mcp-3008-joystick/c/src/mcp-3008-joystick.c $H/common/rpi_spi/rpi_spi.c
b eletromagnet-relay-fixed $P/eletromagnet-relay/c/src/eletromagnet-relay.c $H/common/rpi_gpio/rpi_gpio.c
b i2c_lock_repro        tests/target/i2c_lock_repro.c $H/common/rpi_i2c/rpi_i2c.c

# QNX's samples in development (see tools/fetch-third-party.sh), built
# unmodified: the PCA9685 servo controller of pull request #1 and the
# Adafruit DC & Stepper Motor HAT samples of the adafruit-motorkit branch.
N1=third_party/hcs-pr1
NM=third_party/hcs-motorkit
b pca9685-servo-controller -I$N1/pca9685-servo-controller/c/public -I$N1/common/rpi_i2c/public \
    $N1/pca9685-servo-controller/c/bin/pca9685-servo-controller.c $N1/pca9685-servo-controller/c/lib/pca9685.c $N1/common/rpi_i2c/rpi_i2c.c
KIT_INC="-I$NM/adafruit-dc-stepper-hat/c/public -I$NM/pca9685-servo-controller/c/public -I$NM/common/rpi_i2c/public"
KIT_LIB="$NM/pca9685-servo-controller/c/lib/pca9685.c $NM/common/rpi_i2c/rpi_i2c.c"
b adafruit-dc-motor-test $KIT_INC $NM/adafruit-dc-stepper-hat/c/motor/adafruit-dc-hat.c $NM/adafruit-dc-stepper-hat/c/lib/motor_kit.c $KIT_LIB
b adafruit-stepper-test  $KIT_INC $NM/adafruit-dc-stepper-hat/c/stepper/adafruit-stepper-hat.c $NM/adafruit-dc-stepper-hat/c/lib/motor_kit.c $KIT_LIB
# Our probes of the motor_kit library, as QNX wrote it and with the fixes of
# docs/upstream/in-development applied (to a copy).
b motor-throttle         $KIT_INC tests/target/motor_throttle.c $NM/adafruit-dc-stepper-hat/c/lib/motor_kit.c $KIT_LIB
b stepper-steps          $KIT_INC tests/target/stepper_steps.c $NM/adafruit-dc-stepper-hat/c/lib/motor_kit.c $KIT_LIB
D=build/patched-dev
rm -rf "$D" && mkdir -p "$D/pr1" "$D/motorkit" && cp -r $N1/pca9685-servo-controller "$D/pr1/" && cp -r $NM/adafruit-dc-stepper-hat "$D/motorkit/" \
    && (cd "$D/pr1" && patch -s -p1 < ../../../docs/upstream/in-development/0005-pca9685-start-from-power-up-state.patch) \
    && (cd "$D/motorkit" && patch -s -p1 < ../../../docs/upstream/in-development/0006-motor-kit-reverse-and-backward-steps.patch)
b pca9685-servo-controller-fixed -I$D/pr1/pca9685-servo-controller/c/public -I$N1/common/rpi_i2c/public \
    $D/pr1/pca9685-servo-controller/c/bin/pca9685-servo-controller.c $D/pr1/pca9685-servo-controller/c/lib/pca9685.c $N1/common/rpi_i2c/rpi_i2c.c
b motor-throttle-fixed   $KIT_INC tests/target/motor_throttle.c $D/motorkit/adafruit-dc-stepper-hat/c/lib/motor_kit.c $KIT_LIB
b stepper-steps-fixed    $KIT_INC tests/target/stepper_steps.c $D/motorkit/adafruit-dc-stepper-hat/c/lib/motor_kit.c $KIT_LIB
echo "samples built: $ok, failed: $bad"
[ $bad -eq 0 ]
