/*
 * I2C parts: BH1750 light sensor, SHT3x temperature/humidity sensor,
 * PCF8591 ADC/DAC, HD44780 LCD behind a PCF8574 backpack, SN3218 LED driver.
 * Each model follows the register behaviour in the part's datasheet.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ BH1750 */

typedef struct {
    double  lux;
    int     powered;
    uint8_t mode;       /* last measurement opcode, 0 when none */
    uint8_t mtreg;      /* measurement time register, 69 after power-up */
} bh1750_t;

static int bh1750_init(gb_part_t *p)
{
    bh1750_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->lux = gb_cfg_num(p, "lux", 300.0);
    s->mtreg = 69;
    return 0;
}

static int bh1750_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    bh1750_t *s = p->state;
    if (n != 1) return -1;              /* every BH1750 command is one opcode byte */
    switch (d[0]) {
    case 0x00: s->powered = 0; s->mode = 0; break;                 /* power down */
    case 0x01: s->powered = 1; break;                              /* power on */
    case 0x07: break;                                              /* reset data register */
    case 0x10: case 0x11: case 0x13:                               /* continuous modes */
    case 0x20: case 0x21: case 0x23:                               /* one-time modes */
        s->powered = 1; s->mode = d[0]; break;
    default:
        /* Measurement time: 01000_MT[7:5] sets the high bits, 011_MT[4:0] the low bits. */
        if ((d[0] & 0xF8) == 0x40) s->mtreg = (uint8_t)((s->mtreg & 0x1F) | (d[0] & 0x07) << 5);
        else if ((d[0] & 0xE0) == 0x60) s->mtreg = (uint8_t)((s->mtreg & 0xE0) | (d[0] & 0x1F));
        else return -1;
        break;
    }
    gb_touch(p->board);
    return 0;
}

static int bh1750_read(gb_part_t *p, uint8_t *d, size_t n)
{
    bh1750_t *s = p->state;
    /* Count = lux * 1.2 in the 1 lx modes at the default measurement time (69),
     * proportional to the measurement time register, twice that in H-resolution
     * mode 2, in steps of four in the 4 lx low-resolution mode. */
    double counts = 0;
    if (s->powered && s->mode) {
        counts = s->lux * 1.2 * s->mtreg / 69.0;
        if ((s->mode & 0x0F) == 0x01) counts *= 2.0;
        if ((s->mode & 0x0F) == 0x03) counts = floor(counts / 4.0) * 4.0;
    }
    if (counts > 65535) counts = 65535;
    if (counts < 0) counts = 0;
    unsigned raw = (unsigned)(counts + 0.5);
    for (size_t i = 0; i < n; i++) d[i] = i == 0 ? raw >> 8 : i == 1 ? raw & 0xFF : 0xFF;
    return 0;
}

static int bh1750_set(gb_part_t *p, const char *key, double v)
{
    bh1750_t *s = p->state;
    if (!strcmp(key, "lux")) { s->lux = v < 0 ? 0 : v; return 0; }
    return strcmp(key, "replug") ? -1 : 0;
}

static void bh1750_json(gb_part_t *p, gb_buf_t *o)
{
    bh1750_t *s = p->state;
    gb_buf_printf(o, "\"lux\":%.1f,\"measuring\":%s", s->lux, s->powered && s->mode ? "true" : "false");
}

const gb_part_ops_t gb_part_bh1750 = {
    .type = "bh1750", .summary = "BH1750 ambient light sensor (I2C 0x23)",
    .init = bh1750_init, .i2c_write = bh1750_write, .i2c_read = bh1750_read, .set = bh1750_set, .json = bh1750_json,
};

/* ------------------------------------------------------------------- SHT3x */

typedef struct {
    double temp_c, humidity;
    int    ready;       /* a measurement result is waiting to be read */
    int    periodic;
    unsigned status;
} sht3x_t;

uint8_t gb_crc8_sht(const uint8_t *d, size_t n)
{
    uint8_t crc = 0xFF;                 /* polynomial 0x31, init 0xFF (datasheet 4.12) */
    for (size_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (int b = 0; b < 8; b++) crc = crc & 0x80 ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

static int sht3x_init(gb_part_t *p)
{
    sht3x_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->temp_c = gb_cfg_num(p, "temp", 24.5);
    s->humidity = gb_cfg_num(p, "humidity", 45.0);
    s->status = 0x8010;                 /* alert pending + reset detected after power-up */
    return 0;
}

static int sht3x_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    sht3x_t *s = p->state;
    if (n < 2) return -1;
    unsigned cmd = (unsigned)d[0] << 8 | d[1];
    switch (d[0]) {
    case 0x2C: case 0x24:                               /* single shot */
        s->ready = 1; break;
    case 0x20: case 0x21: case 0x22: case 0x23: case 0x27:  /* periodic */
        s->periodic = 1; s->ready = 1; break;
    case 0xE0:                                          /* fetch data */
        if (!s->periodic) return -1;
        s->ready = 1; break;
    case 0x30:
        if (cmd == 0x3093) { s->periodic = 0; s->ready = 0; }           /* break */
        else if (cmd == 0x30A2) { s->periodic = 0; s->ready = 0; s->status = 0x8010; } /* soft reset */
        else if (cmd == 0x3041) s->status = 0;                          /* clear status */
        else if (cmd == 0x306D) s->status |= 0x2000;                    /* heater on */
        else if (cmd == 0x3066) s->status &= ~0x2000u;                  /* heater off */
        else return -1;
        break;
    case 0xF3:
        if (cmd != 0xF32D) return -1;                   /* read status */
        s->ready = 2; break;
    default:
        return -1;
    }
    return 0;
}

static int sht3x_read(gb_part_t *p, uint8_t *d, size_t n)
{
    sht3x_t *s = p->state;
    uint8_t out[6];
    size_t have;
    if (s->ready == 2) {
        out[0] = (uint8_t)(s->status >> 8); out[1] = (uint8_t)s->status; out[2] = gb_crc8_sht(out, 2);
        have = 3;
    } else if (s->ready == 1) {
        double t = s->temp_c, h = s->humidity;
        if (t < -45) t = -45;
        if (t > 130) t = 130;
        if (h < 0) h = 0;
        if (h > 100) h = 100;
        unsigned rt = (unsigned)((t + 45.0) / 175.0 * 65535.0 + 0.5);
        unsigned rh = (unsigned)(h / 100.0 * 65535.0 + 0.5);
        out[0] = (uint8_t)(rt >> 8); out[1] = (uint8_t)rt; out[2] = gb_crc8_sht(out, 2);
        out[3] = (uint8_t)(rh >> 8); out[4] = (uint8_t)rh; out[5] = gb_crc8_sht(out + 3, 2);
        have = 6;
    } else {
        return -1;                      /* no measurement pending: the sensor NACKs */
    }
    if (!s->periodic || s->ready == 2) s->ready = 0;
    for (size_t i = 0; i < n; i++) d[i] = i < have ? out[i] : 0xFF;
    return 0;
}

static int sht3x_set(gb_part_t *p, const char *key, double v)
{
    sht3x_t *s = p->state;
    if (!strcmp(key, "temp")) { s->temp_c = v; return 0; }
    if (!strcmp(key, "humidity")) { s->humidity = v; return 0; }
    return strcmp(key, "replug") ? -1 : 0;
}

static void sht3x_json(gb_part_t *p, gb_buf_t *o)
{
    sht3x_t *s = p->state;
    gb_buf_printf(o, "\"temp\":%.2f,\"humidity\":%.2f", s->temp_c, s->humidity);
}

const gb_part_ops_t gb_part_sht3x = {
    .type = "sht3x", .summary = "SHT30/SHT31 temperature and humidity sensor (I2C 0x44)",
    .init = sht3x_init, .i2c_write = sht3x_write, .i2c_read = sht3x_read, .set = sht3x_set, .json = sht3x_json,
};

/* ----------------------------------------------------------------- PCF8591 */

typedef struct {
    uint8_t ain[4];
    uint8_t control;
    uint8_t dac;
    uint8_t last;       /* result of the previous conversion */
} pcf8591_t;

static int pcf8591_init(gb_part_t *p)
{
    pcf8591_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->ain[0] = (uint8_t)gb_cfg_int(p, "ain0", 128);
    s->ain[1] = (uint8_t)gb_cfg_int(p, "ain1", 90);
    s->ain[2] = (uint8_t)gb_cfg_int(p, "ain2", 60);
    s->ain[3] = (uint8_t)gb_cfg_int(p, "ain3", 30);
    s->last = 0x80;                     /* first byte after power-on (datasheet 8.4) */
    return 0;
}

static int pcf8591_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    pcf8591_t *s = p->state;
    if (n >= 1) s->control = d[0];
    for (size_t i = 1; i < n; i++) s->dac = d[i];
    gb_touch(p->board);
    return 0;
}

static int pcf8591_read(gb_part_t *p, uint8_t *d, size_t n)
{
    pcf8591_t *s = p->state;
    /* Each byte sent is the result of the previous conversion; reading it
     * starts the next one. That is why drivers read twice. */
    for (size_t i = 0; i < n; i++) {
        d[i] = s->last;
        unsigned ch = s->control & 0x03;
        s->last = s->ain[ch];
        if (s->control & 0x04) s->control = (uint8_t)((s->control & ~0x03u) | ((ch + 1) & 0x03));
    }
    return 0;
}

static int pcf8591_set(gb_part_t *p, const char *key, double v)
{
    pcf8591_t *s = p->state;
    if (!strncmp(key, "ain", 3) && key[3] >= '0' && key[3] <= '3' && !key[4]) {
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        s->ain[key[3] - '0'] = (uint8_t)v;
        return 0;
    }
    return strcmp(key, "replug") ? -1 : 0;
}

static void pcf8591_json(gb_part_t *p, gb_buf_t *o)
{
    pcf8591_t *s = p->state;
    gb_buf_printf(o, "\"ain\":[%u,%u,%u,%u],\"aout\":%u,\"aout_on\":%s", s->ain[0], s->ain[1], s->ain[2], s->ain[3],
                  s->dac, s->control & 0x40 ? "true" : "false");
}

const gb_part_ops_t gb_part_pcf8591 = {
    .type = "pcf8591", .summary = "PCF8591 8-bit ADC (4 inputs) and DAC (I2C 0x48)",
    .init = pcf8591_init, .i2c_write = pcf8591_write, .i2c_read = pcf8591_read, .set = pcf8591_set,
    .json = pcf8591_json,
};

/* ------------------------------------------------- LCD1602 (HD44780 + PCF8574) */

/* PCF8574 port wiring on the common I2C backpack:
 * P0 = RS, P1 = RW, P2 = E, P3 = backlight, P4..P7 = D4..D7. */
#define LCD_RS 0x01
#define LCD_E  0x04
#define LCD_BL 0x08

typedef struct {
    uint8_t port;           /* current PCF8574 output latch */
    int     four_bit;
    int     have_high;      /* a high nibble is waiting for its low nibble */
    uint8_t high;
    uint8_t ddram[0x68];
    uint8_t addr;
    int     in_cgram;
    int     increment;
    int     display_on, cursor_on, blink_on;
    unsigned bytes;
} lcd_t;

static void lcd_clear(lcd_t *s)
{
    memset(s->ddram, ' ', sizeof s->ddram);
    s->addr = 0;
    s->in_cgram = 0;
    s->increment = 1;
}

static int lcd_init(gb_part_t *p)
{
    lcd_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    lcd_clear(s);
    s->port = 0xFF;                     /* PCF8574 powers up with all pins high */
    return 0;
}

static void lcd_exec(lcd_t *s, int rs, uint8_t v)
{
    s->bytes++;
    if (rs) {                           /* data write */
        if (!s->in_cgram && s->addr < sizeof s->ddram) s->ddram[s->addr] = v;
        s->addr = (uint8_t)((s->addr + (s->increment ? 1 : -1)) & 0x7F);
        return;
    }
    if (v & 0x80) { s->addr = v & 0x7F; s->in_cgram = 0; }          /* set DDRAM address */
    else if (v & 0x40) { s->in_cgram = 1; }                         /* set CGRAM address */
    else if (v & 0x20) { s->four_bit = !(v & 0x10); }               /* function set */
    else if (v & 0x10) { /* cursor/display shift: not modelled */ }
    else if (v & 0x08) { s->display_on = !!(v & 4); s->cursor_on = !!(v & 2); s->blink_on = v & 1; }
    else if (v & 0x04) { s->increment = !!(v & 2); }                /* entry mode */
    else if (v & 0x02) { s->addr = 0; s->in_cgram = 0; }            /* return home */
    else if (v & 0x01) { lcd_clear(s); }                            /* clear display */
}

/* The HD44780 latches on the falling edge of E. Data and RS are sampled just
 * before the edge, so a write that drops E and the data lines together still
 * latches the old data (hold time 10 ns, datasheet figure 25). */
static void lcd_port_write(gb_part_t *p, uint8_t v)
{
    lcd_t *s = p->state;
    uint8_t prev = s->port;
    s->port = v;
    if (!(prev & LCD_E) || (v & LCD_E)) return;
    uint8_t nib = prev >> 4;
    int rs = prev & LCD_RS;
    if (!s->four_bit) {
        /* 8-bit interface with only D4..D7 wired: the low nibble reads as 0. */
        lcd_exec(s, rs, (uint8_t)(nib << 4));
        s->have_high = 0;
    } else if (!s->have_high) {
        s->high = nib;
        s->have_high = 1;
    } else {
        s->have_high = 0;
        lcd_exec(s, rs, (uint8_t)(s->high << 4 | nib));
    }
}

static int lcd_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++) lcd_port_write(p, d[i]);
    gb_touch(p->board);
    return 0;
}

static int lcd_read(gb_part_t *p, uint8_t *d, size_t n)
{
    lcd_t *s = p->state;
    memset(d, s->port, n);
    return 0;
}

void gb_lcd_line(gb_part_t *p, int line, char out[17])
{
    lcd_t *s = p->state;
    for (int i = 0; i < 16; i++) {
        uint8_t c = s->ddram[(line ? 0x40 : 0x00) + i];
        out[i] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    out[16] = 0;
}

static void lcd_json(gb_part_t *p, gb_buf_t *o)
{
    lcd_t *s = p->state;
    char l0[17], l1[17];
    gb_lcd_line(p, 0, l0);
    gb_lcd_line(p, 1, l1);
    gb_buf_printf(o, "\"lines\":[");
    gb_buf_json_str(o, s->display_on ? l0 : "                ");
    gb_buf_printf(o, ",");
    gb_buf_json_str(o, s->display_on ? l1 : "                ");
    gb_buf_printf(o, "],\"backlight\":%s,\"display\":%s,\"bytes\":%u", s->port & LCD_BL ? "true" : "false",
                  s->display_on ? "true" : "false", s->bytes);
}

const gb_part_ops_t gb_part_lcd1602 = {
    .type = "lcd1602", .summary = "16x2 character LCD (HD44780) with PCF8574 I2C backpack (0x27)",
    .init = lcd_init, .i2c_write = lcd_write, .i2c_read = lcd_read, .json = lcd_json,
};

/* ------------------------------------------------------------------ SN3218 */

typedef struct {
    uint8_t reg[0x18];
    uint8_t shown[18];      /* PWM values latched by the update register */
    uint8_t enable[3];
    int     running;
} sn3218_t;

static int sn3218_init(gb_part_t *p)
{
    p->state = calloc(1, sizeof(sn3218_t));
    return p->state ? 0 : -1;
}

static int sn3218_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    sn3218_t *s = p->state;
    if (n < 1) return -1;
    unsigned r = d[0];
    for (size_t i = 1; i < n; i++, r++) {
        if (r > 0x17) return -1;
        s->reg[r] = d[i];
        if (r == 0x00) s->running = d[i] & 1;
        else if (r == 0x16) {               /* latch PWM and enable registers */
            memcpy(s->shown, &s->reg[0x01], 18);
            for (int k = 0; k < 3; k++) s->enable[k] = s->reg[0x13 + k] & 0x3F;
        } else if (r == 0x17) {             /* software reset */
            memset(s, 0, sizeof *s);
        }
    }
    gb_touch(p->board);
    return 0;
}

static void sn3218_json(gb_part_t *p, gb_buf_t *o)
{
    sn3218_t *s = p->state;
    gb_buf_printf(o, "\"running\":%s,\"ch\":[", s->running ? "true" : "false");
    for (int i = 0; i < 18; i++) {
        int on = s->running && (s->enable[i / 6] >> (i % 6) & 1);
        gb_buf_printf(o, "%s%u", i ? "," : "", on ? s->shown[i] : 0);
    }
    gb_buf_printf(o, "]");
}

const gb_part_ops_t gb_part_sn3218 = {
    .type = "sn3218", .summary = "SN3218 18-channel LED driver, six RGB LEDs (I2C 0x54, write-only)",
    .init = sn3218_init, .i2c_write = sn3218_write, .json = sn3218_json,
};
