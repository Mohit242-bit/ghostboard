/*
 * The BCM2711's I2C controller (Broadcom Serial Controller, BSC1), register
 * by register, so that QNX's own Raspberry Pi 4 I2C driver runs on
 * GhostBoard.
 *
 * QNX's driver is built from its source, unchanged (see bsc_shim.h). Its
 * register reads and writes, its mapping of the registers and its waits for
 * the interrupt come here; everything else it does runs as on a Pi: its
 * transfer state machine, its FIFO handling, its interrupt thread, its
 * timeouts and its error handling.
 *
 * What the model does, from the BSC chapter of the BCM2711 ARM Peripherals
 * datasheet:
 *   - registers C, S, DLEN, A, FIFO, DIV, DEL and CLKT; ST and CLEAR are
 *     one-shot; DONE, ERR and CLKT are cleared by writing 1;
 *   - one 16-byte FIFO; S reports TXW below 1/4 full while a write still
 *     needs data, RXR from 3/4 full while a read is under way;
 *   - the interrupt line is held while (INTD and DONE), (INTT and TXW) or
 *     (INTR and RXR);
 *   - bytes take 9 SCL periods each, plus the address byte, with
 *     SCL = 500 MHz / DIV; a write waits while its FIFO is empty and a read
 *     while its FIFO is full, as the controller holds the clock;
 *   - an address that nobody answers sets ERR and ends the transfer (DONE).
 * The bytes themselves go to and from ghostd, which holds the parts, the
 * same way i2c-ghost sends them: GhostBoard's parts and faults all work.
 *
 * Two faults belong to this level, set by writing a line to the file named
 * by GB_BSC_FAULT (default /data/ghostboard/bsc.fault, or `ghost bsc ...`):
 *   preempt <us>  the thread that enables the controller's interrupt loses
 *                 the CPU for <us> right after that write, as when a
 *                 higher-priority thread becomes ready at that moment;
 *   clkt          the addressed chip holds SCL low past the CLKT timeout
 *                 after its address: the controller sets CLKT and ends the
 *                 transfer with no data moved;
 *   none          no fault.
 * A line with the word `trace` also logs every register access and every
 * event on the wire to stderr, timed from the start of each transfer.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#define GB_BSC_MODEL
#include "bsc_shim.h"

#include "gb_ipc.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Register offsets and bits (BCM2711 ARM Peripherals, BSC). */
enum { R_C = 0x00, R_S = 0x04, R_DLEN = 0x08, R_A = 0x0C, R_FIFO = 0x10, R_DIV = 0x14, R_DEL = 0x18, R_CLKT = 0x1C };
#define C_I2CEN 0x8000u
#define C_INTR  0x0400u
#define C_INTT  0x0200u
#define C_INTD  0x0100u
#define C_ST    0x0080u
#define C_CLEAR 0x0030u
#define C_READ  0x0001u
#define S_CLKT  0x0200u
#define S_ERR   0x0100u
#define S_RXF   0x0080u
#define S_TXE   0x0040u
#define S_RXD   0x0020u
#define S_TXD   0x0010u
#define S_RXR   0x0008u
#define S_TXW   0x0004u
#define S_DONE  0x0002u
#define S_TA    0x0001u

#define FIFO_SIZE 16
#define CORE_HZ   500000000ull      /* the BSC's clock on a Pi 4 */
#define BUS_PRIO  8                 /* below normal programs: the model never takes a CPU a driver thread wants */

static struct {
    pthread_mutex_t mu;
    pthread_cond_t  cv;             /* every change of state is broadcast here */
    uintptr_t base;
    int       bus;                  /* ghostd's bus number for this controller */
    uint32_t  c;                    /* I2CEN, INTR, INTT, INTD, READ */
    uint32_t  s;                    /* TA, DONE, ERR, CLKT (the FIFO bits are worked out) */
    uint32_t  dlen, a, div, del, clkt;
    uint8_t   fifo[FIFO_SIZE];
    unsigned  head, count;
    int       pending, rd;          /* a transfer the bus thread has not picked up yet; its direction */
    unsigned  left;                 /* bytes of the transfer not yet on the wire */
    unsigned  gen;                  /* bumped by each ST: a new ST abandons the old transfer */
    int       masked;               /* the interrupt, as the kernel masks it for an interrupt thread */
    int       coid;
    /* faults */
    char      fault_path[256];
    struct timespec fault_mtime;
    off_t     fault_size;
    unsigned  preempt_us;
    int       clkt_fault;
    int       trace;
    uint64_t  t0;                   /* start of the transfer being traced */
    unsigned long transfers, injected;
} m = {
    .mu = PTHREAD_MUTEX_INITIALIZER,
    .cv = PTHREAD_COND_INITIALIZER,
    .div = 0x05DC, .del = 0x00300030, .clkt = 0x40,   /* reset values */
    .masked = 1, .coid = -1,
};

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static const char *const reg_names[] = {"C", "S", "DLEN", "A", "FIFO", "DIV", "DEL", "CLKT"};

/* Called locked. */
static void trace(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void trace(const char *fmt, ...)
{
    if (!m.trace) return;
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    fprintf(stderr, "bsc-trace %8.1f us  %s\n", (double)(now_ns() - m.t0) / 1000.0, line);
}

static uint32_t status(void)
{
    uint32_t s = m.s;
    s |= m.count ? S_RXD : S_TXE;
    s |= m.count < FIFO_SIZE ? S_TXD : S_RXF;
    if ((m.s & S_TA) && !m.rd && m.count < FIFO_SIZE / 4 && m.left > m.count) s |= S_TXW;
    if ((m.s & S_TA) && m.rd && m.count >= FIFO_SIZE * 3 / 4) s |= S_RXR;
    return s;
}

static int irq_line(void)
{
    uint32_t s = status();
    return ((m.c & C_INTD) && (s & S_DONE)) || ((m.c & C_INTT) && (s & S_TXW)) || ((m.c & C_INTR) && (s & S_RXR));
}

/* ---------------------------------------------------------------- faults */

static void read_faults(void)
{
    struct stat st;
    if (stat(m.fault_path, &st) == -1) {
        if (m.preempt_us || m.clkt_fault || m.trace) fprintf(stderr, "bsc: faults cleared\n");
        m.preempt_us = 0;
        m.clkt_fault = 0;
        m.trace = 0;
        m.fault_size = -1;
        return;
    }
    if (st.st_size == m.fault_size && st.st_mtim.tv_sec == m.fault_mtime.tv_sec &&
        st.st_mtim.tv_nsec == m.fault_mtime.tv_nsec)
        return;
    m.fault_size = st.st_size;
    m.fault_mtime = st.st_mtim;
    m.preempt_us = 0;
    m.clkt_fault = 0;
    char line[64] = "";
    FILE *f = fopen(m.fault_path, "r");
    if (f) {
        if (!fgets(line, sizeof line, f)) line[0] = 0;
        fclose(f);
    }
    unsigned us;
    if (sscanf(line, "preempt %u", &us) == 1) m.preempt_us = us;
    else if (!strncmp(line, "clkt", 4)) m.clkt_fault = 1;
    m.trace = strstr(line, "trace") != NULL;
    fprintf(stderr, "bsc: fault now: %s%s\n", m.preempt_us ? "preempt" : m.clkt_fault ? "clkt" : "none",
            m.trace ? ", register trace on" : "");
}

/* ----------------------------------------------------------- the ghostd side */

static int ghostd_xfer(unsigned addr, const uint8_t *tx, unsigned txlen, uint8_t *rx, unsigned rxlen)
{
    static gb_ipc_msg_t msg;        /* only the bus thread sends */
    if (m.coid == -1) m.coid = name_open(GB_IPC_NAME, 0);
    if (m.coid == -1) return -1;    /* no ghostd: nothing answers on the bus */
    msg.hdr.type = GB_IPC_I2C;
    msg.hdr.bus = m.bus;
    msg.hdr.target = (int32_t)addr;
    msg.hdr.tx_len = txlen;
    msg.hdr.rx_len = rxlen;
    if (txlen) memcpy(msg.data, tx, txlen);
    long rc = MsgSend(m.coid, &msg, sizeof msg.hdr + txlen, rx, rxlen);
    if (rc == -1 && (errno == EBADF || errno == ESRCH || errno == ENOTCONN)) {
        name_close(m.coid);         /* ghostd was restarted: reconnect once */
        m.coid = name_open(GB_IPC_NAME, 0);
        if (m.coid != -1) rc = MsgSend(m.coid, &msg, sizeof msg.hdr + txlen, rx, rxlen);
    }
    return rc == 0 ? 0 : -1;
}

/* ------------------------------------------------------------ the bus thread */

/* Let `bits` SCL periods pass on the wire. Called locked; returns 0 if the
 * transfer was abandoned meanwhile. */
static int wire(unsigned bits, unsigned gen)
{
    uint64_t div = m.div ? (m.div & ~1u) : 32768;             /* CDIV is rounded down to even; 0 means 32768 */
    uint64_t ns = bits * div * 1000000000ull / CORE_HZ;
    pthread_mutex_unlock(&m.mu);
    if (ns >= 2000000) {
        struct timespec t = { (time_t)(ns / 1000000000ull), (long)(ns % 1000000000ull) };
        nanosleep(&t, NULL);
    } else {
        uint64_t end = now_ns() + ns;                          /* shorter than a clock tick: spin */
        while (now_ns() < end) {}
    }
    pthread_mutex_lock(&m.mu);
    return gen == m.gen;
}

static void finish(unsigned gen, uint32_t err)
{
    if (gen != m.gen) return;
    m.s = (m.s & ~S_TA) | S_DONE | err;
    pthread_cond_broadcast(&m.cv);
}

static void *bus_main(void *arg)
{
    static uint8_t buf[GB_IPC_MAX_DATA];
    (void)arg;
    pthread_mutex_lock(&m.mu);
    for (;;) {
        while (!m.pending) pthread_cond_wait(&m.cv, &m.mu);
        m.pending = 0;
        unsigned gen = m.gen, addr = m.a, n = m.left;
        int rd = m.rd;
        if (n > GB_IPC_MAX_DATA) n = GB_IPC_MAX_DATA;
        trace("wire: START, address 0x%02X %s", addr, rd ? "read" : "write");
        if (!wire(9, gen)) continue;                           /* START and the address byte */
        if (m.clkt_fault) {
            m.injected++;
            fprintf(stderr, "bsc: 0x%02X held SCL low past the CLKT timeout: CLKT set, transfer ended (injected)\n", addr);
            finish(gen, S_CLKT);
            continue;
        }
        if (rd) {
            pthread_mutex_unlock(&m.mu);
            int nack = ghostd_xfer(addr, NULL, 0, buf, n);
            pthread_mutex_lock(&m.mu);
            if (gen != m.gen) continue;
            if (nack) { trace("wire: no ACK"); finish(gen, S_ERR); continue; }
            trace("wire: ACK");
            for (unsigned i = 0; i < n; i++) {
                if (!wire(9, gen)) goto abandoned;
                trace("wire: byte 0x%02X in, to the FIFO", buf[i]);
                while (m.count == FIFO_SIZE && gen == m.gen) pthread_cond_wait(&m.cv, &m.mu);
                if (gen != m.gen) goto abandoned;
                m.fifo[(m.head + m.count++) % FIFO_SIZE] = buf[i];
                m.left--;
                pthread_cond_broadcast(&m.cv);
            }
        } else {
            for (unsigned i = 0; i < n; i++) {
                while (m.count == 0 && gen == m.gen) pthread_cond_wait(&m.cv, &m.mu);
                if (gen != m.gen) goto abandoned;
                buf[i] = m.fifo[m.head];
                m.head = (m.head + 1) % FIFO_SIZE;
                m.count--;
                m.left--;
                pthread_cond_broadcast(&m.cv);
                trace("wire: byte 0x%02X out, from the FIFO", buf[i]);
                if (!wire(9, gen)) goto abandoned;
            }
            pthread_mutex_unlock(&m.mu);
            int nack = ghostd_xfer(addr, buf, n, NULL, 0);
            pthread_mutex_lock(&m.mu);
            if (gen != m.gen) continue;
            if (nack) { finish(gen, S_ERR); continue; }
        }
        if (!wire(1, gen)) continue;                           /* STOP */
        trace("wire: STOP; S gets DONE");
        finish(gen, 0);
    abandoned:;
    }
    return NULL;
}

/* ------------------------------------------------------- what the driver calls */

uintptr_t gb_bsc_map(size_t len, uint64_t phys)
{
    (void)len;
    static const struct { uint64_t base; int bus; } map[] = {
        {0xfe205000, 0}, {0xfe804000, 1}, {0xfe205600, 3}, {0xfe205800, 4}, {0xfe205a80, 5}, {0xfe205c00, 6},
    };
    pthread_mutex_lock(&m.mu);
    m.base = (uintptr_t)phys;
    m.bus = 1;
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (map[i].base == phys) m.bus = map[i].bus;
    const char *p = getenv("GB_BSC_FAULT");
    snprintf(m.fault_path, sizeof m.fault_path, "%s", p && *p ? p : "/data/ghostboard/bsc.fault");
    m.fault_size = -1;
    pthread_mutex_unlock(&m.mu);

    pthread_attr_t attr;
    struct sched_param sp = { .sched_priority = BUS_PRIO };
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_RR);
    pthread_attr_setschedparam(&attr, &sp);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t t;
    if (pthread_create(&t, &attr, bus_main, NULL) != 0) return (uintptr_t)MAP_FAILED;
    pthread_setname_np(t, "bsc-wire");
    fprintf(stderr, "bsc: BCM2711 I2C controller model at 0x%llx, GhostBoard bus %d\n", (unsigned long long)phys, m.bus);
    return m.base;
}

int gb_bsc_unmap(uintptr_t base, size_t len)
{
    (void)base;
    (void)len;
    return 0;
}

uint32_t gb_bsc_in32(uintptr_t addr)
{
    uint32_t v = 0;
    pthread_mutex_lock(&m.mu);
    switch (addr - m.base) {
    case R_C:    v = m.c; break;                               /* ST and CLEAR read as 0 */
    case R_S:    v = status(); break;
    case R_DLEN: v = (m.s & (S_TA | S_DONE)) ? m.left : m.dlen; break;
    case R_A:    v = m.a; break;
    case R_FIFO:
        if (m.count) {
            v = m.fifo[m.head];
            m.head = (m.head + 1) % FIFO_SIZE;
            m.count--;
            pthread_cond_broadcast(&m.cv);
        }
        break;
    case R_DIV:  v = m.div; break;
    case R_DEL:  v = m.del; break;
    case R_CLKT: v = m.clkt; break;
    }
    if (addr - m.base <= R_CLKT) trace("in32  %-4s -> 0x%04X", reg_names[(addr - m.base) / 4], v);
    pthread_mutex_unlock(&m.mu);
    return v;
}

void gb_bsc_out32(uintptr_t addr, uint32_t v)
{
    unsigned hold_us = 0;
    pthread_mutex_lock(&m.mu);
    switch (addr - m.base) {
    case R_C: {
        uint32_t before = m.c;
        if (v & C_CLEAR) { m.head = 0; m.count = 0; }
        m.c = v & (C_I2CEN | C_INTR | C_INTT | C_INTD | C_READ);
        if (!(m.c & C_I2CEN) && (m.s & S_TA)) { m.s &= ~S_TA; m.gen++; }   /* disabling stops the transfer */
        if ((v & C_ST) && (m.c & C_I2CEN)) {
            read_faults();
            m.t0 = now_ns();
            m.s |= S_TA;
            m.rd = (m.c & C_READ) != 0;
            m.left = m.dlen;
            m.gen++;
            m.pending = 1;
            m.transfers++;
        }
        if (m.preempt_us && (m.c & ~before & (C_INTD | C_INTT | C_INTR)) && (m.s & (S_TA | S_DONE))) {
            hold_us = m.preempt_us;
            m.injected++;
        }
        break;
    }
    case R_S:    m.s &= ~(v & (S_DONE | S_ERR | S_CLKT)); break;
    case R_DLEN: m.dlen = v & 0xFFFF; break;
    case R_A:    m.a = v & 0x7F; break;
    case R_FIFO:
        if (m.count < FIFO_SIZE) m.fifo[(m.head + m.count++) % FIFO_SIZE] = (uint8_t)v;
        break;
    case R_DIV:  m.div = v & 0xFFFF; break;
    case R_DEL:  m.del = v; break;
    case R_CLKT: m.clkt = v & 0xFFFF; break;
    }
    if (addr - m.base <= R_CLKT) trace("out32 %-4s <- 0x%04X", reg_names[(addr - m.base) / 4], v);
    pthread_cond_broadcast(&m.cv);
    pthread_mutex_unlock(&m.mu);
    if (hold_us) {
        /* The fault: this thread is off the CPU right after it enabled the
         * interrupt, while the controller carries on. */
        struct timespec t = { (time_t)(hold_us / 1000000u), (long)(hold_us % 1000000u) * 1000L };
        nanosleep(&t, NULL);
    }
}

int gb_bsc_irq_attach(int intr, unsigned flags)
{
    (void)intr;
    pthread_mutex_lock(&m.mu);
    m.masked = (flags & _NTO_INTR_FLAGS_NO_UNMASK) != 0;
    pthread_mutex_unlock(&m.mu);
    return 1;
}

int gb_bsc_irq_wait(int flags, const uint64_t *timeout)
{
    (void)timeout;
    pthread_mutex_lock(&m.mu);
    if (flags & _NTO_INTR_WAIT_FLAGS_UNMASK) m.masked = 0;
    while (m.masked || !irq_line()) pthread_cond_wait(&m.cv, &m.mu);
    m.masked = 1;           /* the kernel masks the interrupt until the thread waits again */
    trace("interrupt: InterruptWait() returns in the driver's interrupt thread");
    pthread_mutex_unlock(&m.mu);
    return 0;
}

int gb_bsc_irq_detach(int id)
{
    (void)id;
    return 0;
}
