/*
 * Virtual GPIO resource manager.
 *
 * Registers /dev/gpio/msg and speaks the same _IO_MSG protocol as the
 * rpi_gpio resource manager on the QNX Raspberry Pi images, so applications
 * built for the real board run unchanged.
 *
 * The protocol header <sys/rpi_gpio.h> is QNX's and is not part of this
 * repository; tools/fetch-third-party.sh downloads it.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ghostd.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/rpi_gpio.h>

#define MAX_EVENTS 64

typedef struct {
    int             used;
    int             pin;
    unsigned        detect;     /* RPI_EVENT_* mask */
    rcvid_t         rcvid;      /* identifies the client connection */
    int             scoid;
    struct sigevent event;
} gpio_event_t;

static gpio_event_t g_events[MAX_EVENTS];
static unsigned g_raw_func[GB_NUM_PINS];    /* function select as the app wrote it */

/* Called by the core, board locked, when an input pin changes level. */
void gbd_gpio_edge(void *arg, int pin, int level)
{
    (void)arg;
    for (int i = 0; i < MAX_EVENTS; i++) {
        gpio_event_t *e = &g_events[i];
        if (!e->used || e->pin != pin) continue;
        unsigned want = level ? (RPI_EVENT_EDGE_RISING | RPI_EVENT_LEVEL_HIGH)
                              : (RPI_EVENT_EDGE_FALLING | RPI_EVENT_LEVEL_LOW);
        if (!(e->detect & want)) continue;
        if (MsgDeliverEvent(e->rcvid, &e->event) == -1) {
            if (g_verbose) gbd_logf("gpio%d: event delivery failed (%s), dropping it", pin, strerror(errno));
            e->used = 0;
        }
    }
}

static int add_event(resmgr_context_t *ctp, const rpi_gpio_event_t *m)
{
    for (int i = 0; i < MAX_EVENTS; i++) {
        gpio_event_t *e = &g_events[i];
        if (e->used) continue;
        e->used = 1;
        e->pin = (int)m->gpio;
        e->detect = m->detect;
        e->rcvid = ctp->rcvid;
        e->scoid = ctp->info.scoid;
        e->event = m->event;
        return EOK;
    }
    return ENOMEM;
}

static void fidelity_note_pwm(unsigned pin)
{
    /* Hardware PWM exists only on these pins of the 40-pin header. */
    if (pin == 12 || pin == 13 || pin == 18 || pin == 19) return;
    gb_log(g_board, "note: GPIO%u has no hardware PWM on a real Raspberry Pi (only 12, 13, 18, 19 do)", pin);
}

static int io_msg(resmgr_context_t *ctp, io_msg_t *msg, RESMGR_OCB_T *ocb)
{
    (void)ocb;
    if (msg->i.mgrid != RPI_GPIO_IOMGR) return ENOSYS;

    rpi_gpio_msg_t *m = (rpi_gpio_msg_t *)msg;
    size_t need = sizeof *m;
    if (msg->i.subtype == RPI_GPIO_ADD_EVENT) need = sizeof(rpi_gpio_event_t);
    else if (msg->i.subtype == RPI_GPIO_PWM_SETUP) need = sizeof(rpi_gpio_pwm_t);
    if ((size_t)ctp->info.msglen < need) return EBADMSG;
    if (m->gpio >= RPI_GPIO_NUM || m->gpio >= GB_NUM_PINS) return EINVAL;

    int rc = EOK;
    unsigned pin = m->gpio;
    gbd_lock();
    switch (msg->i.subtype) {
    case RPI_GPIO_SET_SELECT: {
        unsigned old = g_raw_func[pin];
        g_raw_func[pin] = m->value;
        gb_app_set_func(g_board, (int)pin, m->value == RPI_GPIO_FUNC_OUT ? GB_FUNC_OUT : GB_FUNC_IN);
        if (g_verbose) gbd_logf("gpio%u select %u", pin, m->value);
        m->value = old;
        break;
    }
    case RPI_GPIO_GET_SELECT:
        m->value = g_raw_func[pin];
        break;
    case RPI_GPIO_WRITE:
        gb_app_write(g_board, (int)pin, m->value != 0);
        if (g_verbose) gbd_logf("gpio%u write %u", pin, m->value != 0);
        break;
    case RPI_GPIO_READ:
        m->value = (unsigned)gb_app_read(g_board, (int)pin);
        break;
    case RPI_GPIO_PUD:
        if (m->value > RPI_GPIO_PUD_UP) rc = EINVAL;
        else gb_app_set_pud(g_board, (int)pin, (int)m->value);
        break;
    case RPI_GPIO_ADD_EVENT:
        rc = add_event(ctp, (const rpi_gpio_event_t *)msg);
        break;
    case RPI_GPIO_PWM_SETUP: {
        const rpi_gpio_pwm_t *pw = (const rpi_gpio_pwm_t *)msg;
        if (pw->frequency == 0 || pw->range == 0) { rc = EINVAL; break; }
        fidelity_note_pwm(pin);
        gb_app_pwm_setup(g_board, (int)pin, pw->frequency, pw->range);
        if (g_verbose) gbd_logf("gpio%u pwm %u Hz range %u", pin, pw->frequency, pw->range);
        break;
    }
    case RPI_GPIO_PWM_DUTY:
        if (gb_app_get_func(g_board, (int)pin) != GB_FUNC_PWM) rc = EINVAL;
        else gb_app_pwm_duty(g_board, (int)pin, m->value);
        break;
    default:
        rc = ENOSYS;
        break;
    }
    gbd_unlock();
    if (rc != EOK) return rc;

    MsgReply(ctp->rcvid, EOK, m, sizeof *m);
    return _RESMGR_NOREPLY;
}

/* Forget a client's event registrations when it closes the device. */
static int io_close_ocb(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    gbd_lock();
    for (int i = 0; i < MAX_EVENTS; i++)
        if (g_events[i].used && g_events[i].scoid == ctp->info.scoid) g_events[i].used = 0;
    gbd_unlock();
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

static dispatch_t *g_dpp;

int gbd_gpio_attach(void)
{
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;

    g_dpp = dispatch_create();
    if (!g_dpp) { gbd_logf("dispatch_create: %s", strerror(errno)); return 1; }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.msg = io_msg;
    io_funcs.close_ocb = io_close_ocb;
    iofunc_attr_init(&attr, S_IFNAM | 0666, NULL, NULL);

    if (resmgr_attach(g_dpp, &rattr, "/dev/gpio/msg", _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) {
        gbd_logf("cannot register /dev/gpio/msg: %s (is the real rpi_gpio running, or are you not root?)",
                 strerror(errno));
        return 1;
    }
    gbd_logf("virtual GPIO ready at /dev/gpio/msg");
    return 0;
}

int gbd_gpio_serve(void)
{
    dispatch_context_t *ctp = dispatch_context_alloc(g_dpp);
    if (!ctp) { gbd_logf("dispatch_context_alloc: %s", strerror(errno)); return 1; }
    for (;;) {
        ctp = dispatch_block(ctp);
        if (!ctp) { gbd_logf("dispatch_block: %s", strerror(errno)); return 1; }
        dispatch_handler(ctp);
    }
}
