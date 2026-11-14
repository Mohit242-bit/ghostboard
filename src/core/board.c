/*
 * GhostBoard core: pins, parts, timers, transaction log.
 * Portable C, no QNX calls. The caller provides locking.
 *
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
};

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
    return b;
}

void gb_board_free(gb_board_t *b)
{
    if (!b) return;
    for (int i = 0; i < b->nparts; i++) {
        free(b->parts[i]->state);
        free(b->parts[i]);
    }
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

int gb_app_i2c(gb_board_t *b, int bus, int addr, const uint8_t *tx, size_t txlen,
               uint8_t *rx, size_t rxlen)
{
    char hex[72];
    gb_part_t *p = NULL;
    for (int i = 0; i < b->nparts; i++) {
        gb_part_t *c = b->parts[i];
        if (c->i2c_bus == bus && c->i2c_addr == addr) { p = c; break; }
    }
    if (!p || p->fault == GB_FAULT_UNPLUGGED) {
        gb_log(b, "i2c%d 0x%02X: no answer (NACK)%s", bus, addr,
               p ? " - part is unplugged" : " - nothing wired at this address");
        return -1;
    }
    if (txlen) {
        log_bytes(hex, sizeof hex, tx, txlen);
        if (!p->ops->i2c_write || p->ops->i2c_write(p, tx, txlen)) {
            gb_log(b, "i2c%d 0x%02X %s: write [%s] refused (NACK)", bus, addr, p->name, hex);
            return -1;
        }
        gb_log(b, "i2c%d 0x%02X %s: write [%s]", bus, addr, p->name, hex);
    }
    if (rxlen) {
        memset(rx, 0xFF, rxlen);
        if (!p->ops->i2c_read || p->ops->i2c_read(p, rx, rxlen)) {
            gb_log(b, "i2c%d 0x%02X %s: read %zu refused (NACK)", bus, addr, p->name, rxlen);
            return -1;
        }
        log_bytes(hex, sizeof hex, rx, rxlen);
        gb_log(b, "i2c%d 0x%02X %s: read  [%s]", bus, addr, p->name, hex);
    }
    return 0;
}

int gb_app_spi(gb_board_t *b, int bus, int dev, uint8_t *buf, size_t len)
{
    char hex_tx[72], hex_rx[72];
    gb_part_t *p = NULL;
    for (int i = 0; i < b->nparts; i++) {
        gb_part_t *c = b->parts[i];
        if (c->spi_bus == bus && c->spi_dev == dev) { p = c; break; }
    }
    log_bytes(hex_tx, sizeof hex_tx, buf, len);
    if (!p || p->fault == GB_FAULT_UNPLUGGED || !p->ops->spi_xfer) {
        /* A floating MISO line reads as all ones. The transfer itself succeeds. */
        memset(buf, 0xFF, len);
        gb_log(b, "spi%d.%d: tx [%s], nothing answered", bus, dev, hex_tx);
        return 0;
    }
    int rc = p->ops->spi_xfer(p, buf, len);
    log_bytes(hex_rx, sizeof hex_rx, buf, len);
    gb_log(b, "spi%d.%d %s: tx [%s] rx [%s]", bus, dev, p->name, hex_tx, hex_rx);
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
    if (!strcmp(key, "fault")) {
        p->fault = (int)value;
        if (p->fault == GB_FAULT_UNPLUGGED)
            for (int k = 0; k < p->npins; k++) gb_part_drive(p, k, GB_FLOAT);
        gb_log(b, "%s: %s", p->name, p->fault ? "unplugged" : "plugged back in");
        if (!p->fault && p->ops->set) p->ops->set(p, "replug", 1);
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
        if (t.part->ops->timer && t.part->fault != GB_FAULT_UNPLUGGED) t.part->ops->timer(t.part, t.id);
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
    gb_buf_printf(out, ",\"fault\":%d,\"pins\":[", p->fault);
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
