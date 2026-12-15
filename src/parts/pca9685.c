/*
 * PCA9685 16-channel, 12-bit PWM controller on I2C, and what is commonly
 * wired to it: hobby servos, and the Adafruit DC & Stepper Motor HAT (a
 * PCA9685 at 0x60 driving two TB6612 dual H-bridges).
 *
 * The register model follows the NXP PCA9685 datasheet, Rev. 4:
 *   - MODE1 powers up as 0x11: oscillator off (SLEEP), auto-increment off,
 *     LED All Call on. PRE_SCALE powers up as 0x1E (200 Hz).
 *   - Without auto-increment (MODE1 bit 5) every data byte of a write goes
 *     to the same register. With it, the pointer wraps from LED15_OFF_H (69)
 *     to MODE1, and runs from ALL_LED_ON_L (250) to PRE_SCALE (254), then to
 *     MODE1.
 *   - PRE_SCALE can be written only while SLEEP is 1; the hardware forces a
 *     minimum of 3.
 *   - Each LEDn_OFF_H powers up with bit 4 (full OFF) set, so every output
 *     starts low. Full OFF beats full ON (LEDn_ON_H bit 4).
 *   - ALL_LED_ON/OFF (250..253) are write-only, read as 0, and load every
 *     channel.
 *   - The software reset is the SWRST general call: address 0x00, one data
 *     byte 0x06.
 *
 * Board files:
 *   pca9685  name=pwm addr=0x40 servo=0,1     hobby servos on channels 0 and 1
 *   motorhat name=hat addr=0x60 dc=3          a DC motor on terminals M3
 *   motorhat name=hat addr=0x60 stepper=1     a 200-step stepper on M1 and M2
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCH        16
#define MODE1      0x00
#define MODE2      0x01
#define LED0_ON_L  0x06
#define LED15_END  0x45
#define ALL_ON_L   0xFA
#define ALL_OFF_H  0xFD
#define PRE_SCALE  0xFE
#define M1_RESTART 0x80
#define M1_EXTCLK  0x40
#define M1_AI      0x20
#define M1_SLEEP   0x10
#define FULL       0x10         /* bit 4 of LEDn_ON_H (full ON) and of LEDn_OFF_H (full OFF) */
#define OSC_HZ     25e6
#define LOGGED_SLIPS 5          /* log the first few stalls of each stepper, then only count them */

/* The HAT's wiring (as in Adafruit's motor libraries): for each pair of motor terminals,
 * the PCA9685 channels on the TB6612's PWM, IN1 and IN2 inputs. A stepper
 * uses two pairs: port 1 is M1 (coil A) and M2 (coil B), port 2 is M3 and M4. */
static const int hat_dc[4][3] = {{8, 10, 9}, {13, 11, 12}, {2, 4, 3}, {7, 5, 6}};

typedef struct {
    int      homed;             /* the rotor has lined up with a field once */
    int      energized;
    double   field;             /* direction of the last field seen, electrical degrees */
    double   rotor;             /* electrical degrees, unwrapped: 90 is one full step */
    int      dir;               /* sign of the last move */
    unsigned fwd, back, reversals, slips;
} stepper_t;

typedef struct {
    uint8_t   reg[256];
    uint8_t   ptr;              /* the register pointer (the datasheet's Control register) */
    int       hat;
    int       led_written;      /* the current write reached an LED register */
    unsigned  servo_mask;       /* channels with a hobby servo */
    double    servo_angle[NCH];
    int       servo_signal[NCH];
    unsigned  dc_mask;          /* bit m: a DC motor on terminals M(m+1) */
    unsigned  stepper_mask;     /* bit k: a stepper on port k+1 */
    stepper_t st[2];
} pca_t;

static void pca_reset(pca_t *s)
{
    memset(s->reg, 0, sizeof s->reg);
    s->reg[MODE1] = 0x11;
    s->reg[MODE2] = 0x04;
    s->reg[0x02] = 0xE2;        /* SUBADR1..3, ALLCALLADR */
    s->reg[0x03] = 0xE4;
    s->reg[0x04] = 0xE8;
    s->reg[0x05] = 0xE0;
    for (int c = 0; c < NCH; c++) s->reg[LED0_ON_L + 4 * c + 3] = FULL;
    s->reg[PRE_SCALE] = 0x1E;
    s->ptr = 0;
}

static double pwm_hz(const pca_t *s) { return OSC_HZ / (4096.0 * (s->reg[PRE_SCALE] + 1)); }

/* Fraction of each period that channel c is high, as the datasheet defines the output. */
static double duty(const pca_t *s, int c)
{
    const uint8_t *r = &s->reg[LED0_ON_L + 4 * c];
    if (s->reg[MODE1] & M1_SLEEP) return 0;     /* oscillator off: no PWM */
    if (r[3] & FULL) return 0;
    if (r[1] & FULL) return 1;
    unsigned on = (unsigned)(r[1] & 0x0F) << 8 | r[0], off = (unsigned)(r[3] & 0x0F) << 8 | r[2];
    if (on == off) return 0;                     /* "should never be programmed" (7.3.4); shown as off */
    return (double)((off - on) & 0xFFF) / 4096.0;
}

static int equal_counts(const pca_t *s, int c)
{
    const uint8_t *r = &s->reg[LED0_ON_L + 4 * c];
    if ((r[1] & FULL) || (r[3] & FULL)) return 0;
    return ((r[1] & 0x0F) << 8 | r[0]) == ((r[3] & 0x0F) << 8 | r[2]);
}

static uint8_t next_reg(uint8_t r) { return r == LED15_END || r == PRE_SCALE ? MODE1 : (uint8_t)(r + 1); }

static const char *reg_name(uint8_t r, char *buf, size_t n)
{
    static const char *const part[4] = {"ON_L", "ON_H", "OFF_L", "OFF_H"};
    if (r == MODE1) return "MODE1";
    if (r == MODE2) return "MODE2";
    if (r == PRE_SCALE) return "PRE_SCALE";
    if (r >= LED0_ON_L && r <= LED15_END) snprintf(buf, n, "LED%d_%s", (r - LED0_ON_L) / 4, part[(r - LED0_ON_L) % 4]);
    else if (r >= ALL_ON_L && r <= ALL_OFF_H) snprintf(buf, n, "ALL_LED_%s", part[r - ALL_ON_L]);
    else snprintf(buf, n, "register 0x%02X", r);
    return buf;
}

static void reg_write(gb_part_t *p, pca_t *s, uint8_t r, uint8_t v)
{
    if (r == MODE1) {
        uint8_t old = s->reg[MODE1], restart = old & M1_RESTART;
        if (v & M1_RESTART) restart = 0;            /* writing 1 restarts the PWM and clears the bit */
        if ((v & M1_SLEEP) && !(old & M1_SLEEP))    /* sleeping with outputs active sets RESTART (7.3.1.1) */
            for (int c = 0; c < NCH; c++)
                if (duty(s, c) > 0) restart = M1_RESTART;
        s->reg[MODE1] = (uint8_t)((v & ~(M1_RESTART | M1_EXTCLK)) | restart | (old & M1_EXTCLK));
    } else if (r == MODE2) {
        s->reg[MODE2] = v & 0x1F;                   /* bits 7..5 are reserved */
    } else if (r >= 0x02 && r <= 0x05) {
        s->reg[r] = v;
    } else if (r >= LED0_ON_L && r <= LED15_END) {
        s->reg[r] = (r - LED0_ON_L) & 1 ? v & 0x1F : v;     /* _H registers: bits 7..5 reserved */
        s->led_written = 1;
    } else if (r >= ALL_ON_L && r <= ALL_OFF_H) {
        int k = r - ALL_ON_L;
        for (int c = 0; c < NCH; c++) s->reg[LED0_ON_L + 4 * c + k] = k & 1 ? v & 0x1F : v;
        s->led_written = 1;
    } else if (r == PRE_SCALE) {
        if (!(s->reg[MODE1] & M1_SLEEP)) {
            gb_log(p->board, "%s: note: PRE_SCALE write of %u ignored - it is blocked while SLEEP is 0 (datasheet 7.3.5)",
                   p->name, v);
            return;
        }
        if (v < 3) gb_log(p->board, "%s: note: PRE_SCALE %u raised to 3, the hardware minimum", p->name, v);
        s->reg[PRE_SCALE] = v < 3 ? 3 : v;
    }
    /* Reserved registers and TestMode: ignored. */
}

/* The TB6612 drives OUT1 from IN1 and OUT2 from IN2 while its PWM input is
 * high, so the average voltage across the load is pwm * (in1 - in2). */
static double bridge(const pca_t *s, int m)
{
    return duty(s, hat_dc[m][0]) * (duty(s, hat_dc[m][1]) - duty(s, hat_dc[m][2]));
}

static void stepper_settle(gb_part_t *p, pca_t *s, int k)
{
    stepper_t *m = &s->st[k];
    double a = bridge(s, 2 * k), b = bridge(s, 2 * k + 1);
    m->energized = a * a + b * b > 0.04;
    if (!m->energized) return;                  /* coils off: the rotor stays where it is */
    /* Field direction in electrical degrees. Adafruit's coil order (AIN2, BIN1,
     * AIN1, BIN2) lies at 0, 90, 180 and 270 degrees, so stepping forward turns
     * the field forward. A full step is 90 electrical degrees. */
    double f = atan2(b, -a) * 180.0 / M_PI;
    if (!m->homed) { m->rotor = m->field = f; m->homed = 1; return; }
    double moved = fabs(fmod(f - m->field + 540.0, 360.0) - 180.0);
    m->field = f;
    if (moved < 0.5) return;                    /* the same field as before: nothing new */
    double d = fmod(f - m->rotor, 360.0);
    if (d > 180) d -= 360;
    if (d <= -180) d += 360;
    if (fabs(d) < 0.5) return;
    if (fabs(d) > 179.5) {                      /* the field flipped: no torque says which way to turn */
        if (++m->slips <= LOGGED_SLIPS)
            gb_log(p->board, "%s: stepper %d: the field jumped half a turn - a real motor stalls or skips here",
                   p->name, k + 1);
        return;
    }
    int dir = d > 0 ? 1 : -1;
    if (m->dir && dir != m->dir) m->reversals++;
    m->dir = dir;
    if (dir > 0) m->fwd++;
    else m->back++;
    m->rotor += d;
}

/* The loads follow the outputs: servos, steppers. DC motors are computed on demand. */
static void settle(gb_part_t *p, pca_t *s)
{
    double hz = pwm_hz(s);
    for (int c = 0; c < NCH; c++) {
        if (!(s->servo_mask >> c & 1)) continue;
        double us = duty(s, c) / hz * 1e6;
        /* A hobby servo follows a 40..400 Hz pulse train of 0.4..2.7 ms pulses
         * (0.5 ms = 0 degrees, 2.5 ms = 180). Without one it stops driving and
         * stays where it is. */
        s->servo_signal[c] = hz >= 40 && hz <= 400 && us >= 400 && us <= 2700;
        if (s->servo_signal[c]) {
            double a = (us - 500.0) / 2000.0 * 180.0;
            s->servo_angle[c] = a < 0 ? 0 : a > 180 ? 180 : a;
        }
    }
    for (int k = 0; k < 2; k++)
        if (s->stepper_mask >> k & 1) stepper_settle(p, s, k);
}

static int pca_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    pca_t *s = p->state;
    if (!n) return 0;
    s->ptr = d[0];
    s->led_written = 0;
    int moved = 0;
    for (size_t i = 1; i < n; i++) {
        reg_write(p, s, s->ptr, d[i]);
        if (s->reg[MODE1] & M1_AI) { s->ptr = next_reg(s->ptr); moved = 1; }
    }
    char nm[24];
    if (n > 2 && !moved)
        gb_log(p->board, "%s: note: auto-increment (MODE1 bit 5) is off, so all %zu data bytes went to %s; "
               "the registers after it did not change", p->name, n - 1, reg_name(d[0], nm, sizeof nm));
    if (s->led_written) {
        int eq = 0;
        for (int c = 0; c < NCH; c++) eq += equal_counts(s, c);
        if (eq)
            gb_log(p->board, "%s: note: %d channel%s now ha%s equal ON and OFF counts, which the datasheet says must "
                   "never be programmed (7.3.4)", p->name, eq, eq == 1 ? "" : "s", eq == 1 ? "s" : "ve");
    }
    settle(p, s);
    gb_touch(p->board);
    return 0;
}

static int pca_read(gb_part_t *p, uint8_t *d, size_t n)
{
    pca_t *s = p->state;
    for (size_t i = 0; i < n; i++) {
        uint8_t r = s->ptr;
        d[i] = r >= ALL_ON_L && r <= ALL_OFF_H ? 0 : s->reg[r];    /* ALL_LED registers read as zero */
        if (s->reg[MODE1] & M1_AI) s->ptr = next_reg(r);
    }
    return 0;
}

/* SWRST: the general call address 0x00 followed by the single byte 0x06. */
static int pca_general_call(gb_part_t *p, const uint8_t *d, size_t n)
{
    pca_t *s = p->state;
    if (n != 1 || d[0] != 0x06) return -1;      /* the PCA9685 acknowledges only the SWRST byte */
    pca_reset(s);
    gb_log(p->board, "%s: software reset (SWRST): every register is back at its power-up value", p->name);
    settle(p, s);
    gb_touch(p->board);
    return 0;
}

static int pca_set(gb_part_t *p, const char *key, double v)
{
    pca_t *s = p->state;
    (void)v;
    if (!strcmp(key, "replug")) { pca_reset(s); settle(p, s); return 0; }   /* power came back */
    if (!strcmp(key, "reset_counters")) {
        for (int k = 0; k < 2; k++) {
            stepper_t *m = &s->st[k];
            m->fwd = m->back = m->reversals = m->slips = 0;
            m->dir = 0;
        }
        return 0;
    }
    return -1;
}

static void pca_json(gb_part_t *p, gb_buf_t *o)
{
    pca_t *s = p->state;
    double hz = pwm_hz(s);
    gb_buf_printf(o, "\"freq\":%.2f,\"prescale\":%u,\"mode1\":%u,\"asleep\":%s,\"autoinc\":%s,\"duty\":[", hz,
                  s->reg[PRE_SCALE], s->reg[MODE1], s->reg[MODE1] & M1_SLEEP ? "true" : "false",
                  s->reg[MODE1] & M1_AI ? "true" : "false");
    for (int c = 0; c < NCH; c++) gb_buf_printf(o, "%s%.4f", c ? "," : "", duty(s, c));
    gb_buf_printf(o, "],\"servos\":[");
    for (int c = 0, first = 1; c < NCH; c++) {
        if (!(s->servo_mask >> c & 1)) continue;
        gb_buf_printf(o, "%s{\"ch\":%d,\"angle\":%.1f,\"signal\":%s,\"pulse_us\":%.0f}", first ? "" : ",", c,
                      s->servo_angle[c], s->servo_signal[c] ? "true" : "false", duty(s, c) / hz * 1e6);
        first = 0;
    }
    gb_buf_printf(o, "]");
    if (!s->hat) return;
    gb_buf_printf(o, ",\"dc\":[");
    for (int m = 0, first = 1; m < 4; m++) {
        if (!(s->dc_mask >> m & 1)) continue;
        double en = duty(s, hat_dc[m][0]), in1 = duty(s, hat_dc[m][1]), in2 = duty(s, hat_dc[m][2]);
        const char *state = en < 0.005 ? "off" : in1 > 0.995 && in2 > 0.995 ? "brake"
                          : in1 < 0.005 && in2 < 0.005 ? "coast" : "drive";
        gb_buf_printf(o, "%s{\"m\":%d,\"speed\":%.1f,\"state\":\"%s\"}", first ? "" : ",", m + 1,
                      100.0 * bridge(s, m), state);
        first = 0;
    }
    gb_buf_printf(o, "],\"steppers\":[");
    for (int k = 0, first = 1; k < 2; k++) {
        if (!(s->stepper_mask >> k & 1)) continue;
        const stepper_t *m = &s->st[k];
        gb_buf_printf(o, "%s{\"port\":%d,\"steps\":%.2f,\"deg\":%.1f,\"energized\":%s,\"fwd\":%u,\"back\":%u,"
                      "\"reversals\":%u,\"slips\":%u}", first ? "" : ",", k + 1, m->rotor / 90.0, m->rotor / 90.0 * 1.8,
                      m->energized ? "true" : "false", m->fwd, m->back, m->reversals, m->slips);
        first = 0;
    }
    gb_buf_printf(o, "]");
}

/* "0,1,5" -> a bit mask, numbers counted from lo. Returns ~0u for a bad list. */
static unsigned parse_list(gb_part_t *p, const char *key, int lo, int hi)
{
    const char *v = gb_cfg(p, key, NULL);
    unsigned mask = 0;
    for (const char *c = v; c && *c;) {
        char *end;
        long n = strtol(c, &end, 10);
        if (end == c || n < lo || n > hi || (*end && *end != ',')) {
            gb_log(p->board, "%s: %s=%s: expected a list of numbers from %d to %d", p->name, key, v, lo, hi);
            return ~0u;
        }
        mask |= 1u << (n - lo);
        c = *end ? end + 1 : end;
    }
    return mask;
}

static pca_t *pca_new(gb_part_t *p, int hat, int def_addr)
{
    pca_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (p->i2c_addr < 0) {
        p->i2c_addr = def_addr;
        p->i2c_bus = (int)gb_cfg_int(p, "bus", 1);
    }
    s->hat = hat;
    pca_reset(s);
    for (int c = 0; c < NCH; c++) s->servo_angle[c] = 90;
    return s;
}

static int pca9685_init(gb_part_t *p)
{
    pca_t *s = pca_new(p, 0, 0x40);
    if (!s) return -1;
    s->servo_mask = parse_list(p, "servo", 0, NCH - 1);
    return s->servo_mask == ~0u ? -1 : 0;
}

static int motorhat_init(gb_part_t *p)
{
    pca_t *s = pca_new(p, 1, 0x60);
    if (!s) return -1;
    s->dc_mask = parse_list(p, "dc", 1, 4);
    s->stepper_mask = parse_list(p, "stepper", 1, 2);
    if (s->dc_mask == ~0u || s->stepper_mask == ~0u) return -1;
    /* Stepper port 1 uses the M1 and M2 terminals, port 2 uses M3 and M4. */
    if (((s->stepper_mask & 1) && (s->dc_mask & 3)) || ((s->stepper_mask & 2) && (s->dc_mask & 12))) {
        gb_log(p->board, "%s: a stepper and a DC motor cannot share terminals", p->name);
        return -1;
    }
    return 0;
}

const gb_part_ops_t gb_part_pca9685 = {
    .type = "pca9685", .summary = "PCA9685 16-channel 12-bit PWM controller (I2C 0x40) driving hobby servos",
    .init = pca9685_init, .i2c_write = pca_write, .i2c_read = pca_read, .general_call = pca_general_call,
    .set = pca_set, .json = pca_json,
};

const gb_part_ops_t gb_part_motorhat = {
    .type = "motorhat", .summary = "Adafruit DC & Stepper Motor HAT: a PCA9685 (I2C 0x60) and two TB6612 H-bridges",
    .init = motorhat_init, .i2c_write = pca_write, .i2c_read = pca_read, .general_call = pca_general_call,
    .set = pca_set, .json = pca_json,
};
