/*
 * i2c-ghost: a virtual I2C controller driver for QNX 8.0.
 *
 * Built on the I2C driver framework from the QNX Driver Development Kit
 * (libi2c-master). The framework supplies main(), the resource manager and
 * the DCMD_I2C_* devctl handling; this file supplies the "hardware" side of
 * the function table. Where a real driver would program a controller's
 * registers, this one forwards the transfer to ghostd, which holds the
 * simulated chips.
 *
 * Start it the way a real I2C driver is started, for example:
 *     i2c-ghost -b 1 --u1     (registers /dev/i2c1, presents itself as bus 1)
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb_ipc.h"

#include <errno.h>
#include <hw/i2c.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

typedef struct {
    int      coid;          /* connection to ghostd */
    int      bus;           /* bus number reported to ghostd */
    unsigned addr;          /* current target address */
    unsigned speed;
    gb_ipc_msg_t msg;       /* the framework is single threaded, one buffer is enough */
} ghost_i2c_t;

static int ghost_version_info(i2c_libversion_t *version)
{
    version->major = I2CLIB_VERSION_MAJOR;
    version->minor = I2CLIB_VERSION_MINOR;
    version->revision = I2CLIB_REVISION;
    return 0;
}

/* Driver options come first; the framework keeps its own (--u<unit>) and
 * does not pass them on, so the bus number is given twice:
 *   -b <n>   bus number to present to ghostd (default 0) */
static void *ghost_init(int argc, char *argv[])
{
    ghost_i2c_t *dev = calloc(1, sizeof *dev);
    if (!dev) return NULL;
    dev->bus = -1;
    dev->speed = 100000;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-b") && i + 1 < argc) dev->bus = atoi(argv[++i]);
    }
    if (dev->bus < 0) dev->bus = 0;

    /* ghostd may still be starting: retry for a few seconds. */
    for (int tries = 0; tries < 50; tries++) {
        dev->coid = name_open(GB_IPC_NAME, 0);
        if (dev->coid != -1) return dev;
        usleep(100000);
    }
    fprintf(stderr, "i2c-ghost: cannot reach ghostd (%s). Start ghostd first.\n", strerror(errno));
    free(dev);
    return NULL;
}

static void ghost_fini(void *hdl)
{
    ghost_i2c_t *dev = hdl;
    name_close(dev->coid);
    free(dev);
}

static int reconnect(ghost_i2c_t *dev)
{
    if (errno != EBADF && errno != ESRCH && errno != ENOTCONN) return -1;
    name_close(dev->coid);
    dev->coid = name_open(GB_IPC_NAME, 0);
    return dev->coid == -1 ? -1 : 0;
}

static i2c_status_t transfer(ghost_i2c_t *dev, const void *tx, unsigned txlen, void *rx, unsigned rxlen)
{
    if (txlen > GB_IPC_MAX_DATA || rxlen > GB_IPC_MAX_DATA) return I2C_STATUS_ERROR;
    dev->msg.hdr.type = GB_IPC_I2C;
    dev->msg.hdr.bus = dev->bus;
    dev->msg.hdr.target = (int32_t)dev->addr;
    dev->msg.hdr.tx_len = txlen;
    dev->msg.hdr.rx_len = rxlen;
    if (txlen) memcpy(dev->msg.data, tx, txlen);
    /* Blocks until ghostd replies, like a real driver waiting on the bus.
     * If ghostd died and was restarted (for example by SLM), the old
     * connection is dead: open a new one and try once more. */
    long rc = MsgSend(dev->coid, &dev->msg, sizeof dev->msg.hdr + txlen, rx, rxlen);
    if (rc == -1 && reconnect(dev) == 0)
        rc = MsgSend(dev->coid, &dev->msg, sizeof dev->msg.hdr + txlen, rx, rxlen);
    if (rc == -1) return I2C_STATUS_ERROR;          /* ghostd is gone */
    if (rc == GB_IPC_NACK) return (i2c_status_t)(I2C_STATUS_NACK | I2C_STATUS_ADDR_NACK);
    return I2C_STATUS_DONE;
}

static i2c_status_t ghost_send(void *hdl, void *buf, unsigned int len, unsigned int stop)
{
    (void)stop;
    return transfer(hdl, buf, len, NULL, 0);
}

static i2c_status_t ghost_recv(void *hdl, void *buf, unsigned int len, unsigned int stop)
{
    (void)stop;
    return transfer(hdl, NULL, 0, buf, len);
}

/* Combined write-then-read with a repeated start, as one bus transaction. */
static i2c_status_t ghost_xfer(void *const hdl, void *const send_buf, const uint32_t send_len, void *const recv_buf,
                               const uint32_t recv_len)
{
    return transfer(hdl, send_buf, send_len, recv_buf, recv_len);
}

static int ghost_set_slave_addr(void *hdl, unsigned int addr, i2c_addrfmt_t fmt)
{
    ghost_i2c_t *dev = hdl;
    if (fmt != I2C_ADDRFMT_7BIT || addr > 0x7F) { errno = EINVAL; return -1; }
    dev->addr = addr;
    return 0;
}

static int ghost_set_bus_speed(void *hdl, unsigned int speed, unsigned int *ospeed)
{
    ghost_i2c_t *dev = hdl;
    if (speed != 100000 && speed != 400000) { errno = EINVAL; return -1; }
    dev->speed = speed;
    if (ospeed) *ospeed = speed;
    return 0;
}

static int ghost_driver_info(void *hdl, i2c_driver_info_t *info)
{
    (void)hdl;
    memset(info, 0, sizeof *info);
    info->speed_mode = I2C_SPEED_STANDARD | I2C_SPEED_FAST;
    info->addr_mode = I2C_ADDRFMT_7BIT;
    return 0;
}

static int ghost_bus_reset(void *hdl)
{
    (void)hdl;
    return 0;
}

int i2c_master_getfuncs(i2c_master_funcs_t *funcs, int tabsize)
{
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, version_info, ghost_version_info, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, init, ghost_init, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, fini, ghost_fini, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, send, ghost_send, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, recv, ghost_recv, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, xfer, ghost_xfer, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_slave_addr, ghost_set_slave_addr, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_bus_speed, ghost_set_bus_speed, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, driver_info, ghost_driver_info, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, bus_reset, ghost_bus_reset, tabsize);
    return 0;
}
