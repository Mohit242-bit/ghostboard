/*
 * Linked only into the coverage builds of QNX's Raspberry Pi 4 drivers
 * (`make bsp-cov`), never into the drivers GhostBoard runs normally.
 *
 * gcov keeps its counters in memory and writes them when a program exits.
 * A driver does not exit: GhostBoard stops it with SIGTERM, which would end
 * it before the counters were written. So this file blocks SIGTERM in every
 * thread of the driver, and one thread of its own waits for it, writes the
 * counters to /data/ghostboard/cov (gcov adds each run to the last), and
 * then ends the driver, as SIGTERM would have.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

extern void __gcov_dump(void);

static sigset_t term;

static void *dump_on_term(void *arg)
{
    int sig;
    (void)arg;
    while (sigwait(&term, &sig) != 0) {}
    __gcov_dump();
    _exit(0);
    return NULL;
}

static void start_dumper(void)
{
    pthread_t t;
    pthread_create(&t, NULL, dump_on_term, NULL);
}

__attribute__((constructor)) static void gb_cov_init(void)
{
    sigemptyset(&term);
    sigaddset(&term, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &term, NULL);    /* every thread made after this one inherits it */
    /* Write the counters flat in one directory, whatever path they were built at. */
    setenv("GCOV_PREFIX", "/data/ghostboard/cov", 1);
    setenv("GCOV_PREFIX_STRIP", "99", 1);
    pthread_atfork(NULL, NULL, start_dumper);   /* a driver that puts itself in the background */
    start_dumper();
}
