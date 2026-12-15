/*
 * rover: an obstacle-avoiding robot for QNX 8.0.
 *
 * Hardware it expects (the same parts QNX's own samples use):
 *   DRV8833 motor driver   EN=GPIO18 (PWM), right=GPIO10/9, left=GPIO8/11
 *   HC-SR04 ultrasonic     TRIG=GPIO13, ECHO=GPIO25
 *   BNO055 IMU             I2C bus 1, address 0x28
 *
 * It uses only the client libraries from QNX's hardware-component-samples
 * (rpi_gpio, rpi_i2c). Nothing here knows about GhostBoard: on a real robot
 * with this wiring the same binary drives real motors.
 *
 * Behaviour: drive forward. When something is closer than 35 cm, stop, turn
 * on the spot until the compass heading has changed by about 80 degrees,
 * then carry on. The echo is timed with GPIO edge pulses, and the loop runs
 * at a fixed real-time priority.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#include "rpi_gpio.h"
#include "rpi_i2c.h"

#define EN 18
#define RP 10
#define RN 9
#define LP 8
#define LN 11
#define TRIG 13
#define ECHO 25
#define I2C_BUS 1
#define BNO 0x28

#define EVENT_ECHO 1
#define TOO_CLOSE_CM 35.0
#define CRUISE 55.0f
#define TURN 30.0f

static volatile sig_atomic_t running = 1;
static int chid, coid;

static void on_signal(int sig) { (void)sig; running = 0; }

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void motors(int right, int left, float duty)
{
    /* The left motor is mounted mirrored, as in QNX's motor-controller sample. */
    rpi_gpio_output(RP, right > 0 ? GPIO_HIGH : GPIO_LOW);
    rpi_gpio_output(RN, right < 0 ? GPIO_HIGH : GPIO_LOW);
    rpi_gpio_output(LP, left < 0 ? GPIO_HIGH : GPIO_LOW);
    rpi_gpio_output(LN, left > 0 ? GPIO_HIGH : GPIO_LOW);
    rpi_gpio_set_pwm_duty_cycle(EN, duty);
}

/* One ultrasonic measurement. Returns centimetres, or -1 on timeout. */
static double ping(void)
{
    struct _pulse pulse;
    /* Drop stale edges from an earlier, abandoned measurement. */
    uint64_t zero = 0;
    for (;;) {
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &zero, NULL);
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1) break;
    }
    rpi_gpio_output(TRIG, GPIO_HIGH);
    struct timespec ten_us = { 0, 10000 };
    nanosleep(&ten_us, NULL);
    rpi_gpio_output(TRIG, GPIO_LOW);

    double rise = 0;
    for (int edges = 0; edges < 2;) {
        uint64_t timeout = 60000000ULL;         /* 60 ms: longer than any valid echo */
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &timeout, NULL);
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1) return -1;
        if (pulse.code != _PULSE_CODE_MINAVAIL || pulse.value.sival_int != EVENT_ECHO) continue;
        if (edges++ == 0) rise = now_s();
        else return (now_s() - rise) * 1e6 / 58.0;
    }
    return -1;
}

static int heading(double *deg)
{
    uint8_t b[2];
    if (smbus_read_block_data(I2C_BUS, BNO, 0x1A, b, 2) != I2C_SUCCESS) return -1;
    *deg = (double)(int16_t)(b[0] | b[1] << 8) / 16.0;
    return 0;
}

static double angle_diff(double a, double b)
{
    double d = fmod(a - b + 540.0, 360.0) - 180.0;
    return fabs(d);
}

int main(void)
{
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* A control loop should not wait behind ordinary work. */
    struct sched_param sp = { .sched_priority = 30 };
    int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) fprintf(stderr, "rover: cannot raise priority (%s), continuing\n", strerror(rc));

    chid = ChannelCreate(_NTO_CHF_PRIVATE);
    coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (chid == -1 || coid == -1) { perror("channel"); return EXIT_FAILURE; }

    if (rpi_gpio_setup(EN, GPIO_OUT) || rpi_gpio_setup_pwm(EN, 1000, GPIO_PWM_MODE_MS) ||
        rpi_gpio_setup(RP, GPIO_OUT) || rpi_gpio_setup(RN, GPIO_OUT) || rpi_gpio_setup(LP, GPIO_OUT) ||
        rpi_gpio_setup(LN, GPIO_OUT) || rpi_gpio_setup(TRIG, GPIO_OUT) ||
        rpi_gpio_setup_pull(ECHO, GPIO_IN, GPIO_PUD_OFF) ||
        rpi_gpio_add_event_detect(ECHO, coid, GPIO_RISING | GPIO_FALLING, EVENT_ECHO)) {
        fprintf(stderr, "rover: GPIO setup failed\n");
        return EXIT_FAILURE;
    }

    uint8_t id = 0;
    if (smbus_read_byte_data(I2C_BUS, BNO, 0x00, &id) != I2C_SUCCESS || id != 0xA0) {
        fprintf(stderr, "rover: no BNO055 at 0x28\n");
        return EXIT_FAILURE;
    }
    smbus_write_byte_data(I2C_BUS, BNO, 0x3D, 0x0C);    /* NDOF fusion mode */
    usleep(30000);
    printf("rover: ready\n");

    int turns = 0, lost = 0;
    while (running) {
        double cm = ping();
        if (cm < 0) {
            /* No echo: the sensor is broken or unplugged. Stopping is the safe state. */
            motors(0, 0, 0);
            if (!lost) printf("rover: no echo, stopped\n");
            lost = 1;
            usleep(100000);
            continue;
        }
        if (lost) { printf("rover: echo is back\n"); lost = 0; }

        if (cm > TOO_CLOSE_CM) {
            motors(1, 1, CRUISE);
        } else {
            double start, h;
            motors(0, 0, 0);
            if (heading(&start)) { printf("rover: IMU not answering, stopped\n"); usleep(200000); continue; }
            int dir = (turns++ % 3 == 2) ? -1 : 1;      /* mostly left, sometimes right */
            printf("rover: wall at %.0f cm, heading %.0f, turning %s\n", cm, start, dir > 0 ? "left" : "right");
            motors(dir, -dir, TURN);
            double deadline = now_s() + 4.0;
            while (running && now_s() < deadline) {
                if (heading(&h) == 0 && angle_diff(h, start) >= 80.0) break;
                usleep(10000);
            }
            motors(0, 0, 0);
        }
        usleep(40000);                                  /* about 20 measurements a second */
    }

    motors(0, 0, 0);
    printf("rover: stopped\n");
    rpi_gpio_cleanup();
    smbus_cleanup(I2C_BUS);
    return EXIT_SUCCESS;
}
