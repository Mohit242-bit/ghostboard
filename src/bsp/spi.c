/*
 * The BCM2711's SPI controller (SPI0, and SPI3 to SPI6, which are the same
 * design), register by register, so that QNX's own Raspberry Pi 4 SPI
 * driver runs on GhostBoard.
 *
 * QNX's driver is built from its source, unchanged (see spi_shim.h). Its
 * register reads and writes, its mapping of the registers and its interrupt
 * come here; everything else it does runs as on a Pi: io-spi, its transfer
 * loop, its FIFO handling, its clock and chip-select set-up, its timeouts
 * and its error handling.
 *
 * What the model does, from the SPI chapter of the BCM2711 ARM Peripherals
 * datasheet:
 *   - registers CS, FIFO, CLK, DLEN, LTOH and DC; CLEAR in CS is one-shot;
 *     DONE, RXD, TXD, RXR and RXF are worked out from the FIFOs;
 *   - a 64-byte TX FIFO and a 64-byte RX FIFO; RXR from 3/4 full;
 *   - TA set: chip select CS[1:0] goes active and the bytes in the TX FIFO
 *     go out, one per 8 SCLK periods with SCLK = 500 MHz / CDIV (CDIV 0
 *     means 65536, odd values are rounded down); every byte sent puts one
 *     received byte in the RX FIFO, and the controller waits while the RX
 *     FIFO is full;
 *   - DONE while TA is set and the TX FIFO is empty with nothing on the
 *     wire (so DONE is set at once when TA is set with an empty FIFO); TA
 *     cleared ends the transfer: chip select goes inactive, DONE and RXR
 *     read 0;
 *   - with DMAEN set, every read or write of FIFO is a four-byte word, and a
 *     write while TA is clear goes to CS[7:0] and DLEN, the way DMA sets up
 *     a transfer;
 *   - the interrupt line is held while (INTD and DONE) or (INTR and RXR).
 *     The driver attaches it with InterruptAttachEvent(), so the kernel
 *     masks it when it delivers the event and the driver unmasks it again:
 *     the model does the same, and a line still held at the unmask
 *     delivers the event again at once, as a level-triggered line does.
 *
 * The driver moves transfers with 32-bit words by DMA. GhostBoard's stand-in
 * for the BCM2711 DMA library (get_dmafuncs(), at the end of this file)
 * gives it channels that do what the DMA engine does for the SPI: while
 * DMAEN and TA are set, the TX channel keeps the TX FIFO filled from memory
 * and the RX channel empties the RX FIFO into memory; when the RX channel
 * has moved all its bytes it delivers the driver's event; with ADCS, chip
 * select goes inactive after DLEN bytes.
 *
 * The bytes go to and from ghostd, which holds the parts, in pieces as they
 * leave the FIFO, and the end of each transfer (chip select going inactive)
 * is sent too, so a part sees each transfer whole, once
 * (gb_app_spi_piece). Every transfer also carries the clock rate it moved
 * at, which ghostd logs and checks against the part's rating.
 *
 * A line in the file named by GB_SPI_FAULT (default
 * /data/ghostboard/spi.fault, or `ghost spi trace`) with the word `trace`
 * logs every register access, every interrupt and every byte on the wire
 * to stderr, timed from the start of each transfer. The lines are kept in
 * memory and written when the transfer ends, so tracing does not slow the
 * transfer down.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#define GB_SPI_MODEL
#include "spi_shim.h"

#include "gb_ipc.h"

#include <errno.h>
#include <hw/dma.h>
#include <hw/io-spi.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Register offsets and CS bits (BCM2711 ARM Peripherals, SPI). */
enum { R_CS = 0x00, R_FIFO = 0x04, R_CLK = 0x08, R_DLEN = 0x0C, R_LTOH = 0x10, R_DC = 0x14 };
#define CS_CS       0x00000003u
#define CS_CLEAR_TX 0x00000010u
#define CS_CLEAR_RX 0x00000020u
#define CS_TA       0x00000080u
#define CS_DMAEN    0x00000100u
#define CS_INTD     0x00000200u
#define CS_INTR     0x00000400u
#define CS_ADCS     0x00000800u
#define CS_DONE     0x00010000u
#define CS_RXD      0x00020000u
#define CS_TXD      0x00040000u
#define CS_RXR      0x00080000u
#define CS_RXF      0x00100000u
/* The bits CS keeps: CS, CPHA, CPOL, CSPOL, TA, DMAEN, INTD, INTR, ADCS, REN,
 * LEN, LMONO, TE_EN, CSPOL0..2, DMA_LEN, LEN_LONG. */
#define CS_KEPT     0x03E0FFCFu

#define FIFO      64
#define CORE_HZ   500000000ull      /* the SPI's clock on a Pi 4 */
#define NCTL      4                 /* controllers one driver may map */
#define WINDOW    0x200             /* the length of the register block */
#define BUS_PRIO  8                 /* below normal programs: the model never takes a CPU a driver thread wants */

typedef struct {
    int       used;
    uint64_t  phys;
    uintptr_t base;                 /* what the driver got from mmap() */
    int       bus;                  /* ghostd's SPI bus number */
    uint32_t  cs, clk, dlen, ltoh, dc;
    uint8_t   tx[FIFO], rx[FIFO];
    unsigned  txh, txn, rxh, rxn;
    int       busy;                 /* bytes taken from the TX FIFO are still on the wire */
    unsigned  gen;                  /* bumped when TA is cleared: bytes on the wire are dropped */
    int       open, open_dev;       /* pieces of a transfer have gone to ghostd: its chip select is active */
    uint32_t  open_hz;
    int       close, close_dev;     /* chip select went inactive: ghostd must hear of it */
    uint32_t  close_hz;
    /* the interrupt */
    int       attached, masked;
    sem_t    *sem;
    unsigned long transfers, irqs, xfer_irqs;
    unsigned  dma_moved;            /* bytes moved since TA was set, for DLEN and ADCS */
    uint64_t  t0;                   /* start of the transfer being traced */
} ctl_t;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  cv = PTHREAD_COND_INITIALIZER;
static ctl_t           ctl[NCTL];
static uint8_t         window[NCTL][WINDOW];   /* gives each controller its own addresses; never read or written */
static int             coid = -1;
static char            fault_path[256];
static struct timespec fault_mtime;
static off_t           fault_size = -1;
static int             tracing;

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static char   tbuf[65536];        /* trace lines not yet written */
static size_t tlen;

/* Called locked. */
static void trace_flush(void)
{
    if (tlen) fwrite(tbuf, 1, tlen, stderr);
    tlen = 0;
}

/* Called locked. */
static void trace(const ctl_t *c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void trace(const ctl_t *c, const char *fmt, ...)
{
    if (!tracing) return;
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (tlen + sizeof line + 40 > sizeof tbuf) trace_flush();
    int n = snprintf(tbuf + tlen, sizeof tbuf - tlen, "spi%d-trace %8.1f us  %s\n", c->bus,
                     (double)(now_ns() - c->t0) / 1000.0, line);
    if (n > 0) tlen += (size_t)n < sizeof tbuf - tlen ? (size_t)n : sizeof tbuf - tlen - 1;
}

static void read_faults(void)
{
    struct stat st;
    if (stat(fault_path, &st) == -1) {
        if (tracing) {
            trace_flush();
            fprintf(stderr, "spi: register trace off\n");
        }
        tracing = 0;
        fault_size = -1;
        return;
    }
    if (st.st_size == fault_size && st.st_mtim.tv_sec == fault_mtime.tv_sec && st.st_mtim.tv_nsec == fault_mtime.tv_nsec)
        return;
    fault_size = st.st_size;
    fault_mtime = st.st_mtim;
    char line[64] = "";
    FILE *f = fopen(fault_path, "r");
    if (f) {
        if (!fgets(line, sizeof line, f)) line[0] = 0;
        fclose(f);
    }
    if (tracing) trace_flush();
    tracing = strstr(line, "trace") != NULL;
    fprintf(stderr, "spi: register trace %s\n", tracing ? "on" : "off");
}

static unsigned cdiv(const ctl_t *c)
{
    unsigned d = c->clk & 0xFFFFu;
    return d ? (d & ~1u) : 65536u;  /* 0 means 65536; odd values are rounded down */
}

static uint32_t sclk_hz(const ctl_t *c)
{
    unsigned d = cdiv(c);
    return (uint32_t)(CORE_HZ / (d ? d : 2));
}

static int done(const ctl_t *c)
{
    return (c->cs & CS_TA) && c->txn == 0 && !c->busy;
}

static uint32_t cs_value(const ctl_t *c)
{
    uint32_t v = c->cs;
    if (done(c)) v |= CS_DONE;
    if (c->rxn) v |= CS_RXD;
    if (c->txn < FIFO) v |= CS_TXD;
    if ((c->cs & CS_TA) && c->rxn >= FIFO * 3 / 4) v |= CS_RXR;
    if (c->rxn == FIFO) v |= CS_RXF;
    return v;
}

/* Called locked, after anything that may change the line. */
static void irq_update(ctl_t *c)
{
    uint32_t v = cs_value(c);
    int line = ((v & CS_INTD) && (v & CS_DONE)) || ((v & CS_INTR) && (v & CS_RXR));
    if (!line || !c->attached || c->masked) return;
    c->masked = 1;                  /* the kernel masks the line when it delivers the event */
    c->irqs++;
    c->xfer_irqs++;
    trace(c, "interrupt (%s%s): event delivered, line masked", (v & CS_DONE) ? "DONE" : "",
          (v & CS_RXR) ? ((v & CS_DONE) ? " RXR" : "RXR") : "");
    sem_post(c->sem);
}

static ctl_t *find(uintptr_t addr, unsigned *off)
{
    for (int i = 0; i < NCTL; i++)
        if (ctl[i].used && addr - ctl[i].base < WINDOW) {
            *off = (unsigned)(addr - ctl[i].base);
            return &ctl[i];
        }
    return NULL;
}

static void cs_write(ctl_t *c, uint32_t v)
{
    uint32_t before = c->cs;
    if (!(before & CS_TA)) read_faults();       /* not while a transfer is under way */
    if (v & CS_CLEAR_TX) c->txh = c->txn = 0;
    if (v & CS_CLEAR_RX) c->rxh = c->rxn = 0;
    c->cs = v & CS_KEPT;
    if (!(before & CS_TA) && (c->cs & CS_TA)) {
        c->t0 = now_ns();
        c->transfers++;
        c->xfer_irqs = 0;
        c->dma_moved = 0;
        trace(c, "TA set: chip select %u active, SCLK %u Hz (CDIV %u)", c->cs & CS_CS, sclk_hz(c), cdiv(c));
    } else if ((before & CS_TA) && !(c->cs & CS_TA)) {
        c->gen++;                   /* bytes still on the wire are dropped */
        c->busy = 0;
        if (c->open) {
            c->open = 0;
            c->close = 1;
            c->close_dev = c->open_dev;
            c->close_hz = c->open_hz;
        }
        trace(c, "TA cleared: chip select inactive; %lu interrupt(s) in this transfer", c->xfer_irqs);
        trace_flush();
    }
}

/* ----------------------------------------------------------- DMA channels */

typedef struct {
    int      used, active;
    ctl_t   *c;                     /* the controller whose FIFO the channel serves */
    int      to_fifo;               /* 1: memory to the TX FIFO; 0: the RX FIFO to memory */
    uint8_t *mem;
    unsigned left;                  /* bytes still to move */
    sem_t   *sem;                   /* posted when the channel has moved all its bytes */
} dmach_t;
static dmach_t dmach[8];

/* The DMA engine answers the controller's requests: called locked whenever
 * the FIFOs or the channels change. */
static void dma_pump(ctl_t *c)
{
    if (!(c->cs & CS_TA) || !(c->cs & CS_DMAEN)) return;
    for (int i = 0; i < 8; i++) {
        dmach_t *d = &dmach[i];
        if (!d->used || !d->active || d->c != c) continue;
        if (d->to_fifo) {
            while (d->left && c->txn < FIFO) {
                c->tx[(c->txh + c->txn++) % FIFO] = *d->mem++;
                d->left--;
            }
            if (!d->left) d->active = 0;
        } else {
            while (d->left && c->rxn) {
                *d->mem++ = c->rx[c->rxh];
                c->rxh = (c->rxh + 1) % FIFO;
                c->rxn--;
                d->left--;
            }
            if (!d->left) {
                d->active = 0;
                trace(c, "DMA: the RX channel has moved all its bytes: completion event delivered");
                if (d->sem) sem_post(d->sem);
            }
        }
    }
    pthread_cond_broadcast(&cv);
}

/* ------------------------------------------------------------ the ghostd side */

/* One piece of a transfer: n bytes out, n bytes back in buf. Called unlocked,
 * from the wire thread only. */
static void ghostd_piece(int bus, int dev, uint8_t *buf, unsigned n, int more, uint32_t hz)
{
    static gb_ipc_msg_t msg;
    if (coid == -1) coid = name_open(GB_IPC_NAME, 0);
    if (coid == -1) { memset(buf, 0xFF, n); return; }  /* no ghostd: MISO floats high */
    msg.hdr.type = GB_IPC_SPI;
    msg.hdr.flags = more ? GB_IPC_SPI_MORE : 0;
    msg.hdr.bus = bus;
    msg.hdr.target = dev;
    msg.hdr.tx_len = n;
    msg.hdr.rx_len = n;
    msg.hdr.sclk_hz = hz;
    if (n) memcpy(msg.data, buf, n);
    long rc = MsgSend(coid, &msg, sizeof msg.hdr + n, buf, n);
    if (rc == -1 && (errno == EBADF || errno == ESRCH || errno == ENOTCONN)) {
        name_close(coid);           /* ghostd was restarted: reconnect once */
        coid = name_open(GB_IPC_NAME, 0);
        if (coid != -1) rc = MsgSend(coid, &msg, sizeof msg.hdr + n, buf, n);
    }
    if (rc == -1) memset(buf, 0xFF, n);
}

/* ------------------------------------------------------------ the wire thread */

/* Let `bits` SCLK periods pass. Called locked; returns 0 if TA was cleared
 * meanwhile. */
static int wire(ctl_t *c, unsigned bits, unsigned gen)
{
    uint64_t ns = (uint64_t)bits * cdiv(c) * 1000000000ull / CORE_HZ;
    pthread_mutex_unlock(&mu);
    if (ns >= 2000000) {
        struct timespec t = { (time_t)(ns / 1000000000ull), (long)(ns % 1000000000ull) };
        nanosleep(&t, NULL);
    } else {
        uint64_t end = now_ns() + ns;                       /* shorter than a clock tick: spin */
        while (now_ns() < end) {}
    }
    pthread_mutex_lock(&mu);
    return gen == c->gen;
}

static void *wire_main(void *arg)
{
    static uint8_t buf[FIFO];
    (void)arg;
    pthread_mutex_lock(&mu);
    for (;;) {
        ctl_t *c = NULL;
        int closing = 0;
        for (int i = 0; i < NCTL && !c; i++) {
            ctl_t *k = &ctl[i];
            if (!k->used) continue;
            if (k->close) { c = k; closing = 1; }
            else if ((k->cs & CS_TA) && k->txn && k->rxn < FIFO && !k->busy) c = k;
        }
        if (!c) { pthread_cond_wait(&cv, &mu); continue; }

        if (closing) {              /* chip select went inactive: the part acts on the transfer now */
            int dev = c->close_dev;
            uint32_t hz = c->close_hz;
            c->close = 0;
            pthread_mutex_unlock(&mu);
            ghostd_piece(c->bus, dev, buf, 0, 0, hz);
            pthread_mutex_lock(&mu);
            continue;
        }

        /* The bytes waiting in the TX FIFO go out, as many as the RX FIFO has room for. */
        unsigned gen = c->gen, n = c->txn;
        if (n > FIFO - c->rxn) n = FIFO - c->rxn;
        for (unsigned i = 0; i < n; i++) buf[i] = c->tx[(c->txh + i) % FIFO];
        int dev = (int)(c->cs & CS_CS);
        uint32_t hz = sclk_hz(c);
        if (c->open && (c->open_dev != dev || c->open_hz != hz)) {
            /* chip select or clock changed while TA stayed set: the part saw two transfers */
            c->close = 1;
            c->close_dev = c->open_dev;
            c->close_hz = c->open_hz;
            c->open = 0;
            continue;
        }
        c->open = 1;
        c->open_dev = dev;
        c->open_hz = hz;
        c->busy = 1;
        pthread_mutex_unlock(&mu);
        ghostd_piece(c->bus, dev, buf, n, 1, hz);
        pthread_mutex_lock(&mu);
        for (unsigned i = 0; i < n; i++) {
            if (gen != c->gen || !wire(c, 8, gen)) break;   /* TA cleared: the rest never goes out */
            if (!c->txn) break;                             /* the TX FIFO was cleared under a transfer */
            trace(c, "wire: byte 0x%02X out, 0x%02X in", c->tx[c->txh], buf[i]);
            c->txh = (c->txh + 1) % FIFO;
            c->txn--;
            if (c->rxn < FIFO) c->rx[(c->rxh + c->rxn++) % FIFO] = buf[i];
            if (c->txn == 0 || i + 1 == n) c->busy = 0;
            if (c->cs & CS_DMAEN) {
                c->dma_moved++;
                dma_pump(c);
                if ((c->cs & CS_ADCS) && c->dma_moved == (c->dlen ? c->dlen : 65536u) && c->open) {
                    trace(c, "DLEN bytes moved: ADCS: chip select inactive");
                    c->open = 0;
                    c->close = 1;
                    c->close_dev = c->open_dev;
                    c->close_hz = c->open_hz;
                }
            }
            irq_update(c);
            pthread_cond_broadcast(&cv);
        }
        if (gen == c->gen) {
            c->busy = 0;
            if (done(c)) trace(c, "wire: TX FIFO empty, CS gets DONE");
            irq_update(c);
        }
        pthread_cond_broadcast(&cv);
    }
    return NULL;
}

/* ------------------------------------------------------- what the driver calls */

void *gb_spi_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
    if (!(flags & MAP_PHYS) || fd != NOFD || len > WINDOW) return mmap(addr, len, prot, flags, fd, off);
    static const struct { uint64_t base; int bus; } map[] = {
        {0xfe204000, 0}, {0xfe204600, 3}, {0xfe204800, 4}, {0xfe204a00, 5}, {0xfe204c00, 6}, {0x7e204000, 0},
    };
    static int started;
    pthread_mutex_lock(&mu);
    int i = 0;
    while (i < NCTL && ctl[i].used) i++;
    if (i == NCTL) { pthread_mutex_unlock(&mu); errno = ENOMEM; return MAP_FAILED; }
    ctl_t *c = &ctl[i];
    memset(c, 0, sizeof *c);
    c->used = 1;
    c->phys = (uint64_t)off;
    c->base = (uintptr_t)window[i];
    c->bus = 0;
    for (size_t k = 0; k < sizeof map / sizeof map[0]; k++)
        if (map[k].base == c->phys) c->bus = map[k].bus;
    if (!fault_path[0]) {
        const char *p = getenv("GB_SPI_FAULT");
        snprintf(fault_path, sizeof fault_path, "%s", p && *p ? p : "/data/ghostboard/spi.fault");
    }
    int start = !started;
    started = 1;
    pthread_mutex_unlock(&mu);

    if (start) {
        pthread_attr_t attr;
        struct sched_param sp = { .sched_priority = BUS_PRIO };
        pthread_attr_init(&attr);
        pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&attr, SCHED_RR);
        pthread_attr_setschedparam(&attr, &sp);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_t t;
        if (pthread_create(&t, &attr, wire_main, NULL) != 0) return MAP_FAILED;
        pthread_setname_np(t, "spi-wire");
    }
    fprintf(stderr, "spi: BCM2711 SPI controller model at 0x%llx, GhostBoard SPI bus %d\n",
            (unsigned long long)c->phys, c->bus);
    return (void *)c->base;
}

int gb_spi_munmap(void *addr, size_t len)
{
    unsigned off;
    pthread_mutex_lock(&mu);
    ctl_t *c = find((uintptr_t)addr, &off);
    if (c) {
        c->gen++;
        c->used = 0;
    }
    pthread_mutex_unlock(&mu);
    return c ? 0 : munmap(addr, len);
}

uint32_t gb_spi_in32(uintptr_t addr)
{
    unsigned off = 0;
    uint32_t v = 0;
    pthread_mutex_lock(&mu);
    ctl_t *c = find(addr, &off);
    if (c) {
        switch (off) {
        case R_CS: v = cs_value(c); break;
        case R_FIFO:
            /* With DMAEN set the controller takes every access as a four-byte
             * word, whoever makes it; otherwise as one byte. */
            for (unsigned k = 0; k < ((c->cs & CS_DMAEN) ? 4u : 1u) && c->rxn; k++) {
                v |= (uint32_t)c->rx[c->rxh] << (8 * k);
                c->rxh = (c->rxh + 1) % FIFO;
                c->rxn--;
            }
            irq_update(c);
            pthread_cond_broadcast(&cv);        /* room in the RX FIFO: the wire may go on */
            break;
        case R_CLK:  v = c->clk; break;
        case R_DLEN: v = c->dlen; break;
        case R_LTOH: v = c->ltoh; break;
        case R_DC:   v = c->dc; break;
        }
        if (off == R_CS) trace(c, "in32  CS   -> 0x%08X", v);
        else if (off == R_FIFO) trace(c, (c->cs & CS_DMAEN) ? "in32  FIFO -> 0x%08X (DMAEN: a four-byte word)" : "in32  FIFO -> 0x%02X", v);
    }
    pthread_mutex_unlock(&mu);
    return v;
}

void gb_spi_out32(uintptr_t addr, uint32_t v)
{
    unsigned off = 0;
    pthread_mutex_lock(&mu);
    ctl_t *c = find(addr, &off);
    if (c) {
        switch (off) {
        case R_CS:
            trace(c, "out32 CS   <- 0x%08X", v);
            cs_write(c, v);
            break;
        case R_FIFO:
            if (!(c->cs & CS_TA) && (c->cs & CS_DMAEN)) {   /* the word sets up CS[7:0] and DLEN, as for DMA */
                trace(c, "out32 FIFO <- 0x%08X with TA clear: CS[7:0] and DLEN", v);
                c->dlen = v >> 16;
                cs_write(c, (c->cs & ~0xFFu) | (v & 0xFFu));
            } else if (c->cs & CS_DMAEN) {                  /* DMAEN: a four-byte word, even from the CPU */
                trace(c, "out32 FIFO <- 0x%08X (DMAEN: a four-byte word)", v);
                for (unsigned k = 0; k < 4 && c->txn < FIFO; k++)
                    c->tx[(c->txh + c->txn++) % FIFO] = (uint8_t)(v >> (8 * k));
            } else {
                trace(c, "out32 FIFO <- 0x%02X", v & 0xFF);
                if (c->txn < FIFO) c->tx[(c->txh + c->txn++) % FIFO] = (uint8_t)v;
            }
            break;
        case R_CLK:
            if (!(c->cs & CS_TA)) read_faults();
            c->clk = v & 0xFFFFu;
            trace(c, "out32 CLK  <- %u (SCLK %u Hz)", c->clk, sclk_hz(c));
            break;
        case R_DLEN: c->dlen = v & 0xFFFFu; break;
        case R_LTOH: c->ltoh = v & 0xFu; break;
        case R_DC:   c->dc = v; break;
        }
        dma_pump(c);
        irq_update(c);
        pthread_cond_broadcast(&cv);
    }
    pthread_mutex_unlock(&mu);
}

int gb_spi_irq_attach_event(int intr, const struct sigevent *event, unsigned flags)
{
    (void)flags;
    /* io-spi gives the driver an event that posts the bus's semaphore, which
     * the driver waits on (bcm2711spi_wait()); the event is a member of the
     * bus structure, next to that semaphore. */
    if (SIGEV_GET_TYPE(event) != SIGEV_SEM) {
        fprintf(stderr, "spi: interrupt %d: the driver's event is not a semaphore event\n", intr);
        errno = ENOTSUP;
        return -1;
    }
    const spi_bus_t *bus = (const spi_bus_t *)(const void *)((const char *)event - offsetof(spi_bus_t, evt));
    pthread_mutex_lock(&mu);
    int id = -1;
    for (int i = NCTL - 1; i >= 0 && id == -1; i--)   /* the controller the driver mapped last */
        if (ctl[i].used && !ctl[i].attached) id = i;
    if (id == -1) {
        pthread_mutex_unlock(&mu);
        errno = ENOENT;
        return -1;
    }
    ctl_t *c = &ctl[id];
    c->sem = bus->sem;
    c->attached = 1;
    c->masked = 0;
    irq_update(c);
    pthread_mutex_unlock(&mu);
    return id + 1;
}

int gb_spi_irq_unmask(int intr, int id)
{
    (void)intr;
    if (id < 1 || id > NCTL) { errno = EINVAL; return -1; }
    pthread_mutex_lock(&mu);
    ctl_t *c = &ctl[id - 1];
    c->masked = 0;
    trace(c, "InterruptUnmask()");
    irq_update(c);                  /* a line still held delivers the event again at once */
    pthread_mutex_unlock(&mu);
    return 0;
}

int gb_spi_irq_detach(int id)
{
    if (id < 1 || id > NCTL) { errno = EINVAL; return -1; }
    pthread_mutex_lock(&mu);
    ctl[id - 1].attached = 0;
    pthread_mutex_unlock(&mu);
    return 0;
}

/* ------------------------------------------------ the DMA library, for SPI */

/* What the driver gets from get_dmafuncs(): GhostBoard's channels (above)
 * in place of the BCM2711 DMA library's. A channel serves the controller
 * whose FIFO address it is set up with. */

static sem_t *event_sem(const struct sigevent *event)
{
    /* io-spi's event for the bus, a member of the bus structure next to the
     * semaphore it posts (see gb_spi_irq_attach_event()). */
    if (!event || SIGEV_GET_TYPE(event) != SIGEV_SEM) return NULL;
    return ((const spi_bus_t *)(const void *)((const char *)event - offsetof(spi_bus_t, evt)))->sem;
}

static int dma_init(const char *options) { (void)options; return 0; }
static void dma_fini(void) {}

static int dma_driver_info(dma_driver_info_t *info)
{
    memset(info, 0, sizeof *info);
    info->description = "GhostBoard: DMA channels for the BCM2711 SPI model";
    info->num_channels = sizeof dmach / sizeof dmach[0];
    return 0;
}

static int dma_channel_info(unsigned ch, dma_channel_info_t *info)
{
    (void)ch;
    memset(info, 0, sizeof *info);
    info->max_xfer_size = 0xFFFF;
    info->max_src_fragments = info->max_dst_fragments = 1;
    info->xfer_unit_sizes = 0x1 | 0x4;
    return 0;
}

static void *dma_attach(const char *options, const struct sigevent *event, unsigned *ch, int prio, dma_attach_flags f)
{
    (void)options;
    (void)prio;
    (void)f;
    pthread_mutex_lock(&mu);
    for (unsigned i = 0; i < sizeof dmach / sizeof dmach[0]; i++) {
        if (dmach[i].used) continue;
        memset(&dmach[i], 0, sizeof dmach[i]);
        dmach[i].used = 1;
        dmach[i].sem = event_sem(event);
        if (ch) *ch = i;
        pthread_mutex_unlock(&mu);
        return &dmach[i];
    }
    pthread_mutex_unlock(&mu);
    errno = EBUSY;
    return NULL;
}

static void dma_release(void *h)
{
    if (!h) return;
    pthread_mutex_lock(&mu);
    ((dmach_t *)h)->used = ((dmach_t *)h)->active = 0;
    pthread_mutex_unlock(&mu);
}

/* Buffers come from ordinary memory: the "engine" is in this process. */
static int dma_alloc(void *h, dma_addr_t *a, unsigned size, unsigned flags)
{
    (void)h;
    (void)flags;
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, NOFD, 0);
    if (p == MAP_FAILED) return -1;
    a->vaddr = p;
    a->paddr = 0;
    a->len = size;
    return 0;
}

static void dma_free(void *h, dma_addr_t *a)
{
    (void)h;
    if (a->vaddr) munmap(a->vaddr, a->len);
    a->vaddr = NULL;
}

static int dma_setup(void *h, const dma_transfer_t *t)
{
    dmach_t *d = h;
    if (!d || !t || !t->src_addrs || !t->dst_addrs) { errno = EINVAL; return -1; }
    int to_fifo = (t->dst_flags & DMA_ADDR_FLAG_DEVICE) != 0;
    const dma_addr_t *dev = to_fifo ? t->dst_addrs : t->src_addrs;
    const dma_addr_t *mem = to_fifo ? t->src_addrs : t->dst_addrs;
    pthread_mutex_lock(&mu);
    ctl_t *c = NULL;
    for (int i = 0; i < NCTL; i++)
        if (ctl[i].used && ctl[i].phys + R_FIFO == (uint64_t)dev->paddr) c = &ctl[i];
    if (!c || !mem->vaddr) {
        pthread_mutex_unlock(&mu);
        errno = EINVAL;
        return -1;
    }
    d->c = c;
    d->to_fifo = to_fifo;
    d->mem = mem->vaddr;
    d->left = t->xfer_bytes;
    d->active = 0;
    trace(c, "DMA: %s channel set up for %u bytes", to_fifo ? "TX" : "RX", d->left);
    pthread_mutex_unlock(&mu);
    return 0;
}

static int dma_start(void *h)
{
    dmach_t *d = h;
    if (!d || !d->c) { errno = EINVAL; return -1; }
    pthread_mutex_lock(&mu);
    d->active = d->left != 0;
    dma_pump(d->c);
    pthread_mutex_unlock(&mu);
    return 0;
}

static int dma_abort(void *h)
{
    if (!h) return 0;
    pthread_mutex_lock(&mu);
    ((dmach_t *)h)->active = 0;
    pthread_mutex_unlock(&mu);
    return 0;
}

static int dma_complete(void *h) { (void)h; return 0; }

static unsigned dma_left(void *h)
{
    if (!h) return 0;
    pthread_mutex_lock(&mu);
    unsigned v = ((dmach_t *)h)->left;
    pthread_mutex_unlock(&mu);
    return v;
}

static void dma_query(void *h, dma_channel_query_t *q)
{
    (void)h;
    memset(q, 0, sizeof *q);
}

int get_dmafuncs(dma_functions_t *f, int tabsize)
{
    DMA_ADD_FUNC(f, init, dma_init, tabsize);
    DMA_ADD_FUNC(f, fini, dma_fini, tabsize);
    DMA_ADD_FUNC(f, driver_info, dma_driver_info, tabsize);
    DMA_ADD_FUNC(f, channel_info, dma_channel_info, tabsize);
    DMA_ADD_FUNC(f, channel_attach, dma_attach, tabsize);
    DMA_ADD_FUNC(f, channel_release, dma_release, tabsize);
    DMA_ADD_FUNC(f, alloc_buffer, dma_alloc, tabsize);
    DMA_ADD_FUNC(f, free_buffer, dma_free, tabsize);
    DMA_ADD_FUNC(f, setup_xfer, dma_setup, tabsize);
    DMA_ADD_FUNC(f, xfer_start, dma_start, tabsize);
    DMA_ADD_FUNC(f, xfer_abort, dma_abort, tabsize);
    DMA_ADD_FUNC(f, xfer_complete, dma_complete, tabsize);
    DMA_ADD_FUNC(f, bytes_left, dma_left, tabsize);
    DMA_ADD_FUNC(f, query_channel, dma_query, tabsize);
    return 0;
}
