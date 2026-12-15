/*
 * GhostBoard core: pins, parts, timers, transaction log.
 * Portable C, no QNX calls. The caller provides locking.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GB_MAX_TIMERS 64

typedef struct {
    int        used;
    gb_part_t *part;
    int        id;
    uint64_t   at_ns;
} gb_timer_t;

/* An SPI transfer that came in pieces (gb_app_spi_piece) and is still open:
 * chip select is down. */
typedef struct { int dev; size_t len; uint8_t *tx; } spi_open_t;

struct gb_board {
    gb_pin_t   pins[GB_NUM_PINS];
    gb_part_t *parts[GB_MAX_PARTS];
    int        nparts;
    gb_timer_t timers[GB_MAX_TIMERS];
    uint64_t   now_ns;
    uint64_t   version;
    gb_edge_fn edge_fn;
    void      *edge_arg;
    gb_log_entry_t log[GB_LOG_SIZE];
    uint64_t   log_seq;      /* sequence number of the newest entry */
    char       title[64];
    uint64_t   rng;          /* fault injection: seeded, so a campaign can be repeated exactly */
    spi_open_t spi_open[GB_SPI_BUSES];   /* one per bus */
};

#define GB_RNG_SEED 0x9E3779B97F4A7C15ULL
/* Timer ids at or above this belong to the core (fault injection), not the part. */
#define GB_FAULT_TIMER_ON  1000
#define GB_FAULT_TIMER_OFF 1001
#define GB_NOT_GLITCHED    99

/* ------------------------------------------------------------------ buffer */

void gb_buf_init(gb_buf_t *b) { b->data = NULL; b->len = 0; b->cap = 0; }
void gb_buf_free(gb_buf_t *b) { free(b->data); gb_buf_init(b); }
void gb_buf_reset(gb_buf_t *b) { b->len = 0; if (b->data) b->data[0] = 0; }

static int buf_reserve(gb_buf_t *b, size_t extra)
{
    if (b->len + extra + 1 <= b->cap) return 0;
    size_t cap = b->cap ? b->cap * 2 : 1024;
    while (cap < b->len + extra + 1) cap *= 2;
    char *d = realloc(b->data, cap);
    if (!d) return -1;
    b->data = d;
    b->cap = cap;
    return 0;
}

void gb_buf_printf(gb_buf_t *b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0 || buf_reserve(b, (size_t)n)) return;
    va_start(ap, fmt);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    b->len += (size_t)n;
}

void gb_buf_json_str(gb_buf_t *b, const char *s)
{
    gb_buf_printf(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') gb_buf_printf(b, "\\%c", c);
        else if (c == '\n') gb_buf_printf(b, "\\n");
        else if (c < 0x20) gb_buf_printf(b, "\\u%04x", c);
        else gb_buf_printf(b, "%c", c);
    }
    gb_buf_printf(b, "\"");
}

/* ------------------------------------------------------------------- board */

gb_board_t *gb_board_new(void)
{
    gb_board_t *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    for (int i = 0; i < GB_NUM_PINS; i++) {
        b->pins[i].ext = GB_FLOAT;
        b->pins[i].pwm_range = 1024;
    }
    snprintf(b->title, sizeof b->title, "GhostBoard");
    b->rng = GB_RNG_SEED;
    return b;
}

void gb_board_free(gb_board_t *b)
{
    if (!b) return;
    for (int i = 0; i < b->nparts; i++) {
        free(b->parts[i]->state);
        free(b->parts[i]);
    }
    for (int i = 0; i < GB_SPI_BUSES; i++) free(b->spi_open[i].tx);
    free(b);
}

void gb_board_set_edge_hook(gb_board_t *b, gb_edge_fn fn, void *arg)
{
    b->edge_fn = fn;
    b->edge_arg = arg;
}

void gb_touch(gb_board_t *b) { b->version++; }
uint64_t gb_version(gb_board_t *b) { return b->version; }

void gb_log(gb_board_t *b, const char *fmt, ...)
{
    gb_log_entry_t *e = &b->log[(b->log_seq) % GB_LOG_SIZE];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->text, sizeof e->text, fmt, ap);
    va_end(ap);
    e->t_ns = b->now_ns;
    b->log_seq++;
    b->version++;
}

uint64_t gb_log_json(gb_board_t *b, uint64_t after, gb_buf_t *out)
{
    uint64_t first = b->log_seq > GB_LOG_SIZE ? b->log_seq - GB_LOG_SIZE : 0;
    if (after < first) after = first;
    gb_buf_printf(out, "[");
    for (uint64_t s = after; s < b->log_seq; s++) {
        gb_log_entry_t *e = &b->log[s % GB_LOG_SIZE];
        gb_buf_printf(out, "%s{\"seq\":%llu,\"t\":%.6f,\"text\":", s > after ? "," : "",
                      (unsigned long long)(s + 1), (double)e->t_ns / 1e9);
        gb_buf_json_str(out, e->text);
        gb_buf_printf(out, "}");
    }
    gb_buf_printf(out, "]");
    return b->log_seq;
}

/* -------------------------------------------------------------------- pins */

static int pin_ok(int pin) { return pin >= 0 && pin < GB_NUM_PINS; }

static int effective_level(const gb_pin_t *p)
{
    if (p->func == GB_FUNC_OUT) return p->out;
    if (p->func == GB_FUNC_PWM) return p->pwm_duty > 0;
    if (p->ext != GB_FLOAT) return p->ext;
    return p->pud == GB_PUD_UP ? 1 : 0;
}

/* Recompute a pin's level. Fire the edge hook when an input changes. */
static void pin_update(gb_board_t *b, int pin)
{
    gb_pin_t *p = &b->pins[pin];
    int level = effective_level(p);
    if (level == p->level) return;
    p->level = level;
    b->version++;
    if (p->func == GB_FUNC_IN && b->edge_fn) b->edge_fn(b->edge_arg, pin, level);
}

const gb_pin_t *gb_pin(gb_board_t *b, int pin) { return pin_ok(pin) ? &b->pins[pin] : NULL; }

static void notify_pin(gb_board_t *b, int pin, int level)
{
    for (int i = 0; i < b->nparts; i++) {
        gb_part_t *p = b->parts[i];
        if (!p->ops->pin_change || p->fault == GB_FAULT_UNPLUGGED) continue;
        for (int k = 0; k < p->npins; k++)
            if (p->pins[k] == pin) p->ops->pin_change(p, k, level);
    }
}

static void notify_pwm(gb_board_t *b, int pin)
{
    for (int i = 0; i < b->nparts; i++) {
        gb_part_t *p = b->parts[i];
        if (!p->ops->pwm_change || p->fault == GB_FAULT_UNPLUGGED) continue;
        for (int k = 0; k < p->npins; k++)
            if (p->pins[k] == pin) p->ops->pwm_change(p, k);
    }
}

static int app_out_level(const gb_pin_t *p)
{
    if (p->func == GB_FUNC_OUT) return p->out;
    return 0;
}

int gb_app_set_func(gb_board_t *b, int pin, int func)
{
    if (!pin_ok(pin)) return -1;
    gb_pin_t *p = &b->pins[pin];
    int before = app_out_level(p);
    int old = p->func;
    p->func = func;
    b->version++;
    pin_update(b, pin);
    int after = app_out_level(p);
    if (after != before) notify_pin(b, pin, after);
    return old;
}

int gb_app_get_func(gb_board_t *b, int pin) { return pin_ok(pin) ? b->pins[pin].func : -1; }

int gb_app_write(gb_board_t *b, int pin, int level)
{
    if (!pin_ok(pin)) return -1;
    gb_pin_t *p = &b->pins[pin];
    level = level ? 1 : 0;
    p->writes++;
    int before = app_out_level(p);
    p->out = level;
    pin_update(b, pin);
    int after = app_out_level(p);
    if (after != before) notify_pin(b, pin, after);
    return 0;
}

int gb_app_read(gb_board_t *b, int pin)
{
    if (!pin_ok(pin)) return -1;
    return effective_level(&b->pins[pin]);
}

int gb_app_set_pud(gb_board_t *b, int pin, int pud)
{
    if (!pin_ok(pin)) return -1;
    b->pins[pin].pud = pud;
    b->version++;
    pin_update(b, pin);
    return 0;
}

int gb_app_pwm_setup(gb_board_t *b, int pin, unsigned freq, unsigned range)
{
    if (!pin_ok(pin)) return -1;
    gb_pin_t *p = &b->pins[pin];
    p->func = GB_FUNC_PWM;
    p->pwm_freq = freq;
    p->pwm_range = range ? range : 1024;
    p->pwm_duty = 0;
    b->version++;
    notify_pwm(b, pin);
    return 0;
}

int gb_app_pwm_duty(gb_board_t *b, int pin, unsigned duty)
{
    if (!pin_ok(pin)) return -1;
    gb_pin_t *p = &b->pins[pin];
    if (duty > p->pwm_range) duty = p->pwm_range;
    p->pwm_duty = duty;
    b->version++;
    notify_pwm(b, pin);
    return 0;
}

/* ------------------------------------------------------------------- buses */

static void log_bytes(char *dst, size_t n, const uint8_t *d, size_t len)
{
    size_t o = 0;
    dst[0] = 0;
    for (size_t i = 0; i < len && o + 4 < n; i++)
        o += (size_t)snprintf(dst + o, n - o, "%s%02X", i ? " " : "", d[i]);
    if (len && o + 4 >= n && n > 4) snprintf(dst + n - 4, 4, "...");
}

/* ------------------------------------------------------- fault injection */

static const char *const fault_names[GB_FAULT_COUNT] = {"none", "unplugged", "nack", "bitflip", "stuck", "glitch"};

const char *gb_fault_name(int fault)
{
    return fault >= 0 && fault < GB_FAULT_COUNT ? fault_names[fault] : "?";
}

int gb_fault_parse(const char *name)
{
    if (!name || !*name) return -1;
    char *end;
    long n = strtol(name, &end, 10);
    if (!*end) return n >= 0 && n < GB_FAULT_COUNT ? (int)n : -1;
    if (!strcmp(name, "unplug")) return GB_FAULT_UNPLUGGED;
    for (int i = 0; i < GB_FAULT_COUNT; i++)
        if (!strcmp(name, fault_names[i])) return i;
    return -1;
}

/* xorshift64*: small, fast, and the same sequence on every platform. */
static uint64_t rng_next(gb_board_t *b)
{
    b->rng ^= b->rng >> 12;
    b->rng ^= b->rng << 25;
    b->rng ^= b->rng >> 27;
    return b->rng * 0x2545F4914F6CDD1DULL;
}

static double rng_unit(gb_board_t *b) { return (double)(rng_next(b) >> 11) * (1.0 / 9007199254740992.0); }

static int fault_hits(gb_part_t *p) { return rng_unit(p->board) < p->fx.rate; }

/* Flip one random bit of a response. Returns the byte index, for the log. */
static size_t flip_bit(gb_part_t *p, uint8_t *d, size_t len, int *bit)
{
    uint64_t r = rng_next(p->board);
    size_t i = (size_t)(r % len);
    *bit = (int)((r >> 32) % 8);
    d[i] ^= (uint8_t)(1u << *bit);
    p->fx.injected++;
    return i;
}

/* stuck: the first response to each request after the fault is set is kept and repeated. */
static int frozen_get(gb_part_t *p, const uint8_t *key, size_t klen, uint8_t *rx, size_t rxlen)
{
    gb_fault_t *f = &p->fx;
    if (klen > GB_FAULT_TX) klen = GB_FAULT_TX;
    for (int i = 0; i < f->nfrozen; i++) {
        if (f->frozen[i].txlen != klen || f->frozen[i].rxlen != rxlen || memcmp(f->frozen[i].tx, key, klen)) continue;
        memcpy(rx, f->frozen[i].rx, rxlen);
        f->injected++;
        return 1;
    }
    return 0;
}

static void frozen_put(gb_part_t *p, const uint8_t *key, size_t klen, const uint8_t *rx, size_t rxlen)
{
    gb_fault_t *f = &p->fx;
    if (rxlen > GB_FAULT_RX || f->nfrozen >= GB_FAULT_FROZEN) return;
    if (klen > GB_FAULT_TX) klen = GB_FAULT_TX;
    memcpy(f->frozen[f->nfrozen].tx, key, klen);
    f->frozen[f->nfrozen].txlen = (uint8_t)klen;
    memcpy(f->frozen[f->nfrozen].rx, rx, rxlen);
    f->frozen[f->nfrozen].rxlen = (uint8_t)rxlen;
    f->nfrozen++;
}

/* glitch: the gap between spurious pulses shrinks as the rate grows (rate 1: about 50 ms). */
static uint64_t glitch_gap_ns(gb_part_t *p)
{
    double rate = p->fx.rate > 0.01 ? p->fx.rate : 0.01;
    return (uint64_t)((0.5 + rng_unit(p->board)) * (50e6 / rate));
}

static void glitch_on(gb_part_t *p)
{
    gb_board_t *b = p->board;
    int any = 0;
    for (int k = 0; k < p->npins; k++) {
        gb_pin_t *pin = &b->pins[p->pins[k]];
        p->fx.saved_ext[k] = GB_NOT_GLITCHED;
        if (pin->func != GB_FUNC_IN) continue;   /* noise only matters where the program listens */
        p->fx.saved_ext[k] = pin->ext;
        pin->ext = !effective_level(pin);
        pin_update(b, p->pins[k]);
        any = 1;
    }
    p->fx.glitching = 1;
    if (any) p->fx.injected++;
    /* 1 to 10 ms: long enough for a polling program to see it now and then. */
    gb_timer_start(p, GB_FAULT_TIMER_OFF, (uint64_t)(1e6 + rng_unit(b) * 9e6));
}

static void glitch_off(gb_part_t *p)
{
    gb_board_t *b = p->board;
    if (!p->fx.glitching) return;
    p->fx.glitching = 0;
    for (int k = 0; k < p->npins; k++) {
        if (p->fx.saved_ext[k] == GB_NOT_GLITCHED) continue;
        b->pins[p->pins[k]].ext = p->fx.saved_ext[k];
        pin_update(b, p->pins[k]);
    }
}

static void fault_timer(gb_part_t *p, int id)
{
    if (p->fault != GB_FAULT_GLITCH) return;
    if (id == GB_FAULT_TIMER_ON) {
        glitch_on(p);
    } else {
        glitch_off(p);
        gb_timer_start(p, GB_FAULT_TIMER_ON, glitch_gap_ns(p));
    }
}

static int set_fault(gb_part_t *p, int f)
{
    gb_board_t *b = p->board;
    if (f < 0 || f >= GB_FAULT_COUNT) return -1;
    int old = p->fault;
    if (old == f) return 0;
    if (old == GB_FAULT_GLITCH) {
        glitch_off(p);
        gb_timer_cancel(p, GB_FAULT_TIMER_ON);
        gb_timer_cancel(p, GB_FAULT_TIMER_OFF);
    }
    p->fault = f;
    p->fx.nfrozen = 0;
    b->version++;
    if (f == GB_FAULT_UNPLUGGED) {
        for (int k = 0; k < p->npins; k++) gb_part_drive(p, k, GB_FLOAT);
        gb_log(b, "%s: unplugged", p->name);
    } else if (f == GB_FAULT_NONE) {
        gb_log(b, "%s: %s", p->name, old == GB_FAULT_UNPLUGGED ? "plugged back in" : "fault cleared");
    } else if (f == GB_FAULT_STUCK) {
        gb_log(b, "%s: fault injected: stuck (readings freeze from now on)", p->name);
    } else {
        gb_log(b, "%s: fault injected: %s (rate %.2f)", p->name, gb_fault_name(f), p->fx.rate);
    }
    if (old == GB_FAULT_UNPLUGGED && p->ops->set) p->ops->set(p, "replug", 1);
    if (f == GB_FAULT_GLITCH) gb_timer_start(p, GB_FAULT_TIMER_ON, glitch_gap_ns(p));
    return 0;
}

/* ------------------------------------------------------------------- buses */

static gb_part_t *i2c_part(gb_board_t *b, int bus, int addr)
{
    for (int i = 0; i < b->nparts; i++)
        if (b->parts[i]->i2c_bus == bus && b->parts[i]->i2c_addr == addr) return b->parts[i];
    return NULL;
}

int gb_app_i2c(gb_board_t *b, int bus, int addr, const uint8_t *tx, size_t txlen,
               uint8_t *rx, size_t rxlen)
{
    char hex[72];
    if (addr == 0 && txlen && !rxlen) {
        /* The general call address: every part on the bus that understands
         * the message acts on it (the PCA9685's software reset, for example). */
        int acked = 0;
        log_bytes(hex, sizeof hex, tx, txlen);
        gb_log(b, "i2c%d 0x00 general call: write [%s]", bus, hex);
        for (int i = 0; i < b->nparts; i++) {
            gb_part_t *q = b->parts[i];
            if (q->i2c_bus == bus && q->fault != GB_FAULT_UNPLUGGED && q->ops->general_call &&
                !q->ops->general_call(q, tx, txlen))
                acked = 1;
        }
        if (!acked) gb_log(b, "i2c%d 0x00 general call: no device answered (NACK)", bus);
        return acked ? 0 : -1;
    }
    gb_part_t *p = i2c_part(b, bus, addr);
    if (!p || p->fault == GB_FAULT_UNPLUGGED) {
        gb_log(b, "i2c%d 0x%02X: no answer (NACK)%s", bus, addr,
               p ? " - part is unplugged" : " - nothing wired at this address");
        return -1;
    }
    if (p->fault == GB_FAULT_NACK && fault_hits(p)) {
        p->fx.injected++;
        gb_log(b, "i2c%d 0x%02X %s: no answer (NACK) - injected fault: loose wire", bus, addr, p->name);
        return -1;
    }
    if (txlen) {
        log_bytes(hex, sizeof hex, tx, txlen);
        if (!p->ops->i2c_write || p->ops->i2c_write(p, tx, txlen)) {
            gb_log(b, "i2c%d 0x%02X %s: write [%s] refused (NACK)", bus, addr, p->name, hex);
            return -1;
        }
        gb_log(b, "i2c%d 0x%02X %s: write [%s]", bus, addr, p->name, hex);
        if (!rxlen) {
            /* A later plain read answers this request (a register pointer, a command). */
            size_t n = txlen < GB_FAULT_TX ? txlen : GB_FAULT_TX;
            memcpy(p->fx.last_tx, tx, n);
            p->fx.last_tx_len = (uint8_t)n;
        }
    }
    if (rxlen) {
        const uint8_t *key = txlen ? tx : p->fx.last_tx;
        size_t klen = txlen ? txlen : p->fx.last_tx_len;
        const char *why = "";
        memset(rx, 0xFF, rxlen);
        if (p->fault == GB_FAULT_STUCK && frozen_get(p, key, klen, rx, rxlen)) {
            why = " - injected fault: stuck, repeating a frozen value";
        } else {
            if (!p->ops->i2c_read || p->ops->i2c_read(p, rx, rxlen)) {
                gb_log(b, "i2c%d 0x%02X %s: read %zu refused (NACK)", bus, addr, p->name, rxlen);
                return -1;
            }
            if (p->fault == GB_FAULT_STUCK) frozen_put(p, key, klen, rx, rxlen);
        }
        char flipped[64] = "";
        if (p->fault == GB_FAULT_BITFLIP && fault_hits(p)) {
            int bit;
            size_t at = flip_bit(p, rx, rxlen, &bit);
            snprintf(flipped, sizeof flipped, " - injected fault: bit %d of byte %zu flipped", bit, at);
            why = flipped;
        }
        log_bytes(hex, sizeof hex, rx, rxlen);
        gb_log(b, "i2c%d 0x%02X %s: read  [%s]%s", bus, addr, p->name, hex, why);
    }
    return 0;
}

static gb_part_t *spi_part(gb_board_t *b, int bus, int dev)
{
    for (int i = 0; i < b->nparts; i++) {
        gb_part_t *c = b->parts[i];
        if (c->spi_bus == bus && c->spi_dev == dev) return c;
    }
    return NULL;
}

/* FNV-1a, to name in the log every byte of a transfer too long to show. */
static uint32_t fnv1a(uint32_t h, const uint8_t *p, size_t n)
{
    while (n--) {
        h ^= *p++;
        h *= 16777619u;
    }
    return h;
}

/* " at 1 MHz", " at 125 kHz", or "" if the rate is not known. */
static void fmt_hz(char *out, size_t n, uint32_t hz)
{
    if (!hz) out[0] = 0;
    else if (hz >= 1000000) snprintf(out, n, " at %.3g MHz", hz / 1e6);
    else snprintf(out, n, " at %.3g kHz", hz / 1e3);
}

static int spi_exchange(gb_board_t *b, int bus, int dev, uint8_t *buf, size_t len, uint32_t hz)
{
    char hex_tx[72], hex_rx[72], at[48], over[72] = "";
    gb_part_t *p = spi_part(b, bus, dev);
    fmt_hz(at, sizeof at, hz);
    if (len > 16) {                 /* the dumps below are cut short: say how long the transfer was */
        size_t n = strlen(at);
        snprintf(at + n, sizeof at - n, ", %zu bytes", len);
    }
    if (p && hz && p->ops->spi_max_hz && hz > p->ops->spi_max_hz) {
        char rated[24];
        fmt_hz(rated, sizeof rated, p->ops->spi_max_hz);
        snprintf(over, sizeof over, " - faster than the part is rated for (%s)", rated + 4);
    }
    log_bytes(hex_tx, sizeof hex_tx, buf, len);
    uint32_t sum = fnv1a(2166136261u, buf, len);
    int loose = p && p->fault == GB_FAULT_NACK && fault_hits(p);
    if (!p || p->fault == GB_FAULT_UNPLUGGED || !p->ops->spi_xfer || loose) {
        /* A floating MISO line reads as all ones. The transfer itself succeeds:
         * SPI has no acknowledge, so the program cannot tell unless it checks. */
        memset(buf, 0xFF, len);
        if (loose) p->fx.injected++;
        gb_log(b, "spi%d.%d%s: tx [%s], nothing answered%s", bus, dev, at, hex_tx,
               loose ? " - injected fault: loose wire" : "");
        return 0;
    }
    uint8_t key[GB_FAULT_TX];
    size_t klen = len < GB_FAULT_TX ? len : GB_FAULT_TX;
    memcpy(key, buf, klen);
    const char *why = "";
    char flipped[64] = "";
    int rc = 0;
    if (p->fault == GB_FAULT_STUCK && frozen_get(p, key, klen, buf, len)) {
        why = " - injected fault: stuck, repeating a frozen value";
    } else {
        rc = p->ops->spi_xfer(p, buf, len);
        if (p->fault == GB_FAULT_STUCK) frozen_put(p, key, klen, buf, len);
    }
    if (p->fault == GB_FAULT_BITFLIP && len && fault_hits(p)) {
        int bit;
        size_t at_byte = flip_bit(p, buf, len, &bit);
        snprintf(flipped, sizeof flipped, " - injected fault: bit %d of byte %zu flipped", bit, at_byte);
        why = flipped;
    }
    log_bytes(hex_rx, sizeof hex_rx, buf, len);
    char sums[24] = "";
    if (len > 16)                   /* every byte sent and received, as one number */
        snprintf(sums, sizeof sums, ", sum %08x", (unsigned)fnv1a(sum, buf, len));
    gb_log(b, "spi%d.%d %s%s%s: tx [%s] rx [%s]%s%s", bus, dev, p->name, at, sums, hex_tx, hex_rx, why, over);
    return rc;
}

int gb_app_spi(gb_board_t *b, int bus, int dev, uint8_t *buf, size_t len)
{
    return spi_exchange(b, bus, dev, buf, len, 0);
}

int gb_app_spi_piece(gb_board_t *b, int bus, int dev, uint8_t *buf, size_t len, int more, uint32_t sclk_hz)
{
    spi_open_t *o = bus >= 0 && bus < GB_SPI_BUSES ? &b->spi_open[bus] : NULL;
    if (!o || (!more && !o->len)) {                     /* the whole transfer in one piece */
        if (!o && more) { memset(buf, 0xFF, len); return 0; }
        return len ? spi_exchange(b, bus, dev, buf, len, sclk_hz) : 0;
    }
    if (o->len && o->dev != dev) o->len = 0;            /* chip select moved without rising: drop the old transfer */
    if (!o->tx && !(o->tx = malloc(GB_SPI_MAX_XFER))) return -1;
    if (len > GB_SPI_MAX_XFER) len = GB_SPI_MAX_XFER;
    if (o->len + len > GB_SPI_MAX_XFER) {               /* longer than a part is given: hand over what came so far */
        spi_exchange(b, bus, o->dev, o->tx, o->len, sclk_hz);
        o->len = 0;
    }
    size_t at = o->len;
    memcpy(o->tx + at, buf, len);
    o->len += len;
    o->dev = dev;
    if (more) {
        /* Chip select stays down. These bytes get what the part sends while
         * it receives them; the part acts on the transfer when it ends. */
        gb_part_t *p = spi_part(b, bus, dev);
        if (!p || p->fault == GB_FAULT_UNPLUGGED || !p->ops->spi_xfer) {
            memset(buf, 0xFF, len);                     /* floating MISO */
        } else if (p->ops->spi_pure) {
            uint8_t *t = malloc(o->len);                /* the reply so far depends only on the bytes so far */
            if (!t) return -1;
            memcpy(t, o->tx, o->len);
            p->ops->spi_xfer(p, t, o->len);
            memcpy(buf, t + at, len);
            free(t);
        } else {
            memset(buf, 0, len);                        /* a part that only listens: nothing on MISO */
        }
        return 0;
    }
    /* Chip select rises: the part gets the whole transfer, once. */
    size_t n = o->len;
    o->len = 0;
    int rc = spi_exchange(b, bus, dev, o->tx, n, sclk_hz);
    memcpy(buf, o->tx + at, len);
    return rc;
}

/* ------------------------------------------------------------------- parts */

int gb_part_pin_out(gb_part_t *p, int idx)
{
    if (idx < 0 || idx >= p->npins) return 0;
    return app_out_level(&p->board->pins[p->pins[idx]]);
}

void gb_part_drive(gb_part_t *p, int idx, int level)
{
    if (idx < 0 || idx >= p->npins) return;
    gb_board_t *b = p->board;
    int pin = p->pins[idx];
    /* During an injected glitch the pin shows noise; the part's own level
     * takes effect when the glitch ends. */
    if (p->fx.glitching && p->fx.saved_ext[idx] != GB_NOT_GLITCHED) {
        p->fx.saved_ext[idx] = level;
        return;
    }
    /* Several parts may share a pin. The last driver wins. */
    b->pins[pin].ext = level;
    pin_update(b, pin);
}

const char *gb_cfg(gb_part_t *p, const char *key, const char *def)
{
    for (int i = 0; i < p->nkv; i++)
        if (!strcmp(p->keys[i], key)) return p->vals[i];
    return def;
}

long gb_cfg_int(gb_part_t *p, const char *key, long def)
{
    const char *v = gb_cfg(p, key, NULL);
    return v ? strtol(v, NULL, 0) : def;
}

double gb_cfg_num(gb_part_t *p, const char *key, double def)
{
    const char *v = gb_cfg(p, key, NULL);
    return v ? strtod(v, NULL) : def;
}

int gb_part_add_pin_num(gb_part_t *p, int pin)
{
    if (!pin_ok(pin) || p->npins >= GB_MAX_PART_PINS) return -1;
    p->pins[p->npins] = pin;
    return p->npins++;
}

int gb_part_add_pin(gb_part_t *p, const char *key)
{
    const char *v = gb_cfg(p, key, NULL);
    if (!v) return -1;
    return gb_part_add_pin_num(p, (int)strtol(v, NULL, 0));
}

int gb_num_parts(gb_board_t *b) { return b->nparts; }
gb_part_t *gb_part_at(gb_board_t *b, int i) { return i >= 0 && i < b->nparts ? b->parts[i] : NULL; }

gb_part_t *gb_part_find(gb_board_t *b, const char *name)
{
    for (int i = 0; i < b->nparts; i++)
        if (!strcmp(b->parts[i]->name, name)) return b->parts[i];
    return NULL;
}

int gb_part_set(gb_board_t *b, const char *name, const char *key, double value)
{
    gb_part_t *p = gb_part_find(b, name);
    if (!p) return -1;
    if (!strcmp(key, "fault")) return set_fault(p, (int)value);
    if (!strcmp(key, "fault_rate")) {
        if (!(value >= 0 && value <= 1)) return -1;
        p->fx.rate = value;
        b->version++;
        return 0;
    }
    if (!strcmp(key, "fault_seed")) {
        b->rng = value > 0 ? (uint64_t)value : GB_RNG_SEED;
        return 0;
    }
    if (p->fault == GB_FAULT_UNPLUGGED || !p->ops->set) return -1;
    int rc = p->ops->set(p, key, value);
    b->version++;
    return rc;
}

/* ------------------------------------------------------------------ timers */

void gb_set_time(gb_board_t *b, uint64_t now_ns) { if (now_ns > b->now_ns) b->now_ns = now_ns; }
uint64_t gb_now(gb_board_t *b) { return b->now_ns; }

void gb_timer_cancel(gb_part_t *p, int id)
{
    gb_board_t *b = p->board;
    for (int i = 0; i < GB_MAX_TIMERS; i++)
        if (b->timers[i].used && b->timers[i].part == p && b->timers[i].id == id)
            b->timers[i].used = 0;
}

void gb_timer_start(gb_part_t *p, int id, uint64_t delay_ns)
{
    gb_board_t *b = p->board;
    gb_timer_cancel(p, id);
    for (int i = 0; i < GB_MAX_TIMERS; i++) {
        if (b->timers[i].used) continue;
        b->timers[i].used = 1;
        b->timers[i].part = p;
        b->timers[i].id = id;
        b->timers[i].at_ns = b->now_ns + delay_ns;
        return;
    }
    gb_log(b, "%s: out of timers", p->name);
}

uint64_t gb_next_deadline(gb_board_t *b)
{
    uint64_t best = 0;
    for (int i = 0; i < GB_MAX_TIMERS; i++)
        if (b->timers[i].used && (!best || b->timers[i].at_ns < best)) best = b->timers[i].at_ns;
    return best;
}

uint64_t gb_run_timers(gb_board_t *b, uint64_t now_ns)
{
    for (;;) {
        /* Fire in deadline order so a part sees its own events in sequence. */
        int best = -1;
        for (int i = 0; i < GB_MAX_TIMERS; i++)
            if (b->timers[i].used && b->timers[i].at_ns <= now_ns &&
                (best < 0 || b->timers[i].at_ns < b->timers[best].at_ns))
                best = i;
        if (best < 0) break;
        gb_timer_t t = b->timers[best];
        b->timers[best].used = 0;
        gb_set_time(b, t.at_ns);
        if (t.id >= GB_FAULT_TIMER_ON) fault_timer(t.part, t.id);
        else if (t.part->ops->timer && t.part->fault != GB_FAULT_UNPLUGGED) t.part->ops->timer(t.part, t.id);
    }
    gb_set_time(b, now_ns);
    return gb_next_deadline(b);
}

/* ------------------------------------------------------------- board files */

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static int add_part(gb_board_t *b, char *line, int lineno, char *err, size_t errlen)
{
    char *save = NULL;
    char *type = strtok_r(line, " \t", &save);
    if (!type) return 0;
    if (!strcmp(type, "title")) {
        char *rest = save ? trim(save) : "";
        snprintf(b->title, sizeof b->title, "%s", rest);
        return 0;
    }
    const gb_part_ops_t *ops = gb_find_ops(type);
    if (!ops) {
        snprintf(err, errlen, "line %d: unknown part type '%s'", lineno, type);
        return -1;
    }
    if (b->nparts >= GB_MAX_PARTS) {
        snprintf(err, errlen, "line %d: too many parts", lineno);
        return -1;
    }
    gb_part_t *p = calloc(1, sizeof *p);
    if (!p) return -1;
    p->ops = ops;
    p->board = b;
    p->i2c_bus = p->i2c_addr = p->spi_bus = p->spi_dev = -1;
    snprintf(p->name, sizeof p->name, "%s%d", type, b->nparts);
    for (char *tok; (tok = strtok_r(NULL, " \t", &save));) {
        char *eq = strchr(tok, '=');
        if (!eq || p->nkv >= GB_MAX_KV) {
            snprintf(err, errlen, "line %d: expected key=value, got '%s'", lineno, tok);
            free(p);
            return -1;
        }
        *eq = 0;
        snprintf(p->keys[p->nkv], sizeof p->keys[0], "%s", tok);
        snprintf(p->vals[p->nkv], sizeof p->vals[0], "%s", eq + 1);
        p->nkv++;
    }
    const char *v;
    if ((v = gb_cfg(p, "name", NULL))) snprintf(p->name, sizeof p->name, "%s", v);
    if (gb_part_find(b, p->name)) {
        snprintf(err, errlen, "line %d: duplicate part name '%s'", lineno, p->name);
        free(p);
        return -1;
    }
    if ((v = gb_cfg(p, "addr", NULL))) {
        p->i2c_addr = (int)strtol(v, NULL, 0);
        p->i2c_bus = (int)gb_cfg_int(p, "bus", 1);
    }
    if ((v = gb_cfg(p, "spi", NULL))) {
        /* spi=<bus>.<device> */
        if (sscanf(v, "%d.%d", &p->spi_bus, &p->spi_dev) != 2) {
            snprintf(err, errlen, "line %d: spi wants <bus>.<device>, got '%s'", lineno, v);
            free(p);
            return -1;
        }
    }
    b->parts[b->nparts++] = p;
    if (ops->init && ops->init(p)) {
        b->nparts--;
        snprintf(err, errlen, "line %d: part '%s' rejected its configuration", lineno, p->name);
        free(p->state);
        free(p);
        return -1;
    }
    /* A board file may start a part faulty: fault=bitflip fault_rate=0.5 */
    p->fx.rate = gb_cfg_num(p, "fault_rate", 0.3);
    if (!(p->fx.rate >= 0 && p->fx.rate <= 1)) {
        snprintf(err, errlen, "line %d: fault_rate must be between 0 and 1", lineno);
        return -1;
    }
    if ((v = gb_cfg(p, "fault", NULL))) {
        int f = gb_fault_parse(v);
        if (f < 0) {
            snprintf(err, errlen, "line %d: unknown fault '%s' (none, unplugged, nack, bitflip, stuck, glitch)", lineno, v);
            return -1;
        }
        set_fault(p, f);
    }
    return 0;
}

int gb_board_load_text(gb_board_t *b, const char *text, char *err, size_t errlen)
{
    char *copy = strdup(text);
    if (!copy) return -1;
    int lineno = 0, rc = 0;
    char *save = NULL;
    for (char *line = strtok_r(copy, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        lineno++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        line = trim(line);
        if (!*line) continue;
        if (add_part(b, line, lineno, err, errlen)) { rc = -1; break; }
    }
    free(copy);
    b->version++;
    return rc;
}

int gb_board_load(gb_board_t *b, const char *path, char *err, size_t errlen)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, errlen, "cannot open %s", path);
        return -1;
    }
    char *text = NULL;
    size_t len = 0, cap = 0;
    char chunk[1024];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) {
        if (len + n + 1 > cap) {
            cap = (cap ? cap * 2 : 4096) + n;
            char *t = realloc(text, cap);
            if (!t) { free(text); fclose(f); return -1; }
            text = t;
        }
        memcpy(text + len, chunk, n);
        len += n;
    }
    fclose(f);
    if (!text) return 0;
    text[len] = 0;
    int rc = gb_board_load_text(b, text, err, errlen);
    free(text);
    return rc;
}

/* -------------------------------------------------------------------- JSON */

void gb_part_json(gb_part_t *p, gb_buf_t *out)
{
    gb_buf_printf(out, "{\"name\":");
    gb_buf_json_str(out, p->name);
    gb_buf_printf(out, ",\"type\":");
    gb_buf_json_str(out, p->ops->type);
    gb_buf_printf(out, ",\"label\":");
    gb_buf_json_str(out, gb_cfg(p, "label", p->name));
    gb_buf_printf(out, ",\"fault\":%d,\"fault_name\":\"%s\",\"fault_rate\":%.3f,\"injected\":%llu,\"pins\":[",
                  p->fault, gb_fault_name(p->fault), p->fx.rate, (unsigned long long)p->fx.injected);
    for (int k = 0; k < p->npins; k++) gb_buf_printf(out, "%s%d", k ? "," : "", p->pins[k]);
    gb_buf_printf(out, "]");
    if (p->i2c_addr >= 0) gb_buf_printf(out, ",\"i2c\":{\"bus\":%d,\"addr\":%d}", p->i2c_bus, p->i2c_addr);
    if (p->spi_bus >= 0) gb_buf_printf(out, ",\"spi\":{\"bus\":%d,\"dev\":%d}", p->spi_bus, p->spi_dev);
    gb_buf_printf(out, ",\"s\":{");
    if (p->ops->json) p->ops->json(p, out);
    gb_buf_printf(out, "}}");
}

void gb_board_json(gb_board_t *b, gb_buf_t *out)
{
    gb_buf_printf(out, "{\"version\":%llu,\"time\":%.6f,\"title\":", (unsigned long long)b->version,
                  (double)b->now_ns / 1e9);
    gb_buf_json_str(out, b->title);
    gb_buf_printf(out, ",\"log_seq\":%llu,\"pins\":[", (unsigned long long)b->log_seq);
    for (int i = 0; i < GB_NUM_PINS; i++) {
        gb_pin_t *p = &b->pins[i];
        gb_buf_printf(out, "%s{\"f\":%d,\"l\":%d,\"pud\":%d,\"duty\":%.4f,\"freq\":%u,\"w\":%llu}", i ? "," : "",
                      p->func, effective_level(p),
                      p->pud, p->pwm_range ? (double)p->pwm_duty / p->pwm_range : 0.0, p->pwm_freq,
                      (unsigned long long)p->writes);
    }
    gb_buf_printf(out, "],\"parts\":[");
    for (int i = 0; i < b->nparts; i++) {
        if (i) gb_buf_printf(out, ",");
        gb_part_json(b->parts[i], out);
    }
    gb_buf_printf(out, "]}");
}
