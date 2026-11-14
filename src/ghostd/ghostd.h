/*
 * ghostd internals. SPDX-License-Identifier: Apache-2.0
 */
#ifndef GHOSTD_H
#define GHOSTD_H

#include "gb.h"

#include <pthread.h>

extern gb_board_t *g_board;
extern int g_verbose;

/* Every access to the board happens between these two calls. gbd_lock()
 * also advances the board clock; gbd_unlock() wakes the timer thread and
 * anyone waiting for a state change. */
void gbd_lock(void);
void gbd_unlock(void);
/* Wait (board locked) until the board version differs from seen, or timeout. */
void gbd_wait_change(uint64_t seen, unsigned timeout_ms);

int  gbd_gpio_start(void);          /* attaches /dev/gpio/msg, then serves forever */
void gbd_gpio_edge(void *arg, int pin, int level);
int  gbd_ipc_start(void);           /* bus driver endpoint thread */
int  gbd_http_start(int port);      /* bench + API thread */

void gbd_logf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
