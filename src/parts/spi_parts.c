/*
 * SPI parts: MAX7219 8x8 LED matrix driver, MCP3008 10-bit ADC (with a
 * joystick on channels 0 and 1), WS281x LED strip driven from MOSI.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------------- MAX7219 */

typedef struct {
    uint8_t digit[8];
    uint8_t decode, intensity, scan_limit, shutdown, test;
    unsigned frames;
} max7219_t;

static int max7219_init(gb_part_t *p)
{
    max7219_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->shutdown = 1;                    /* datasheet: powers up in shutdown, display blank */
    return 0;
}

static int max7219_xfer(gb_part_t *p, uint8_t *buf, size_t n)
{
    max7219_t *s = p->state;
    /* The chip is a 16-bit shift register latched when chip select rises:
     * only the last two bytes of a transfer count. DOUT is not wired back. */
    if (n >= 2) {
        uint8_t reg = buf[n - 2] & 0x0F, val = buf[n - 1];
        if (reg >= 1 && reg <= 8) s->digit[reg - 1] = val;
        else if (reg == 0x09) s->decode = val;
        else if (reg == 0x0A) s->intensity = val & 0x0F;
        else if (reg == 0x0B) s->scan_limit = val & 0x07;
        else if (reg == 0x0C) s->shutdown = !(val & 1);
        else if (reg == 0x0F) s->test = val & 1;
        s->frames++;
        gb_touch(p->board);
    }
    memset(buf, 0, n);
    return 0;
}

static void max7219_json(gb_part_t *p, gb_buf_t *o)
{
    max7219_t *s = p->state;
    int lit = !s->shutdown || s->test;
    gb_buf_printf(o, "\"on\":%s,\"intensity\":%u,\"rows\":[", lit ? "true" : "false", s->intensity);
    for (int i = 0; i < 8; i++) {
        unsigned v = s->test ? 0xFF : (lit && i <= s->scan_limit ? s->digit[i] : 0);
        gb_buf_printf(o, "%s%u", i ? "," : "", v);
    }
    gb_buf_printf(o, "],\"frames\":%u", s->frames);
}

const gb_part_ops_t gb_part_max7219 = {
    .type = "max7219", .summary = "MAX7219 driving an 8x8 LED matrix (SPI)",
    .init = max7219_init, .spi_xfer = max7219_xfer, .json = max7219_json,
    .spi_max_hz = 10000000,             /* datasheet: 10 MHz serial interface */
};

/* ----------------------------------------------------------------- MCP3008 */

typedef struct { unsigned ch[8]; } mcp3008_t;

static int mcp3008_init(gb_part_t *p)
{
    mcp3008_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    for (int i = 0; i < 8; i++) s->ch[i] = 512;
    s->ch[0] = (unsigned)gb_cfg_int(p, "x", 512);
    s->ch[1] = (unsigned)gb_cfg_int(p, "y", 512);
    return 0;
}

static int mcp3008_xfer(gb_part_t *p, uint8_t *buf, size_t n)
{
    mcp3008_t *s = p->state;
    /* Datasheet figure 6-1: start bit, then SGL/DIFF and D2..D0. The result
     * follows a null bit, MSB first, 10 bits. Work on the bit stream so any
     * byte alignment the master chooses is handled. */
    uint8_t out[16];
    if (n > sizeof out) n = sizeof out;
    memset(out, 0, n);
    size_t bits = n * 8;
    for (size_t i = 0; i < bits; i++) {
        if (!(buf[i / 8] >> (7 - i % 8) & 1)) continue;         /* look for the start bit */
        if (i + 4 >= bits) break;
        unsigned cfg = 0;
        for (int k = 1; k <= 4; k++) cfg = cfg << 1 | (buf[(i + k) / 8] >> (7 - (i + k) % 8) & 1);
        unsigned single = cfg >> 3, chan = cfg & 7;
        unsigned v = s->ch[chan] & 0x3FF;
        if (!single) {                                          /* pseudo-differential pair */
            int d = (int)s->ch[chan & ~1u] - (int)s->ch[chan | 1u];
            if (chan & 1) d = -d;
            v = d < 0 ? 0 : (unsigned)d & 0x3FF;
        }
        size_t first = i + 7;       /* 4 config bits, sample time, null bit, then B9 */
        for (int k = 0; k < 10 && first + k < bits; k++)
            if (v >> (9 - k) & 1) out[(first + k) / 8] |= (uint8_t)(1u << (7 - (first + k) % 8));
        break;
    }
    memcpy(buf, out, n);
    return 0;
}

static int mcp3008_set(gb_part_t *p, const char *key, double v)
{
    mcp3008_t *s = p->state;
    if (v < 0) v = 0;
    if (v > 1023) v = 1023;
    if (!strcmp(key, "x")) { s->ch[0] = (unsigned)v; return 0; }
    if (!strcmp(key, "y")) { s->ch[1] = (unsigned)v; return 0; }
    if (!strncmp(key, "ch", 2) && key[2] >= '0' && key[2] <= '7' && !key[3]) { s->ch[key[2] - '0'] = (unsigned)v; return 0; }
    return strcmp(key, "replug") ? -1 : 0;
}

static void mcp3008_json(gb_part_t *p, gb_buf_t *o)
{
    mcp3008_t *s = p->state;
    gb_buf_printf(o, "\"ch\":[");
    for (int i = 0; i < 8; i++) gb_buf_printf(o, "%s%u", i ? "," : "", s->ch[i]);
    gb_buf_printf(o, "]");
}

const gb_part_ops_t gb_part_mcp3008 = {
    .type = "mcp3008", .summary = "MCP3008 10-bit ADC with a joystick on channels 0 (X) and 1 (Y)",
    .init = mcp3008_init, .spi_xfer = mcp3008_xfer, .set = mcp3008_set, .json = mcp3008_json,
    .spi_pure = 1,                      /* its reply is worked out from the bits it was sent */
    .spi_max_hz = 3600000,              /* datasheet: 3.6 MHz at 5 V, 1.35 MHz at 2.7 V */
};

/* ------------------------------------------------------------------ WS281x */

#define WS_MAX_LEDS 256

typedef struct {
    int      count;
    int      colors;        /* 3, or 4 for RGBW strips */
    char     order[5];      /* wire order, e.g. "grb" */
    uint32_t led[WS_MAX_LEDS];  /* 0x00RRGGBB */
    unsigned frames;
} ws281x_t;

static int ws281x_init(gb_part_t *p)
{
    ws281x_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->count = (int)gb_cfg_int(p, "count", 64);
    if (s->count < 1 || s->count > WS_MAX_LEDS) return -1;
    snprintf(s->order, sizeof s->order, "%s", gb_cfg(p, "order", "grb"));
    s->colors = (int)strlen(s->order);
    return (s->colors == 3 || s->colors == 4) ? 0 : -1;
}

static int popcount8(uint8_t v) { int c = 0; for (; v; v >>= 1) c += v & 1; return c; }

/* The strip has one data wire. The master fakes the WS281x pulse train with
 * SPI: every SPI byte is one LED bit, a mostly-high byte is a 1 and a
 * mostly-low byte is a 0. An all-zero stretch is the reset (latch) gap. */
static int ws281x_xfer(gb_part_t *p, uint8_t *buf, size_t n)
{
    ws281x_t *s = p->state;
    size_t i = 0;
    while (i < n && buf[i] == 0) i++;
    int led = 0;
    while (led < s->count && i + (size_t)s->colors * 8 <= n) {
        uint8_t c[4] = { 0, 0, 0, 0 };
        for (int k = 0; k < s->colors; k++)
            for (int b = 0; b < 8; b++) c[k] = (uint8_t)(c[k] << 1 | (popcount8(buf[i++]) >= 4));
        uint32_t r = 0, g = 0, bl = 0;
        for (int k = 0; k < s->colors; k++) {
            if (s->order[k] == 'r') r = c[k];
            else if (s->order[k] == 'g') g = c[k];
            else if (s->order[k] == 'b') bl = c[k];
        }
        s->led[led++] = r << 16 | g << 8 | bl;
    }
    if (led) { s->frames++; gb_touch(p->board); }
    memset(buf, 0, n);
    return 0;
}

static void ws281x_json(gb_part_t *p, gb_buf_t *o)
{
    ws281x_t *s = p->state;
    gb_buf_printf(o, "\"count\":%d,\"cols\":%ld,\"frames\":%u,\"leds\":[", s->count, gb_cfg_int(p, "cols", 8), s->frames);
    for (int i = 0; i < s->count; i++) gb_buf_printf(o, "%s%u", i ? "," : "", s->led[i]);
    gb_buf_printf(o, "]");
}

const gb_part_ops_t gb_part_ws281x = {
    .type = "ws281x", .summary = "WS2812/SK6812 LED strip or matrix on SPI MOSI",
    .init = ws281x_init, .spi_xfer = ws281x_xfer, .json = ws281x_json,
};
