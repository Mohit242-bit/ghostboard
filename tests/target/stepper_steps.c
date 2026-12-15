/*
 * stepper-steps: step stepper 1 of the Adafruit DC & Stepper Motor HAT
 * through QNX's motor_kit library (adafruit-motorkit development branch),
 * then hold the position for two seconds so a test can read the rotor.
 *
 *   stepper-steps <single|double|interleave|microstep> <steps> [ms between steps]
 *
 * A negative step count steps backwards. The default pause is 2 ms; a longer
 * one lets a person watch each step on the bench. Built twice: against the library as
 * QNX wrote it, and with docs/upstream/in-development/0006 applied.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <motor_kit/motor_kit.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    static const char *const names[] = {"single", "double", "interleave", "microstep"};
    static const stepper_style_t styles[] = {STEPPER_STYLE_SINGLE, STEPPER_STYLE_DOUBLE, STEPPER_STYLE_INTERLEAVE,
                                             STEPPER_STYLE_MICROSTEP};
    int style = -1;
    for (int i = 0; (argc == 3 || argc == 4) && i < 4; i++)
        if (!strcmp(argv[1], names[i])) style = i;
    if (style < 0) {
        fprintf(stderr, "usage: stepper-steps <single|double|interleave|microstep> <steps> [ms between steps]\n");
        return 2;
    }
    int count = atoi(argv[2]);
    int pause_ms = argc == 4 ? atoi(argv[3]) : 2;
    motor_kit_t kit;
    if (motor_kit_init(&kit, MOTOR_KIT_I2C_BUS_DEFAULT, MOTOR_KIT_I2C_ADDR_DEFAULT, MOTOR_KIT_PWM_FREQ_DEFAULT) != EOK) {
        fprintf(stderr, "stepper-steps: motor_kit_init failed\n");
        return 1;
    }
    if (motor_kit_stepper_init(&kit, &kit.stepper1) != EOK) {
        fprintf(stderr, "stepper-steps: motor_kit_stepper_init failed\n");
        motor_kit_destroy(&kit);
        return 1;
    }
    stepper_direction_t dir = count < 0 ? STEPPER_DIR_BACKWARDS : STEPPER_DIR_FORWARD;
    for (int i = 0; i < abs(count); i++) {
        motor_kit_stepper_step(&kit, &kit.stepper1, dir, styles[style]);
        usleep((useconds_t)(pause_ms > 0 ? pause_ms : 2) * 1000);
    }
    printf("stepped %d %s, at microstep %d\n", count, names[style], kit.stepper1.current_microstep);
    fflush(stdout);
    sleep(2);
    motor_kit_stepper_release(&kit, &kit.stepper1);
    motor_kit_destroy(&kit);
    return 0;
}
