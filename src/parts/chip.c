/*
 * Declarative I2C chip: describe a register-mapped I2C device in a text file
 * instead of writing C. This is how anyone adds a part GhostBoard does not
 * ship with. See chips/mcp9808.chip.
 *
 * Board line:   chip name=temp addr=0x18 def=mcp9808
 * Chip file:    <chip dir>/<def>.chip
 *
 *   chip MCP9808 temperature sensor     # title, shown in the bench
 *   unit 2                              # bytes per register address (default 1)
 *   endian be                           # be (default) or le
 *   autoinc no                          # does the register pointer advance on read?
 *   key temp -40 125 25 C               # an input: name min max default unit
 *   reg ambient 0x05 2 ro 0 from=temp mul=16 mask=0x1FFF
 *   reg id      0x06 2 ro 0x0054
 *
 * reg <name> <addr> <bytes> <ro|rw|wo> <reset> [from=<key> mul=<f> add=<f> shift=<n> mask=<hex>]
 *   with from=, the register always holds round(key*mul + add) << shift, as
 *   two's complement, masked. Without it the register holds plain data.
 *
 * Bus behaviour: the first byte of a write selects the register. Further
 * bytes are written from there. A read returns bytes from the selected
 * register. Reads and writes outside any declared register are ignored (read
 * as 0). This matches the common SMBus register-device pattern; devices with
 * command streams (such as the SHT3x or the LCD backpack) need a C model.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_REGS 64
#define MAX_KEYS 8
#define MEM_SIZE 1024

enum { A_RO = 1, A_RW = 2, A_WO = 3 };

typedef struct {
    char     name[20];
    int      off, bytes, access;
    int      key;               /* index into keys, or -1 */
    double   mul, add;
    int      shift;
    uint64_t mask;
} reg_t;

typedef struct {
    char   name[20], unit[8];
    double min, max, val;
} key_t_;

typedef struct {
    char    title[40];
    int     unit_bytes, big_endian, autoinc;
    reg_t   reg[MAX_REGS];
    int     nreg;
    key_t_  key[MAX_KEYS];
    int     nkey;
    uint8_t mem[MEM_SIZE];
    int     ptr;                /* register address selected by the last write */
} chip_t;

static char g_dir[64] = "chips";

void gb_set_chip_dir(const char *dir) { snprintf(g_dir, sizeof g_dir, "%s", dir); }

static void store(chip_t *c, const reg_t *r, uint64_t v)
{
    for (int i = 0; i < r->bytes; i++) {
        int shift = 8 * (c->big_endian ? r->bytes - 1 - i : i);
        if (r->off + i < MEM_SIZE) c->mem[r->off + i] = (uint8_t)(v >> shift);
    }
}

static void recompute(chip_t *c, const reg_t *r)
{
    if (r->key < 0) return;
    double x = c->key[r->key].val * r->mul + r->add;
    int64_t i = llround(x);
    if (r->shift > 0) i = (int64_t)((uint64_t)i << r->shift);
    store(c, r, (uint64_t)i & r->mask);
}

static const reg_t *reg_at(const chip_t *c, int off)
{
    for (int i = 0; i < c->nreg; i++)
        if (off >= c->reg[i].off && off < c->reg[i].off + c->reg[i].bytes) return &c->reg[i];
    return NULL;
}

static int parse_chip(chip_t *c, const char *path, char *err, size_t errlen) /* path is at most 95 characters */
{
    FILE *f = fopen(path, "r");
    if (!f) { snprintf(err, errlen, "cannot open %s", path); return -1; }
    c->unit_bytes = 1;
    c->big_endian = 1;
    char line[256];
    int ln = 0;
    while (fgets(line, sizeof line, f)) {
        ln++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char *save = NULL, *w = strtok_r(line, " \t\r\n", &save);
        if (!w) continue;
        if (!strcmp(w, "chip")) {
            char *rest = save ? save : "";
            while (isspace((unsigned char)*rest)) rest++;
            size_t n = strcspn(rest, "\r\n");
            snprintf(c->title, sizeof c->title, "%.*s", (int)n, rest);
        } else if (!strcmp(w, "unit")) {
            c->unit_bytes = atoi(strtok_r(NULL, " \t\r\n", &save) ?: "1");
            if (c->unit_bytes < 1 || c->unit_bytes > 4) { snprintf(err, errlen, "%s:%d: unit must be 1 to 4", path, ln); fclose(f); return -1; }
        } else if (!strcmp(w, "endian")) {
            const char *e = strtok_r(NULL, " \t\r\n", &save);
            c->big_endian = !(e && !strcmp(e, "le"));
        } else if (!strcmp(w, "autoinc")) {
            const char *e = strtok_r(NULL, " \t\r\n", &save);
            c->autoinc = e && !strcmp(e, "yes");
        } else if (!strcmp(w, "key")) {
            if (c->nkey >= MAX_KEYS) { snprintf(err, errlen, "%s:%d: too many keys", path, ln); fclose(f); return -1; }
            key_t_ *k = &c->key[c->nkey];
            const char *nm = strtok_r(NULL, " \t\r\n", &save), *a = strtok_r(NULL, " \t\r\n", &save),
                       *b = strtok_r(NULL, " \t\r\n", &save), *d = strtok_r(NULL, " \t\r\n", &save),
                       *u = strtok_r(NULL, " \t\r\n", &save);
            if (!nm || !a || !b || !d) { snprintf(err, errlen, "%s:%d: key wants: name min max default [unit]", path, ln); fclose(f); return -1; }
            snprintf(k->name, sizeof k->name, "%s", nm);
            k->min = strtod(a, NULL); k->max = strtod(b, NULL); k->val = strtod(d, NULL);
            snprintf(k->unit, sizeof k->unit, "%s", u ? u : "");
            c->nkey++;
        } else if (!strcmp(w, "reg")) {
            if (c->nreg >= MAX_REGS) { snprintf(err, errlen, "%s:%d: too many registers", path, ln); fclose(f); return -1; }
            reg_t *r = &c->reg[c->nreg];
            const char *nm = strtok_r(NULL, " \t\r\n", &save), *ad = strtok_r(NULL, " \t\r\n", &save),
                       *by = strtok_r(NULL, " \t\r\n", &save), *ac = strtok_r(NULL, " \t\r\n", &save),
                       *rs = strtok_r(NULL, " \t\r\n", &save);
            if (!nm || !ad || !by || !ac || !rs) { snprintf(err, errlen, "%s:%d: reg wants: name addr bytes ro|rw|wo reset", path, ln); fclose(f); return -1; }
            snprintf(r->name, sizeof r->name, "%s", nm);
            r->off = (int)strtol(ad, NULL, 0) * c->unit_bytes;
            r->bytes = atoi(by);
            r->access = !strcmp(ac, "ro") ? A_RO : !strcmp(ac, "wo") ? A_WO : A_RW;
            r->key = -1; r->mul = 1; r->add = 0; r->shift = 0;
            if (r->bytes < 1 || r->bytes > 4 || r->off + r->bytes > MEM_SIZE) { snprintf(err, errlen, "%s:%d: bad register size or address", path, ln); fclose(f); return -1; }
            r->mask = r->bytes == 4 ? 0xFFFFFFFFULL : (1ULL << (8 * r->bytes)) - 1;
            for (char *o; (o = strtok_r(NULL, " \t\r\n", &save));) {
                if (!strncmp(o, "from=", 5)) {
                    for (int i = 0; i < c->nkey; i++) if (!strcmp(c->key[i].name, o + 5)) r->key = i;
                    if (r->key < 0) { snprintf(err, errlen, "%s:%d: unknown key '%s' (declare it with 'key' first)", path, ln, o + 5); fclose(f); return -1; }
                } else if (!strncmp(o, "mul=", 4)) r->mul = strtod(o + 4, NULL);
                else if (!strncmp(o, "add=", 4)) r->add = strtod(o + 4, NULL);
                else if (!strncmp(o, "shift=", 6)) r->shift = atoi(o + 6);
                else if (!strncmp(o, "mask=", 5)) r->mask &= strtoull(o + 5, NULL, 0);   /* applied after the shift */
                else { snprintf(err, errlen, "%s:%d: unknown option '%s'", path, ln, o); fclose(f); return -1; }
            }
            store(c, r, strtoull(rs, NULL, 0) & r->mask);
            recompute(c, r);
            c->nreg++;
        } else {
            snprintf(err, errlen, "%s:%d: unknown directive '%s'", path, ln, w);
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    if (!c->nreg) { snprintf(err, errlen, "%s: no registers declared", path); return -1; }
    return 0;
}

static int chip_init(gb_part_t *p)
{
    const char *def = gb_cfg(p, "def", NULL);
    if (!def || strchr(def, '/') || strstr(def, "..")) return -1;
    chip_t *c = p->state = calloc(1, sizeof *c);
    if (!c) return -1;
    char path[96], err[160];
    if (snprintf(path, sizeof path, "%s/%s.chip", g_dir, def) >= (int)sizeof path) return -1;
    if (parse_chip(c, path, err, sizeof err)) { gb_log(p->board, "chip: %s", err); return -1; }
    return 0;
}

static int chip_write(gb_part_t *p, const uint8_t *d, size_t n)
{
    chip_t *c = p->state;
    if (n < 1) return -1;
    c->ptr = d[0];
    int off = c->ptr * c->unit_bytes;
    for (size_t i = 1; i < n; i++) {
        int o = off + (int)(i - 1);
        const reg_t *r = reg_at(c, off);
        if (r && !c->autoinc) o = r->off + (int)((i - 1) % (size_t)r->bytes);   /* stay inside the register */
        const reg_t *t = reg_at(c, o);
        if (!t || t->access == A_RO || o >= MEM_SIZE) continue;
        c->mem[o] = d[i];
    }
    gb_touch(p->board);
    return 0;
}

static int chip_read(gb_part_t *p, uint8_t *d, size_t n)
{
    chip_t *c = p->state;
    int off = c->ptr * c->unit_bytes;
    const reg_t *r = reg_at(c, off);
    for (size_t i = 0; i < n; i++) {
        int o = off + (int)i;
        if (r && !c->autoinc) o = r->off + (int)(i % (size_t)r->bytes);
        const reg_t *t = reg_at(c, o);
        d[i] = (t && t->access != A_WO && o < MEM_SIZE) ? c->mem[o] : 0;
    }
    return 0;
}

static int chip_set(gb_part_t *p, const char *key, double v)
{
    chip_t *c = p->state;
    if (!strcmp(key, "replug")) return 0;
    for (int k = 0; k < c->nkey; k++) {
        if (strcmp(c->key[k].name, key)) continue;
        c->key[k].val = v < c->key[k].min ? c->key[k].min : v > c->key[k].max ? c->key[k].max : v;
        for (int i = 0; i < c->nreg; i++) if (c->reg[i].key == k) recompute(c, &c->reg[i]);
        return 0;
    }
    return -1;
}

static void chip_json(gb_part_t *p, gb_buf_t *o)
{
    chip_t *c = p->state;
    gb_buf_printf(o, "\"title\":");
    gb_buf_json_str(o, c->title);
    gb_buf_printf(o, ",\"keys\":[");
    for (int k = 0; k < c->nkey; k++) {
        gb_buf_printf(o, "%s{\"name\":", k ? "," : "");
        gb_buf_json_str(o, c->key[k].name);
        gb_buf_printf(o, ",\"min\":%g,\"max\":%g,\"value\":%g,\"unit\":", c->key[k].min, c->key[k].max, c->key[k].val);
        gb_buf_json_str(o, c->key[k].unit);
        gb_buf_printf(o, "}");
    }
    gb_buf_printf(o, "],\"regs\":[");
    for (int i = 0; i < c->nreg; i++) {
        const reg_t *r = &c->reg[i];
        gb_buf_printf(o, "%s{\"name\":", i ? "," : "");
        gb_buf_json_str(o, r->name);
        gb_buf_printf(o, ",\"addr\":%d,\"access\":%d,\"hex\":\"", r->off / c->unit_bytes, r->access);
        for (int b = 0; b < r->bytes; b++) gb_buf_printf(o, "%02X", c->mem[r->off + b]);
        gb_buf_printf(o, "\"}");
    }
    gb_buf_printf(o, "]");
}

const gb_part_ops_t gb_part_chip = {
    .type = "chip", .summary = "Any register-mapped I2C chip, described by a .chip text file (def=<name>)",
    .init = chip_init, .i2c_write = chip_write, .i2c_read = chip_read, .set = chip_set, .json = chip_json,
};
