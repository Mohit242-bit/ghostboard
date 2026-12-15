/*
 * Motion sensors: Bosch BNO055 (fusion output) and TDK ICM-20948 (raw accel
 * and gyro). Both take their pose from the bench: heading, roll, pitch in
 * degrees and angular rates in degrees per second.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DEG (3.14159265358979323846 / 180.0)
#define G0  9.80665

typedef struct {
    double heading, roll, pitch;    /* degrees */
    double gx, gy, gz;              /* degrees per second */
    double lax, lay, laz;           /* linear acceleration, m/s^2 */
} pose_t;

static int pose_set(pose_t *q, const char *key, double v)
{
    if (!strcmp(key, "heading")) q->heading = fmod(fmod(v, 360.0) + 360.0, 360.0);
    else if (!strcmp(key, "roll")) q->roll = v;
    else if (!strcmp(key, "pitch")) q->pitch = v;
    else if (!strcmp(key, "gx")) q->gx = v;
    else if (!strcmp(key, "gy")) q->gy = v;
    else if (!strcmp(key, "gz")) q->gz = v;
    else if (!strcmp(key, "lax")) q->lax = v;
    else if (!strcmp(key, "lay")) q->lay = v;
    else if (!strcmp(key, "laz")) q->laz = v;
    else return strcmp(key, "replug") ? -1 : 0;
    return 0;
}

static void pose_json(const pose_t *q, gb_buf_t *o)
{
    gb_buf_printf(o, "\"heading\":%.2f,\"roll\":%.2f,\"pitch\":%.2f,\"gx\":%.2f,\"gy\":%.2f,\"gz\":%.2f", q->heading,
                  q->roll, q->pitch, q->gx, q->gy, q->gz);
}

/* Gravity as the sensor feels it, in units of g. Level and still: (0, 0, 1). */
static void pose_gravity(const pose_t *q, double g[3])
{
    double r = q->roll * DEG, p = q->pitch * DEG;
    g[0] = -sin(p);
    g[1] = sin(r) * cos(p);
    g[2] = cos(r) * cos(p);
}

static void put16le(uint8_t *d, double v)
{
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    int16_t i = (int16_t)lround(v);
    d[0] = (uint8_t)(i & 0xFF);
    d[1] = (uint8_t)((uint16_t)i >> 8);
}

static void put16be(uint8_t *d, double v)
{
    uint8_t t[2];
    put16le(t, v);
    d[0] = t[1];
    d[1] = t[0];
}

/* ------------------------------------------------------------------ BNO055 */

typedef struct {
    pose_t  pose;
    uint8_t reg[0x80];      /* page 0 */
    uint8_t ptr;
    uint64_t fusion_since;  /* when a fusion mode was entered, 0 if not in one */
} bno055_t;

#define BNO_OPR_MODE    0x3D
#define BNO_SYS_TRIGGER 0x3F
#define BNO_CALIB_STAT  0x35

static void bno_reset(bno055_t *s)
{
    memset(s->reg, 0, sizeof s->reg);
    s->reg[0x00] = 0xA0;    /* chip id */
    s->reg[0x01] = 0xFB;    /* accelerometer id */
    s->reg[0x02] = 0x32;    /* magnetometer id */
    s->reg[0x03] = 0x0F;    /* gyroscope id */
    s->reg[0x04] = 0x11;    /* software revision */
    s->reg[0x05] = 0x03;
    s->reg[0x06] = 0x15;    /* bootloader revision */
    s->reg[0x34] = 25;      /* temperature */
    s->reg[0x36] = 0x0F;    /* self test: all passed */
    s->reg[0x39] = 0x05;    /* system status: fusion running */
    s->reg[0x3B] = 0x80;    /* unit select: defaults, Android orientation */
    s->reg[0x3E] = 0x00;    /* power mode normal */
    s->reg[BNO_OPR_MODE] = 0x00;
    s->fusion_since = 0;
}

static int bno055_init(gb_part_t *p)
{
    bno055_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    bno_reset(s);
    s->pose.heading = gb_cfg_num(p, "heading", 0);
    return 0;
}

/* Fill the data registers from the pose. Scales are the datasheet defaults:
 * accel 100 LSB per m/s^2, mag 16 LSB per uT, gyro 16 LSB per dps,
 * Euler 16 LSB per degree, quaternion 2^14 LSB per unit. */
static void bno_refresh(gb_part_t *p)
{
    bno055_t *s = p->state;
    const pose_t *q = &s->pose;
    uint8_t mode = s->reg[BNO_OPR_MODE] & 0x0F;
    int fusion = mode >= 0x08;
    double g[3];
    pose_gravity(q, g);

    memset(&s->reg[0x08], 0, 0x34 - 0x08);
    if (mode == 0) { s->reg[BNO_CALIB_STAT] = 0; return; }

    put16le(&s->reg[0x08], g[0] * G0 * 100 + q->lax * 100);
    put16le(&s->reg[0x0A], g[1] * G0 * 100 + q->lay * 100);
    put16le(&s->reg[0x0C], g[2] * G0 * 100 + q->laz * 100);
    /* Earth field: 22 uT horizontal pointing north, 42 uT down. */
    double h = q->heading * DEG;
    put16le(&s->reg[0x0E], 22.0 * cos(h) * 16);
    put16le(&s->reg[0x10], -22.0 * sin(h) * 16);
    put16le(&s->reg[0x12], -42.0 * 16);
    put16le(&s->reg[0x14], q->gx * 16);
    put16le(&s->reg[0x16], q->gy * 16);
    put16le(&s->reg[0x18], q->gz * 16);
    if (fusion) {
        put16le(&s->reg[0x1A], q->heading * 16);
        put16le(&s->reg[0x1C], q->roll * 16);
        put16le(&s->reg[0x1E], q->pitch * 16);
        double cy = cos(h / 2), sy = sin(h / 2);
        double cp = cos(q->pitch * DEG / 2), sp = sin(q->pitch * DEG / 2);
        double cr = cos(q->roll * DEG / 2), sr = sin(q->roll * DEG / 2);
        put16le(&s->reg[0x20], (cr * cp * cy + sr * sp * sy) * 16384);
        put16le(&s->reg[0x22], (sr * cp * cy - cr * sp * sy) * 16384);
        put16le(&s->reg[0x24], (cr * sp * cy + sr * cp * sy) * 16384);
        put16le(&s->reg[0x26], (cr * cp * sy - sr * sp * cy) * 16384);
        put16le(&s->reg[0x28], q->lax * 100);
        put16le(&s->reg[0x2A], q->lay * 100);
        put16le(&s->reg[0x2C], q->laz * 100);
        put16le(&s->reg[0x2E], g[0] * G0 * 100);
        put16le(&s->reg[0x30], g[1] * G0 * 100);
        put16le(&s->reg[0x32], g[2] * G0 * 100);
    }
    /* Calibration takes a moment after entering a fusion mode. The bench
     * holds the sensor still, so it settles in about half a second. */
    uint64_t age = s->fusion_since ? gb_now(p->board) - s->fusion_since : 0;
    s->reg[BNO_CALIB_STAT] = !fusion ? 0x00 : age > 500000000ULL ? 0xFF : age > 200000000ULL ? 0x3C : 0x30;
}

static int bno055_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    bno055_t *s = p->state;
    if (n < 1) return -1;
    s->ptr = d[0];
    for (size_t i = 1; i < n; i++) {
        uint8_t r = (uint8_t)(d[0] + i - 1);
        if (r >= sizeof s->reg) return -1;
        if (r == BNO_SYS_TRIGGER && (d[i] & 0x20)) { pose_t keep = s->pose; bno_reset(s); s->pose = keep; continue; }
        if (r == BNO_OPR_MODE) {
            uint8_t mode = d[i] & 0x0F;
            s->fusion_since = mode >= 0x08 ? gb_now(p->board) : 0;
            if (!s->fusion_since && mode >= 0x08) s->fusion_since = 1;
            s->reg[r] = mode;
            continue;
        }
        /* Offset registers 0x55..0x6A are writable only in config mode. */
        if (r >= 0x55 && r <= 0x6A && (s->reg[BNO_OPR_MODE] & 0x0F) != 0) continue;
        if (r >= 0x08 && r <= 0x3A) continue;       /* read-only data and status */
        if (r <= 0x06) continue;                    /* read-only identification */
        s->reg[r] = d[i];
    }
    gb_touch(p->board);
    return 0;
}

static int bno055_read(gb_part_t *p, uint8_t *d, size_t n)
{
    bno055_t *s = p->state;
    bno_refresh(p);
    for (size_t i = 0; i < n; i++) {
        unsigned r = s->ptr + i;
        d[i] = r < sizeof s->reg ? s->reg[r] : 0;
    }
    return 0;
}

static int bno055_set(gb_part_t *p, const char *key, double v) { return pose_set(&((bno055_t *)p->state)->pose, key, v); }

static void bno055_json(gb_part_t *p, gb_buf_t *o)
{
    bno055_t *s = p->state;
    pose_json(&s->pose, o);
    gb_buf_printf(o, ",\"mode\":%u", s->reg[BNO_OPR_MODE]);
}

const gb_part_ops_t gb_part_bno055 = {
    .type = "bno055", .summary = "Bosch BNO055 9-axis absolute orientation sensor (I2C 0x28)",
    .init = bno055_init, .i2c_write = bno055_write, .i2c_read = bno055_read, .set = bno055_set, .json = bno055_json,
};

/* --------------------------------------------------------------- ICM-20948 */

typedef struct {
    pose_t  pose;
    uint8_t bank;
    uint8_t ptr;
    uint8_t pwr1, pwr2;
    uint8_t accel_cfg, gyro_cfg;    /* bank 2 */
} icm20948_t;

static int icm20948_init(gb_part_t *p)
{
    icm20948_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->pwr1 = 0x41;     /* reset value: asleep, auto clock */
    s->gyro_cfg = 0x01;
    s->accel_cfg = 0x01;
    return 0;
}

static uint8_t icm_read_reg(gb_part_t *p, uint8_t r)
{
    icm20948_t *s = p->state;
    if (r == 0x7F) return (uint8_t)(s->bank << 4);
    if (s->bank == 2) return r == 0x14 ? s->accel_cfg : r == 0x01 ? s->gyro_cfg : 0;
    if (s->bank != 0) return 0;
    if (r == 0x00) return 0xEA;                     /* WHO_AM_I */
    if (r == 0x06) return s->pwr1;
    if (r == 0x07) return s->pwr2;
    if (r >= 0x2D && r <= 0x3A) {
        if (s->pwr1 & 0x40) return 0;               /* asleep: outputs hold zero */
        /* Sensitivity follows the full-scale select bits (datasheet 3.1, 3.2). */
        static const double acc_lsb[4] = { 16384, 8192, 4096, 2048 };
        static const double gyr_lsb[4] = { 131, 65.5, 32.8, 16.4 };
        double a = acc_lsb[s->accel_cfg >> 1 & 3], w = gyr_lsb[s->gyro_cfg >> 1 & 3];
        double g[3];
        pose_gravity(&s->pose, g);
        uint8_t out[14];
        put16be(&out[0], (g[0] + s->pose.lax / G0) * a);
        put16be(&out[2], (g[1] + s->pose.lay / G0) * a);
        put16be(&out[4], (g[2] + s->pose.laz / G0) * a);
        put16be(&out[6], s->pose.gx * w);
        put16be(&out[8], s->pose.gy * w);
        put16be(&out[10], s->pose.gz * w);
        put16be(&out[12], (25.0 - 21.0) * 333.87);  /* temperature, 25 C */
        return out[r - 0x2D];
    }
    return 0;
}

static int icm20948_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    icm20948_t *s = p->state;
    if (n < 1) return -1;
    s->ptr = d[0];
    for (size_t i = 1; i < n; i++) {
        uint8_t r = (uint8_t)(d[0] + i - 1), v = d[i];
        if (r == 0x7F) s->bank = v >> 4 & 3;
        else if (s->bank == 0 && r == 0x06) s->pwr1 = v & 0x80 ? 0x41 : v;  /* bit 7 = device reset */
        else if (s->bank == 0 && r == 0x07) s->pwr2 = v;
        else if (s->bank == 2 && r == 0x14) s->accel_cfg = v;
        else if (s->bank == 2 && r == 0x01) s->gyro_cfg = v;
    }
    gb_touch(p->board);
    return 0;
}

static int icm20948_read(gb_part_t *p, uint8_t *d, size_t n)
{
    icm20948_t *s = p->state;
    for (size_t i = 0; i < n; i++) d[i] = icm_read_reg(p, (uint8_t)(s->ptr + i));
    return 0;
}

static int icm20948_set(gb_part_t *p, const char *key, double v) { return pose_set(&((icm20948_t *)p->state)->pose, key, v); }

static void icm20948_json(gb_part_t *p, gb_buf_t *o)
{
    icm20948_t *s = p->state;
    pose_json(&s->pose, o);
    gb_buf_printf(o, ",\"awake\":%s", s->pwr1 & 0x40 ? "false" : "true");
}

const gb_part_ops_t gb_part_icm20948 = {
    .type = "icm20948", .summary = "TDK ICM-20948 accelerometer and gyroscope (I2C 0x69)",
    .init = icm20948_init, .i2c_write = icm20948_write, .i2c_read = icm20948_read, .set = icm20948_set,
    .json = icm20948_json,
};
