/*
 * GhostBoard core API.
 *
 * The core is portable C with no QNX calls. It holds the board (pins, parts,
 * timers, transaction log). The QNX daemon (src/ghostd) and the host unit
 * tests (tests/host) both drive it through this header.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef GB_H
#define GB_H

#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

#define GB_NUM_PINS      28
#define GB_MAX_PARTS     64
#define GB_SPI_BUSES     8       /* SPI buses that can carry a transfer in pieces (gb_app_spi_piece) */
#define GB_SPI_MAX_XFER  16384   /* the longest SPI transfer a part is given */
#define GB_MAX_KV        24
#define GB_MAX_PART_PINS 16
#define GB_LOG_SIZE      4096
#define GB_LOG_TEXT      160

/* Pin function, as the application configured it. */
enum { GB_FUNC_IN = 0, GB_FUNC_OUT = 1, GB_FUNC_PWM = 2 };
/* Pull resistor. Values match the rpi_gpio protocol. */
enum { GB_PUD_OFF = 0, GB_PUD_DOWN = 1, GB_PUD_UP = 2 };
/* External drive on a pin by a part. */
enum { GB_FLOAT = -1, GB_LOW = 0, GB_HIGH = 1 };

typedef struct gb_board gb_board_t;
typedef struct gb_part  gb_part_t;

/* Growable string buffer used for JSON output. */
typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} gb_buf_t;

void gb_buf_init(gb_buf_t *b);
void gb_buf_free(gb_buf_t *b);
void gb_buf_reset(gb_buf_t *b);
void gb_buf_printf(gb_buf_t *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void gb_buf_json_str(gb_buf_t *b, const char *s);

typedef struct {
    int      func;      /* GB_FUNC_* */
    int      out;       /* level the application wrote */
    int      pud;       /* GB_PUD_* */
    int      ext;       /* GB_FLOAT, GB_LOW or GB_HIGH: what parts drive */
    int      level;     /* last computed effective level */
    unsigned pwm_freq;
    unsigned pwm_range;
    unsigned pwm_duty;  /* 0..pwm_range */
    uint64_t writes;    /* number of application writes, for statistics */
} gb_pin_t;

/* A part model. Every callback is optional. All run with the board locked. */
typedef struct gb_part_ops {
    const char *type;
    const char *summary;
    /* Read configuration, set initial state. Return 0, or -1 with an error logged. */
    int  (*init)(gb_part_t *p);
    /* The application changed the output level of one of this part's pins. */
    void (*pin_change)(gb_part_t *p, int idx, int level);
    /* The application changed PWM settings of one of this part's pins. */
    void (*pwm_change)(gb_part_t *p, int idx);
    /* I2C. Return 0 on ACK, -1 on NACK. */
    int  (*i2c_write)(gb_part_t *p, const uint8_t *data, size_t len);
    int  (*i2c_read)(gb_part_t *p, uint8_t *data, size_t len);
    /* A write to the I2C general call address 0x00 on this part's bus. Return 0 to ACK. */
    int  (*general_call)(gb_part_t *p, const uint8_t *data, size_t len);
    /* SPI full-duplex exchange, in place. Return 0 on success. */
    int  (*spi_xfer)(gb_part_t *p, uint8_t *buf, size_t len);
    /* A value set from the bench, the CLI or a test. Return 0 if accepted. */
    int  (*set)(gb_part_t *p, const char *key, double value);
    /* Append this part's state as JSON members (no braces), e.g. "on":true */
    void (*json)(gb_part_t *p, gb_buf_t *out);
    /* A timer started with gb_timer_start() expired. */
    void (*timer)(gb_part_t *p, int id);
    /* SPI: what the part sends back depends only on the bytes it has been
     * sent so far, and spi_xfer changes nothing else, so the reply to the
     * first part of a transfer can be worked out before the rest arrives
     * (gb_app_spi_piece). Leave 0 for a part that acts on a transfer. */
    int      spi_pure;
    /* SPI: the fastest clock the part is rated for, in Hz (0: not given). */
    uint32_t spi_max_hz;
} gb_part_ops_t;

/* Fault-injection state the core keeps for every part (see gb_part_set "fault"). */
#define GB_FAULT_TX     16
#define GB_FAULT_RX     64
#define GB_FAULT_FROZEN 8
typedef struct {
    double   rate;              /* probability per transfer (nack, bitflip), or glitch density */
    uint64_t injected;          /* how many times a fault actually changed something */
    uint8_t  last_tx[GB_FAULT_TX];
    uint8_t  last_tx_len;       /* the part's most recent I2C write: the request a later read answers */
    int      nfrozen;           /* stuck: responses captured since the fault was set */
    struct {
        uint8_t tx[GB_FAULT_TX], txlen;
        uint8_t rx[GB_FAULT_RX], rxlen;
    } frozen[GB_FAULT_FROZEN];
    int      glitching;         /* glitch: a spurious pulse is on the pins now */
    int      saved_ext[GB_MAX_PART_PINS];
} gb_fault_t;

struct gb_part {
    const gb_part_ops_t *ops;
    gb_board_t *board;
    char  name[32];
    /* Configuration as written in the board file. */
    int   nkv;
    char  keys[GB_MAX_KV][16];
    char  vals[GB_MAX_KV][48];
    /* Pins this part is wired to. idx is the position in this array. */
    int   npins;
    int   pins[GB_MAX_PART_PINS];
    /* Bus attachment: -1 when not on that bus. */
    int   i2c_bus, i2c_addr;
    int   spi_bus, spi_dev;
    int   fault;        /* GB_FAULT_* */
    gb_fault_t fx;
    void *state;
};

typedef struct {
    uint64_t t_ns;
    char     text[GB_LOG_TEXT];
} gb_log_entry_t;

/* Called when the effective level of an input pin changes (edge). */
typedef void (*gb_edge_fn)(void *arg, int pin, int level);

/* ---- board lifecycle ---- */
gb_board_t *gb_board_new(void);
void gb_board_free(gb_board_t *b);
/* Load a board file. Returns 0, or -1 and fills err. */
int  gb_board_load(gb_board_t *b, const char *path, char *err, size_t errlen);
int  gb_board_load_text(gb_board_t *b, const char *text, char *err, size_t errlen);
void gb_board_set_edge_hook(gb_board_t *b, gb_edge_fn fn, void *arg);

/* ---- time: the platform feeds the clock, the core owns the timer queue ---- */
void     gb_set_time(gb_board_t *b, uint64_t now_ns);
uint64_t gb_now(gb_board_t *b);
/* Fire every timer due at or before now. Returns the next deadline, or 0. */
uint64_t gb_run_timers(gb_board_t *b, uint64_t now_ns);
uint64_t gb_next_deadline(gb_board_t *b);
void gb_timer_start(gb_part_t *p, int id, uint64_t delay_ns);
void gb_timer_cancel(gb_part_t *p, int id);

/* ---- application side (called by the drivers) ---- */
int  gb_app_set_func(gb_board_t *b, int pin, int func);
int  gb_app_get_func(gb_board_t *b, int pin);
int  gb_app_write(gb_board_t *b, int pin, int level);
int  gb_app_read(gb_board_t *b, int pin);
int  gb_app_set_pud(gb_board_t *b, int pin, int pud);
int  gb_app_pwm_setup(gb_board_t *b, int pin, unsigned freq, unsigned range);
int  gb_app_pwm_duty(gb_board_t *b, int pin, unsigned duty);
/* I2C transfer on a bus. tx then rx. Returns 0, or -1 for NACK / no device. */
int  gb_app_i2c(gb_board_t *b, int bus, int addr, const uint8_t *tx, size_t txlen,
                uint8_t *rx, size_t rxlen);
int  gb_app_spi(gb_board_t *b, int bus, int dev, uint8_t *buf, size_t len);
/* The same transfer in pieces, as a controller with a FIFO moves it. With
 * `more`, chip select stays asserted: buf gets the bytes the part shifts out
 * meanwhile. Without it, chip select rises after these bytes (len may be 0)
 * and the part gets the whole transfer, once. sclk_hz, if known, is logged
 * and checked against the part's rating. */
int  gb_app_spi_piece(gb_board_t *b, int bus, int dev, uint8_t *buf, size_t len, int more, uint32_t sclk_hz);

/* ---- part side ---- */
const gb_pin_t *gb_pin(gb_board_t *b, int pin);
/* Level the application drives on the part's idx-th pin (0 if it is an input). */
int  gb_part_pin_out(gb_part_t *p, int idx);
/* Drive (or release with GB_FLOAT) the part's idx-th pin. */
void gb_part_drive(gb_part_t *p, int idx, int level);
const char *gb_cfg(gb_part_t *p, const char *key, const char *def);
long   gb_cfg_int(gb_part_t *p, const char *key, long def);
double gb_cfg_num(gb_part_t *p, const char *key, double def);
/* Wire a configuration key holding a pin number. Returns idx, or -1 if absent. */
int  gb_part_add_pin(gb_part_t *p, const char *key);
int  gb_part_add_pin_num(gb_part_t *p, int pin);
/* Mark the board changed so the bench redraws. */
void gb_touch(gb_board_t *b);
void gb_log(gb_board_t *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* ---- inspection (bench, CLI, tests) ---- */
int  gb_num_parts(gb_board_t *b);
gb_part_t *gb_part_at(gb_board_t *b, int i);
gb_part_t *gb_part_find(gb_board_t *b, const char *name);
int  gb_part_set(gb_board_t *b, const char *name, const char *key, double value);
uint64_t gb_version(gb_board_t *b);
void gb_board_json(gb_board_t *b, gb_buf_t *out);
void gb_part_json(gb_part_t *p, gb_buf_t *out);
/* Log entries with sequence number > after. Returns the newest sequence. */
uint64_t gb_log_json(gb_board_t *b, uint64_t after, gb_buf_t *out);

/* Directory searched for <def>.chip files by the declarative chip part. */
void gb_set_chip_dir(const char *dir);

/* ---- part registry ---- */
const gb_part_ops_t *gb_find_ops(const char *type);
int  gb_num_ops(void);
const gb_part_ops_t *gb_ops_at(int i);

/* Faults any part can suffer, set through gb_part_set(name, "fault", n).
 * The core applies them, so every part model gets them for free:
 *   unplugged  the part is gone: I2C NACKs, SPI reads 0xFF, pins float
 *   nack       a loose wire: each I2C transfer NACKs with probability fault_rate
 *   bitflip    electrical noise: each read has one bit flipped with probability fault_rate
 *   stuck      a frozen sensor: reads keep returning what they returned when the fault was set
 *   glitch     a noisy input: short spurious pulses on the part's pins (fault_rate sets how often)
 * gb_part_set(name, "fault_rate", r) and (any part) "fault_seed" make campaigns repeatable. */
enum {
    GB_FAULT_NONE = 0, GB_FAULT_UNPLUGGED = 1, GB_FAULT_NACK = 2, GB_FAULT_BITFLIP = 3,
    GB_FAULT_STUCK = 4, GB_FAULT_GLITCH = 5, GB_FAULT_COUNT
};
const char *gb_fault_name(int fault);
int gb_fault_parse(const char *name);     /* name or number; -1 if unknown */

#endif
