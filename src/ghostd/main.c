/*
 * ghostd: the GhostBoard daemon for QNX 8.0.
 *
 * Owns the board model, serves the GPIO resource manager at /dev/gpio/msg,
 * answers the I2C and SPI bus drivers over native message passing, and
 * serves the bench web page.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ghostd.h"

#include <errno.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Above ordinary programs (10), below QNX's interrupt and driver threads (21+). */
#define GB_TIMER_PRIORITY 20

gb_board_t *g_board;
int g_verbose;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_timer_cond;     /* timer thread: deadlines may have changed */
static pthread_cond_t g_change_cond;    /* bench streams: state may have changed */

static uint64_t mono_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

void gbd_logf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "ghostd: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

void gbd_lock(void)
{
    pthread_mutex_lock(&g_lock);
    gb_set_time(g_board, mono_ns());
}

void gbd_unlock(void)
{
    pthread_cond_signal(&g_timer_cond);
    pthread_cond_broadcast(&g_change_cond);
    pthread_mutex_unlock(&g_lock);
}

static void abs_deadline(struct timespec *ts, uint64_t at_ns)
{
    ts->tv_sec = (time_t)(at_ns / 1000000000ULL);
    ts->tv_nsec = (long)(at_ns % 1000000000ULL);
}

void gbd_wait_change(uint64_t seen, unsigned timeout_ms)
{
    struct timespec ts;
    abs_deadline(&ts, mono_ns() + (uint64_t)timeout_ms * 1000000ULL);
    while (gb_version(g_board) == seen)
        if (pthread_cond_timedwait(&g_change_cond, &g_lock, &ts) == ETIMEDOUT) break;
    gb_set_time(g_board, mono_ns());
}

/* Fires part timers (echo pulses, button releases, encoder steps) on time. */
static void *timer_thread(void *arg)
{
    (void)arg;
    /* Simulated hardware events (an echo edge, an encoder step) must reach
     * programs on time. Run this thread at a real-time priority: a GPIO
     * event registered with priority -1 is a pulse delivered at the sender's
     * priority, so the program's receiving thread is scheduled at this
     * priority too. */
    struct sched_param sp = { .sched_priority = GB_TIMER_PRIORITY };
    int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc) gbd_logf("timer thread: cannot set real-time priority (%s), continuing", strerror(rc));
    pthread_mutex_lock(&g_lock);
    for (;;) {
        uint64_t before = gb_version(g_board);
        uint64_t next = gb_run_timers(g_board, mono_ns());
        if (gb_version(g_board) != before) pthread_cond_broadcast(&g_change_cond);
        struct timespec ts;
        abs_deadline(&ts, next ? next : mono_ns() + 1000000000ULL);
        pthread_cond_timedwait(&g_timer_cond, &g_lock, &ts);
    }
    return NULL;
}

static void usage(void)
{
    fprintf(stderr,
            "usage: ghostd [-b board.conf] [-p http_port] [-v]\n"
            "  -b  board file describing the parts and their wiring\n"
            "  -p  port for the bench web page and API (default 8080, 0 disables)\n"
            "  -v  log every GPIO message\n");
}

int main(int argc, char **argv)
{
    const char *board_path = NULL;
    int port = 8080, opt;
    while ((opt = getopt(argc, argv, "b:p:vh")) != -1) {
        switch (opt) {
        case 'b': board_path = optarg; break;
        case 'p': port = atoi(optarg); break;
        case 'v': g_verbose++; break;
        default: usage(); return opt == 'h' ? 0 : 2;
        }
    }

    /* Timed waits use the monotonic clock so a date change cannot stall them. */
    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
    pthread_cond_init(&g_timer_cond, &ca);
    pthread_cond_init(&g_change_cond, &ca);

    g_board = gb_board_new();
    if (!g_board) { gbd_logf("out of memory"); return 1; }
    gb_set_time(g_board, mono_ns());
    gb_board_set_edge_hook(g_board, gbd_gpio_edge, NULL);
    if (board_path) {
        char err[160];
        if (gb_board_load(g_board, board_path, err, sizeof err)) {
            gbd_logf("%s: %s", board_path, err);
            return 1;
        }
    }
    gbd_logf("board '%s' loaded with %d part(s)", board_path ? board_path : "(empty)", gb_num_parts(g_board));

    pthread_t tid;
    if (pthread_create(&tid, NULL, timer_thread, NULL)) { gbd_logf("cannot start timer thread"); return 1; }
    if (gbd_ipc_start()) return 1;
    if (port > 0 && gbd_http_start(port)) return 1;
    return gbd_gpio_start();
}
