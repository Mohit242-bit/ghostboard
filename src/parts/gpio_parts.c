/*
 * GPIO parts: LED, RGB LED, relay, button, PIR sensor, 7-segment displays,
 * keypad, rotary encoder, HC-SR04 ultrasonic ranger, servo, DRV8833 motor driver.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MS(x) ((uint64_t)(x) * 1000000ULL)
#define US(x) ((uint64_t)(x) * 1000ULL)

static int active_low(gb_part_t *p, int def)
{
    const char *a = gb_cfg(p, "active", def ? "low" : "high");
    return !strcmp(a, "low");
}

/* --------------------------------------------------------------------- LED */

typedef struct { int inverted; } led_t;

static int led_init(gb_part_t *p)
{
    led_t *s = p->state = calloc(1, sizeof *s);
    if (!s || gb_part_add_pin(p, "pin") < 0) return -1;
    s->inverted = active_low(p, 0);
    return 0;
}

static void led_json(gb_part_t *p, gb_buf_t *o)
{
    led_t *s = p->state;
    const gb_pin_t *pin = gb_pin(p->board, p->pins[0]);
    double b;
    if (pin->func == GB_FUNC_PWM) b = pin->pwm_range ? (double)pin->pwm_duty / pin->pwm_range : 0;
    else b = gb_part_pin_out(p, 0) ? 1.0 : 0.0;
    if (s->inverted) b = 1.0 - b;
    if (pin->func == GB_FUNC_IN) b = 0;
    gb_buf_printf(o, "\"on\":%s,\"brightness\":%.3f,\"color\":", b > 0 ? "true" : "false", b);
    gb_buf_json_str(o, gb_cfg(p, "color", "red"));
}

static void touch_pin(gb_part_t *p, int idx, int level) { (void)idx; (void)level; gb_touch(p->board); }
static void touch_pwm(gb_part_t *p, int idx) { (void)idx; gb_touch(p->board); }

const gb_part_ops_t gb_part_led = {
    .type = "led", .summary = "Single LED on one GPIO pin",
    .init = led_init, .pin_change = touch_pin, .pwm_change = touch_pwm, .json = led_json,
};

/* ----------------------------------------------------------------- RGB LED */

static int rgb_init(gb_part_t *p)
{
    if (gb_part_add_pin(p, "r") < 0 || gb_part_add_pin(p, "g") < 0 || gb_part_add_pin(p, "b") < 0) return -1;
    return 0;
}

static void rgb_json(gb_part_t *p, gb_buf_t *o)
{
    int inv = active_low(p, 0);
    gb_buf_printf(o, "\"r\":%d,\"g\":%d,\"b\":%d", gb_part_pin_out(p, 0) ^ inv, gb_part_pin_out(p, 1) ^ inv,
                  gb_part_pin_out(p, 2) ^ inv);
}

const gb_part_ops_t gb_part_rgbled = {
    .type = "rgbled", .summary = "Four-wire RGB LED on three GPIO pins",
    .init = rgb_init, .pin_change = touch_pin, .json = rgb_json,
};

/* ------------------------------------------------------------------- relay */

/* A relay module switching a load (an electromagnet, a lamp). Energized when
 * the program drives the pin to the active level (high by default). Counts
 * how often it switched on, so a test can tell a latch from a momentary press. */
typedef struct { int inverted; int on; unsigned activations; } relay_t;

static int relay_level(gb_part_t *p)
{
    relay_t *s = p->state;
    const gb_pin_t *pin = gb_pin(p->board, p->pins[0]);
    if (pin->func != GB_FUNC_OUT) return 0;            /* an input pin does not drive the coil */
    return gb_part_pin_out(p, 0) ^ s->inverted;
}

static int relay_init(gb_part_t *p)
{
    relay_t *s = p->state = calloc(1, sizeof *s);
    if (!s || gb_part_add_pin(p, "pin") < 0) return -1;
    s->inverted = active_low(p, 0);
    return 0;
}

static void relay_pin(gb_part_t *p, int idx, int level)
{
    (void)idx; (void)level;
    relay_t *s = p->state;
    int on = relay_level(p);
    if (on && !s->on) s->activations++;
    if (on != s->on) gb_log(p->board, "%s: %s %s", p->name, on ? "energized," : "released,", gb_cfg(p, "load", "load"));
    s->on = on;
    gb_touch(p->board);
}

static int relay_set(gb_part_t *p, const char *key, double v)
{
    (void)p; (void)v;
    return strcmp(key, "replug") ? -1 : 0;
}

static void relay_json(gb_part_t *p, gb_buf_t *o)
{
    relay_t *s = p->state;
    gb_buf_printf(o, "\"on\":%s,\"activations\":%u,\"load\":", s->on ? "true" : "false", s->activations);
    gb_buf_json_str(o, gb_cfg(p, "load", "load"));
}

const gb_part_ops_t gb_part_relay = {
    .type = "relay", .summary = "Relay module switching a load (active=low for low-triggered modules)",
    .init = relay_init, .pin_change = relay_pin, .set = relay_set, .json = relay_json,
};

/* ------------------------------------------------------------------ button */

typedef struct { int pressed; int low; } button_t;

static void button_apply(gb_part_t *p)
{
    button_t *s = p->state;
    /* A push button connects the pin to one rail when pressed and leaves it
     * floating when released. The pull resistor decides the released level. */
    gb_part_drive(p, 0, s->pressed ? (s->low ? GB_LOW : GB_HIGH) : GB_FLOAT);
}

static int button_init(gb_part_t *p)
{
    button_t *s = p->state = calloc(1, sizeof *s);
    if (!s || gb_part_add_pin(p, "pin") < 0) return -1;
    s->low = active_low(p, 1);
    button_apply(p);
    return 0;
}

static int button_set(gb_part_t *p, const char *key, double v)
{
    button_t *s = p->state;
    if (!strcmp(key, "pressed") || !strcmp(key, "replug")) {
        if (!strcmp(key, "pressed")) s->pressed = v != 0;
        button_apply(p);
        return 0;
    }
    if (!strcmp(key, "click")) {
        /* Press now, release after v milliseconds (default 150). */
        s->pressed = 1;
        button_apply(p);
        gb_timer_start(p, 0, MS(v > 0 ? v : 150));
        return 0;
    }
    return -1;
}

static void button_timer(gb_part_t *p, int id)
{
    (void)id;
    button_t *s = p->state;
    s->pressed = 0;
    button_apply(p);
    gb_touch(p->board);
}

static void button_json(gb_part_t *p, gb_buf_t *o)
{
    button_t *s = p->state;
    gb_buf_printf(o, "\"pressed\":%s", s->pressed ? "true" : "false");
}

const gb_part_ops_t gb_part_button = {
    .type = "button", .summary = "Push button to ground (or to 3V3 with active=high)",
    .init = button_init, .set = button_set, .timer = button_timer, .json = button_json,
};

/* --------------------------------------------------------------------- PIR */

typedef struct { int motion; } pir_t;

static int pir_init(gb_part_t *p)
{
    pir_t *s = p->state = calloc(1, sizeof *s);
    if (!s || gb_part_add_pin(p, "pin") < 0) return -1;
    gb_part_drive(p, 0, GB_LOW);
    return 0;
}

static int pir_set(gb_part_t *p, const char *key, double v)
{
    pir_t *s = p->state;
    if (!strcmp(key, "motion")) s->motion = v != 0;
    else if (strcmp(key, "replug")) return -1;
    /* A PIR module has a push-pull output: it drives both levels. */
    gb_part_drive(p, 0, s->motion ? GB_HIGH : GB_LOW);
    return 0;
}

static void pir_json(gb_part_t *p, gb_buf_t *o)
{
    pir_t *s = p->state;
    gb_buf_printf(o, "\"motion\":%s", s->motion ? "true" : "false");
}

const gb_part_ops_t gb_part_pir = {
    .type = "pir", .summary = "PIR motion sensor (HC-SR501 style digital output)",
    .init = pir_init, .set = pir_set, .json = pir_json,
};

/* ------------------------------------------------------- 7-segment display */

static const char *const seg_keys[8] = { "a", "b", "c", "d", "e", "f", "g", "dp" };

/* Map a segment bitmask (bit0 = a) to the character it shows, or '?'. */
static char seg_char(unsigned m)
{
    static const struct { unsigned m; char c; } t[] = {
        { 0x3F, '0' }, { 0x06, '1' }, { 0x5B, '2' }, { 0x4F, '3' }, { 0x66, '4' }, { 0x6D, '5' },
        { 0x7D, '6' }, { 0x07, '7' }, { 0x7F, '8' }, { 0x6F, '9' }, { 0x67, '9' }, { 0x00, ' ' },
        { 0x40, '-' }, { 0x77, 'A' }, { 0x7C, 'b' }, { 0x39, 'C' }, { 0x5E, 'd' }, { 0x79, 'E' }, { 0x71, 'F' },
    };
    m &= 0x7F;
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (t[i].m == m) return t[i].c;
    return '?';
}

static unsigned seg_mask(gb_part_t *p, int inv)
{
    unsigned m = 0;
    for (int i = 0; i < 8; i++)
        if (gb_part_pin_out(p, i) ^ inv) m |= 1u << i;
    return m;
}

static int seg7_init(gb_part_t *p)
{
    for (int i = 0; i < 8; i++)
        if (gb_part_add_pin(p, seg_keys[i]) < 0) return -1;
    return 0;
}

static void seg7_json(gb_part_t *p, gb_buf_t *o)
{
    unsigned m = seg_mask(p, active_low(p, 0));
    gb_buf_printf(o, "\"segments\":%u,\"char\":\"%c\"", m, seg_char(m));
}

const gb_part_ops_t gb_part_seg7 = {
    .type = "seg7", .summary = "Single 7-segment display, one GPIO per segment",
    .init = seg7_init, .pin_change = touch_pin, .json = seg7_json,
};

/* Four multiplexed digits: 8 shared segment pins plus 4 digit-select pins.
 * A digit is lit while its select pin is low (common cathode). */
typedef struct {
    unsigned latched[4];
    uint64_t seen_ns[4];
    int      ever[4];
} seg7x4_t;

static int seg7x4_init(gb_part_t *p)
{
    static const char *const dk[4] = { "d1", "d2", "d3", "d4" };
    p->state = calloc(1, sizeof(seg7x4_t));
    if (!p->state) return -1;
    for (int i = 0; i < 8; i++)
        if (gb_part_add_pin(p, seg_keys[i]) < 0) return -1;
    for (int i = 0; i < 4; i++)
        if (gb_part_add_pin(p, dk[i]) < 0) return -1;
    return 0;
}

static void seg7x4_pin(gb_part_t *p, int idx, int level)
{
    (void)idx; (void)level;
    seg7x4_t *s = p->state;
    unsigned m = seg_mask(p, 0);
    for (int d = 0; d < 4; d++) {
        const gb_pin_t *sel = gb_pin(p->board, p->pins[8 + d]);
        if (sel->func == GB_FUNC_OUT && sel->out == 0) {
            if (!s->ever[d] || s->latched[d] != m) gb_touch(p->board);
            s->latched[d] = m;
            s->seen_ns[d] = gb_now(p->board);
            s->ever[d] = 1;
        }
    }
}

static void seg7x4_json(gb_part_t *p, gb_buf_t *o)
{
    seg7x4_t *s = p->state;
    uint64_t now = gb_now(p->board);
    char text[5] = "    ";
    gb_buf_printf(o, "\"digits\":[");
    for (int d = 0; d < 4; d++) {
        /* Persistence of vision: a digit not refreshed for 250 ms is dark. */
        int lit = s->ever[d] && now - s->seen_ns[d] < MS(250);
        unsigned m = lit ? s->latched[d] : 0;
        gb_buf_printf(o, "%s%u", d ? "," : "", m);
        text[d] = seg_char(m);
    }
    gb_buf_printf(o, "],\"text\":\"%s\"", text);
}

const gb_part_ops_t gb_part_seg7x4 = {
    .type = "seg7x4", .summary = "Four-digit multiplexed 7-segment display",
    .init = seg7x4_init, .pin_change = seg7x4_pin, .json = seg7x4_json,
};

/* ------------------------------------------------------------------ keypad */

/* 4x4 matrix keypad. Rows are driven by the application, columns are read.
 * A held key shorts its row to its column. */
typedef struct { int held; /* key index 0..15, or -1 */ } keypad_t;

static void keypad_apply(gb_part_t *p)
{
    keypad_t *s = p->state;
    for (int c = 0; c < 4; c++) {
        int drive = GB_FLOAT;
        if (s->held >= 0 && s->held % 4 == c) {
            const gb_pin_t *row = gb_pin(p->board, p->pins[s->held / 4]);
            if (row->func == GB_FUNC_OUT) drive = row->out ? GB_HIGH : GB_LOW;
        }
        gb_part_drive(p, 4 + c, drive);
    }
}

static int keypad_init(gb_part_t *p)
{
    static const char *const k[8] = { "r1", "r2", "r3", "r4", "c1", "c2", "c3", "c4" };
    keypad_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    for (int i = 0; i < 8; i++)
        if (gb_part_add_pin(p, k[i]) < 0) return -1;
    s->held = -1;
    return 0;
}

static void keypad_pin(gb_part_t *p, int idx, int level) { (void)idx; (void)level; keypad_apply(p); }

static int keypad_set(gb_part_t *p, const char *key, double v)
{
    keypad_t *s = p->state;
    if (!strcmp(key, "key")) {          /* press key index v and release after 400 ms */
        if (v < 0 || v > 15) return -1;
        s->held = (int)v;
        keypad_apply(p);
        gb_timer_start(p, 0, MS(400));
        return 0;
    }
    if (!strcmp(key, "hold")) {         /* -1 releases */
        s->held = v < 0 || v > 15 ? -1 : (int)v;
        keypad_apply(p);
        return 0;
    }
    if (!strcmp(key, "replug")) { keypad_apply(p); return 0; }
    return -1;
}

static void keypad_timer(gb_part_t *p, int id)
{
    (void)id;
    ((keypad_t *)p->state)->held = -1;
    keypad_apply(p);
    gb_touch(p->board);
}

static void keypad_json(gb_part_t *p, gb_buf_t *o)
{
    keypad_t *s = p->state;
    gb_buf_printf(o, "\"held\":%d,\"keys\":", s->held);
    gb_buf_json_str(o, gb_cfg(p, "keys", "123A456B789C*0#D"));
}

const gb_part_ops_t gb_part_keypad = {
    .type = "keypad", .summary = "4x4 matrix keypad",
    .init = keypad_init, .pin_change = keypad_pin, .set = keypad_set, .timer = keypad_timer, .json = keypad_json,
};

/* ---------------------------------------------------------- rotary encoder */

/* KY-040 style: CLK and DT are switches to ground that close in quadrature,
 * SW is the push switch. Mechanical contacts bounce when they open; the
 * bounce is modelled because real firmware relies on it (see docs/parts.md). */
typedef struct {
    int pending;    /* steps left: >0 clockwise, <0 counter-clockwise */
    int phase;      /* 0..3 within the current step, -1 when idle */
    int dir;
    int position;
    int bounce;
    int sw;
} rotary_t;

enum { ROT_CLK = 0, ROT_DT = 1, ROT_SW = 2 };

static void rot_contact(gb_part_t *p, int idx, int closed)
{
    rotary_t *s = p->state;
    if (closed) {
        gb_part_drive(p, idx, GB_LOW);
    } else {
        gb_part_drive(p, idx, GB_FLOAT);
        if (s->bounce) {            /* one bounce: open, close, open */
            gb_part_drive(p, idx, GB_LOW);
            gb_part_drive(p, idx, GB_FLOAT);
        }
    }
}

static void rot_step(gb_part_t *p)
{
    rotary_t *s = p->state;
    if (s->phase < 0) {
        if (!s->pending) return;
        s->dir = s->pending > 0 ? 1 : -1;
        s->pending -= s->dir;
        s->phase = 0;
    }
    /* Clockwise: DT closes, CLK closes, DT opens, CLK opens.
     * Counter-clockwise: the two contacts swap roles. */
    int first = s->dir > 0 ? ROT_DT : ROT_CLK;
    int second = s->dir > 0 ? ROT_CLK : ROT_DT;
    switch (s->phase) {
    case 0: rot_contact(p, first, 1); break;
    case 1: rot_contact(p, second, 1); break;
    case 2: rot_contact(p, first, 0); break;
    case 3: rot_contact(p, second, 0); s->position += s->dir; break;
    }
    s->phase = s->phase == 3 ? -1 : s->phase + 1;
    gb_touch(p->board);
    if (s->phase >= 0 || s->pending) gb_timer_start(p, 0, MS(8));
}

static int rotary_init(gb_part_t *p)
{
    rotary_t *s = p->state = calloc(1, sizeof *s);
    if (!s || gb_part_add_pin(p, "clk") < 0 || gb_part_add_pin(p, "dt") < 0 || gb_part_add_pin(p, "sw") < 0)
        return -1;
    s->phase = -1;
    s->bounce = (int)gb_cfg_int(p, "bounce", 1);
    return 0;
}

static int rotary_set(gb_part_t *p, const char *key, double v)
{
    rotary_t *s = p->state;
    if (!strcmp(key, "turn")) {
        int idle = s->phase < 0 && !s->pending;
        s->pending += (int)v;
        if (idle) rot_step(p);
        return 0;
    }
    if (!strcmp(key, "press")) {
        s->sw = 1;
        gb_part_drive(p, ROT_SW, GB_LOW);
        gb_timer_start(p, 1, MS(v > 0 ? v : 150));
        return 0;
    }
    return strcmp(key, "replug") ? -1 : 0;
}

static void rotary_timer(gb_part_t *p, int id)
{
    rotary_t *s = p->state;
    if (id == 0) { rot_step(p); return; }
    s->sw = 0;
    gb_part_drive(p, ROT_SW, GB_FLOAT);
    gb_touch(p->board);
}

static void rotary_json(gb_part_t *p, gb_buf_t *o)
{
    rotary_t *s = p->state;
    gb_buf_printf(o, "\"position\":%d,\"pressed\":%s,\"busy\":%s", s->position, s->sw ? "true" : "false",
                  s->phase >= 0 || s->pending ? "true" : "false");
}

const gb_part_ops_t gb_part_rotary = {
    .type = "rotary", .summary = "KY-040 rotary encoder with push switch",
    .init = rotary_init, .set = rotary_set, .timer = rotary_timer, .json = rotary_json,
};

/* ----------------------------------------------------------------- HC-SR04 */

/* Ultrasonic ranger. A 10 us pulse on TRIG starts a measurement. The module
 * raises ECHO after a short burst delay and holds it high for the round-trip
 * time of sound: 58 us per centimetre. */
typedef struct {
    double distance_cm;
    int    trig_was_high;
    int    busy;
    unsigned pings;
} hcsr04_t;

enum { US_TRIG = 0, US_ECHO = 1 };

static int hcsr04_init(gb_part_t *p)
{
    hcsr04_t *s = p->state = calloc(1, sizeof *s);
    if (!s || gb_part_add_pin(p, "trig") < 0 || gb_part_add_pin(p, "echo") < 0) return -1;
    s->distance_cm = gb_cfg_num(p, "distance", 50.0);
    gb_part_drive(p, US_ECHO, GB_LOW);
    return 0;
}

static void hcsr04_pin(gb_part_t *p, int idx, int level)
{
    hcsr04_t *s = p->state;
    if (idx != US_TRIG) return;
    if (level) { s->trig_was_high = 1; return; }
    if (!s->trig_was_high || s->busy) return;
    s->trig_was_high = 0;
    s->busy = 1;
    s->pings++;
    gb_timer_start(p, 0, US(460));      /* eight 40 kHz cycles, then listen */
}

static void hcsr04_timer(gb_part_t *p, int id)
{
    hcsr04_t *s = p->state;
    if (id == 0) {
        gb_part_drive(p, US_ECHO, GB_HIGH);
        double d = s->distance_cm;
        /* Out of range (2 cm to 400 cm): the module times out after 38 ms. */
        uint64_t width = (d < 2.0 || d > 400.0) ? MS(38) : (uint64_t)(d * 58.0 * 1000.0);
        gb_timer_start(p, 1, width);
    } else {
        gb_part_drive(p, US_ECHO, GB_LOW);
        s->busy = 0;
    }
    gb_touch(p->board);
}

static int hcsr04_set(gb_part_t *p, const char *key, double v)
{
    hcsr04_t *s = p->state;
    if (!strcmp(key, "distance")) { s->distance_cm = v; return 0; }
    if (!strcmp(key, "replug")) { s->busy = 0; gb_part_drive(p, US_ECHO, GB_LOW); return 0; }
    return -1;
}

static void hcsr04_json(gb_part_t *p, gb_buf_t *o)
{
    hcsr04_t *s = p->state;
    gb_buf_printf(o, "\"distance\":%.1f,\"pings\":%u", s->distance_cm, s->pings);
}

const gb_part_ops_t gb_part_hcsr04 = {
    .type = "hcsr04", .summary = "HC-SR04 ultrasonic distance sensor",
    .init = hcsr04_init, .pin_change = hcsr04_pin, .timer = hcsr04_timer, .set = hcsr04_set, .json = hcsr04_json,
};

/* ------------------------------------------------------------------- servo */

static int servo_init(gb_part_t *p) { return gb_part_add_pin(p, "pin") < 0 ? -1 : 0; }

static void servo_json(gb_part_t *p, gb_buf_t *o)
{
    const gb_pin_t *pin = gb_pin(p->board, p->pins[0]);
    double angle = 0, pulse_ms = 0;
    int driven = pin->func == GB_FUNC_PWM && pin->pwm_freq > 0 && pin->pwm_duty > 0;
    if (driven) {
        /* Hobby servo: 0.5 ms pulse = 0 degrees, 2.5 ms = 180 degrees. */
        pulse_ms = (double)pin->pwm_duty / pin->pwm_range * 1000.0 / pin->pwm_freq;
        angle = (pulse_ms - 0.5) / 2.0 * 180.0;
        if (angle < 0) angle = 0;
        if (angle > 180) angle = 180;
    }
    gb_buf_printf(o, "\"angle\":%.1f,\"pulse_ms\":%.3f,\"driven\":%s", angle, pulse_ms, driven ? "true" : "false");
}

const gb_part_ops_t gb_part_servo = {
    .type = "servo", .summary = "Hobby servo on a PWM pin (50 Hz)",
    .init = servo_init, .pwm_change = touch_pwm, .json = servo_json,
};

/* ----------------------------------------------------------------- DRV8833 */

/* Dual H-bridge. EN (nSLEEP) carries the PWM speed, xIN1/xIN2 the direction. */
enum { MOT_EN = 0, MOT_AIN1, MOT_AIN2, MOT_BIN1, MOT_BIN2 };

static int drv8833_init(gb_part_t *p)
{
    static const char *const k[5] = { "en", "ain1", "ain2", "bin1", "bin2" };
    for (int i = 0; i < 5; i++)
        if (gb_part_add_pin(p, k[i]) < 0) return -1;
    return 0;
}

void gb_drv8833_speeds(gb_part_t *p, double *a, double *b)
{
    const gb_pin_t *en = gb_pin(p->board, p->pins[MOT_EN]);
    double power;
    if (en->func == GB_FUNC_PWM) power = en->pwm_range ? (double)en->pwm_duty / en->pwm_range : 0;
    else power = gb_part_pin_out(p, MOT_EN) ? 1.0 : 0.0;
    *a = power * (gb_part_pin_out(p, MOT_AIN1) - gb_part_pin_out(p, MOT_AIN2));
    *b = power * (gb_part_pin_out(p, MOT_BIN1) - gb_part_pin_out(p, MOT_BIN2));
}

static void drv8833_json(gb_part_t *p, gb_buf_t *o)
{
    double a, b;
    gb_drv8833_speeds(p, &a, &b);
    gb_buf_printf(o, "\"a\":%.3f,\"b\":%.3f", a, b);
}

const gb_part_ops_t gb_part_drv8833 = {
    .type = "drv8833", .summary = "DRV8833 dual motor driver (A = right, B = left)",
    .init = drv8833_init, .pin_change = touch_pin, .pwm_change = touch_pwm, .json = drv8833_json,
};
