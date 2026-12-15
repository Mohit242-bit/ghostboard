/*
 * Reproduces a lock leak in QNX's rpi_i2c client library
 * (hardware-component-samples, common/rpi_i2c/rpi_i2c.c).
 *
 * open_smbus_fd() locks smbus_fd_mutex, and if open() fails it returns
 * without unlocking. Any later call from another thread then blocks forever.
 * open() fails whenever the I2C driver is not running, for example while it
 * restarts after a crash.
 *
 * Run with the I2C driver stopped:  i2c_lock_repro
 * Exit status 0: the bug reproduced (the second thread stayed blocked).
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#include "rpi_i2c.h"

static volatile int returned;

static void *second_caller(void *arg)
{
    (void)arg;
    uint8_t v;
    smbus_read_byte_data(1, 0x23, 0x00, &v);
    returned = 1;
    return NULL;
}

int main(void)
{
    uint8_t v;
    int rc = smbus_read_byte_data(1, 0x23, 0x00, &v);
    printf("first call (driver absent) returned %d\n", rc);

    pthread_t t;
    pthread_create(&t, NULL, second_caller, NULL);
    sleep(2);
    if (returned) {
        printf("second thread returned: lock was released (bug not present)\n");
        return 1;
    }
    printf("second thread still blocked after 2 s: smbus_fd_mutex was left locked\n");
    return 0;
}
