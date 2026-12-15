/*
 * motor-throttle: drive one DC motor of the Adafruit DC & Stepper Motor HAT
 * through QNX's motor_kit library (adafruit-motorkit development branch),
 * holding each throttle for two seconds, so a test can read the speed the
 * motor really gets.
 *
 *   motor-throttle <motor 1..4> <throttle -100..100>...
 *
 * Built twice: against the library as QNX wrote it, and with
 * docs/upstream/in-development/0006 applied.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <motor_kit/motor_kit.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    if (argc < 3) {
        fprintf(stderr, "usage: motor-throttle <motor 1..4> <throttle -100..100>...\n");
        return 2;
    }
    int n = atoi(argv[1]);
    if (n < 1 || n > 4) {
        fprintf(stderr, "motor-throttle: the HAT has motors 1 to 4\n");
        return 2;
    }
    motor_kit_t kit;
    if (motor_kit_init(&kit, MOTOR_KIT_I2C_BUS_DEFAULT, MOTOR_KIT_I2C_ADDR_DEFAULT, MOTOR_KIT_PWM_FREQ_DEFAULT) != EOK) {
        fprintf(stderr, "motor-throttle: motor_kit_init failed\n");
        return 1;
    }
    dc_motor_t *motors[4] = {&kit.motor1, &kit.motor2, &kit.motor3, &kit.motor4};
    dc_motor_t *m = motors[n - 1];
    if (motor_kit_dc_init(&kit, m) != EOK) {
        fprintf(stderr, "motor-throttle: motor_kit_dc_init failed\n");
        motor_kit_destroy(&kit);
        return 1;
    }
    for (int i = 2; i < argc; i++) {
        int t = atoi(argv[i]);
        int rc = motor_kit_dc_throttle(&kit, m, (int8_t)t);
        printf("throttle %d: %s\n", t, rc == EOK ? "set" : "refused");
        fflush(stdout);
        sleep(2);
    }
    motor_kit_dc_release(&kit, m);
    motor_kit_destroy(&kit);
    return 0;
}
