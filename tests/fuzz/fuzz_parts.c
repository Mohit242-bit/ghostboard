/*
 * libFuzzer target for the GhostBoard core and every part model.
 *
 * The input is a little program: each step picks an operation (I2C transfer,
 * SPI transfer, pin function, pin write, pull, PWM, input change or injected
 * fault, timer run)
 * and its arguments from the fuzz bytes. Any crash, leak, out-of-bounds
 * access or undefined behaviour is a bug.
 *
 *   make fuzz            # builds build/host/fuzz_parts and runs it for 60 s
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <stdlib.h>
#include <string.h>

static const char BOARD[] =
    "led name=led pin=4\nrgbled name=rgb r=5 g=6 b=7\nbutton name=btn pin=8\npir name=pir pin=9\n"
    "seg7 name=s7 a=10 b=11 c=12 d=13 e=14 f=15 g=16 dp=17\n"
    "keypad name=kp r1=18 r2=19 r3=20 r4=21 c1=22 c2=23 c3=24 c4=25\n"
    "rotary name=rot clk=2 dt=3 sw=26\nhcsr04 name=sonar trig=0 echo=1\nservo name=servo pin=27\n"
    "drv8833 name=mot en=27 ain1=10 ain2=11 bin1=12 bin2=13\n"
    "seg7x4 name=s74 a=10 b=11 c=12 d=13 e=14 f=15 g=16 dp=17 d1=18 d2=19 d3=20 d4=21\n"
    "bh1750 name=light addr=0x23\nsht3x name=sht addr=0x44\npcf8591 name=adc addr=0x48\nlcd1602 name=lcd addr=0x27\n"
    "sn3218 name=sn addr=0x54\nbno055 name=bno addr=0x28\nicm20948 name=icm addr=0x69\n"
    "chip name=mcp addr=0x18 def=mcp9808\nchip name=mpu addr=0x68 def=mpu6050\nchip name=ina addr=0x40 def=ina219\n"
    "max7219 name=mx spi=0.0\nmcp3008 name=joy spi=0.1\nws281x name=ws spi=1.0 count=16 order=grb\n"
    "rover name=rov motors=mot sonar=sonar imu=bno\n"
    "pca9685 name=pwm addr=0x41 servo=0,1,15\nmotorhat name=hat addr=0x60 dc=3,4 stepper=1\n";

static const char *const KEYS[] = { "pressed", "click", "motion", "key", "hold", "turn", "press", "distance", "lux",
                                     "temp", "humidity", "ain0", "ain3", "x", "y", "ch5", "heading", "roll", "pitch",
                                     "gz", "fault", "fault", "fault_rate", "fault_seed", "reset", "shunt_mv", "bus_v", "ax", "replug", "nokey" };
static const int ADDRS[] = {0x23, 0x44, 0x48, 0x27, 0x54, 0x28, 0x69, 0x18, 0x68, 0x40, 0x11, 0x41, 0x60, 0x00};

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    static int dir_set;
    if (!dir_set) { gb_set_chip_dir("chips"); dir_set = 1; }
    char err[160];
    gb_board_t *b = gb_board_new();
    if (gb_board_load_text(b, BOARD, err, sizeof err)) abort();     /* the fixed board must always load */
    uint64_t t = 1;
    gb_set_time(b, t);
    size_t i = 0;
    uint8_t buf[600];
    while (i + 3 <= n) {
        uint8_t op = d[i] % 9, a = d[i + 1], c = d[i + 2];
        i += 3;
        size_t len = c % 70;
        if (len > n - i) len = n - i;
        switch (op) {
        case 0:     /* I2C write then read */
            memcpy(buf, d + i, len);
            gb_app_i2c(b, 1, ADDRS[a % (sizeof ADDRS / sizeof ADDRS[0])], buf, len, buf + 100, (size_t)(a % 40));
            i += len;
            break;
        case 1:     /* SPI exchange */
            memcpy(buf, d + i, len);
            gb_app_spi(b, a & 1, (a >> 1) & 1, buf, len);
            i += len;
            break;
        case 2: gb_app_set_func(b, a % 30 - 1, c % 3); break;      /* includes out-of-range pins */
        case 3: gb_app_write(b, a % 30 - 1, c & 1); break;
        case 4: gb_app_set_pud(b, a % 30 - 1, c % 3); break;
        case 5: gb_app_pwm_setup(b, a % 30 - 1, c * 10u, (unsigned)(a % 3) * 512u); gb_app_pwm_duty(b, a % 30 - 1, c * 8u); break;
        case 6: {   /* change an input on some part */
            gb_part_t *p = gb_part_at(b, a % gb_num_parts(b));
            double v = (double)(int8_t)c * ((a & 0x80) ? 37.5 : 1.0);
            const char *key = KEYS[c % (sizeof KEYS / sizeof KEYS[0])];
            if (!strcmp(key, "fault") && (a & 0x40)) v = (double)(a % 6);         /* every injected fault */
            if (!strcmp(key, "fault_rate") && (a & 0x40)) v = (double)(a & 0x3F) / 63.0;
            gb_part_set(b, p->name, key, v);
            break;
        }
        case 7: t += (uint64_t)c * 1000000ULL; gb_run_timers(b, t); break;    /* advance up to 255 ms */
        case 8: {   /* serialise everything, as the bench does */
            gb_buf_t out;
            gb_buf_init(&out);
            gb_board_json(b, &out);
            gb_log_json(b, (uint64_t)a, &out);
            gb_buf_free(&out);
            break;
        }
        }
    }
    gb_board_free(b);
    return 0;
}
