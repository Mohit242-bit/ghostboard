/*
 * spi-ghost: a virtual SPI controller driver for QNX 8.0.
 *
 * Built on the io-spi framework from the QNX Driver Development Kit
 * (libio-spi). The framework supplies main(), parses spi.conf, and creates
 * /dev/io-spi/spi<bus>/dev<n> with the DCMD_SPI_* devctl handling. This file
 * supplies spi_init() and the low-level function table. Transfers are
 * forwarded to ghostd, which holds the simulated chips.
 *
 * Start it the way a real SPI driver is started:
 *     spi-ghost -c /etc/ghostboard/spi.conf
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb_ipc.h"

#include <errno.h>
#include <hw/io-spi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

typedef struct {
    int coid;               /* connection to ghostd */
    int busno;
    gb_ipc_msg_t msg;       /* io-spi runs one thread per bus: one buffer per bus */
} ghost_spi_t;

static void ghost_fini(void *const hdl)
{
    ghost_spi_t *dev = hdl;
    if (!dev) return;
    name_close(dev->coid);
    free(dev);
}

static void ghost_drvinfo(const void *const hdl, spi_drvinfo_t *info)
{
    (void)hdl;
    info->version = (SPI_VERSION_MAJOR << SPI_VERMAJOR_SHIFT) | (SPI_VERSION_MINOR << SPI_VERMINOR_SHIFT) |
                    (SPI_REVISION << SPI_VERREV_SHIFT);
    snprintf(info->name, sizeof info->name, "ghost SPI");
    info->feature = 0;
}

static void ghost_devinfo(const void *const hdl, const spi_dev_t *const spi_dev, spi_devinfo_t *const info)
{
    (void)hdl;
    *info = spi_dev->devinfo;
}

static int ghost_setcfg(const void *const hdl, spi_dev_t *spi_dev, const spi_cfg_t *const cfg)
{
    (void)hdl;
    unsigned width = cfg->mode & SPI_MODE_WORD_WIDTH_MASK;
    if (width != 8 && width != 16 && width != 32) return EINVAL;
    if (cfg->clock_rate == 0) return EINVAL;
    spi_dev->devinfo.cfg = *cfg;
    spi_dev->devinfo.current_clkrate = cfg->clock_rate;
    return EOK;
}

static int ghost_xfer(void *const hdl, spi_dev_t *const spi_dev, uint8_t *const buf, const uint32_t tnbytes,
                      const uint32_t rnbytes)
{
    ghost_spi_t *dev = hdl;
    /* SPI is full duplex: clock out max(tx, rx) bytes, padding the transmit
     * side with zeros when the caller only wants to read. */
    uint32_t n = tnbytes > rnbytes ? tnbytes : rnbytes;
    if (n == 0) return EOK;
    if (n > GB_IPC_MAX_DATA) return EMSGSIZE;

    dev->msg.hdr.type = GB_IPC_SPI;
    dev->msg.hdr.bus = dev->busno;
    dev->msg.hdr.target = spi_dev->devinfo.devno;
    dev->msg.hdr.tx_len = n;
    dev->msg.hdr.rx_len = n;
    dev->msg.hdr.sclk_hz = spi_dev->devinfo.current_clkrate;
    memcpy(dev->msg.data, buf, tnbytes);
    if (n > tnbytes) memset(dev->msg.data + tnbytes, 0, n - tnbytes);

    long rc = MsgSend(dev->coid, &dev->msg, sizeof dev->msg.hdr + n, dev->msg.data, n);
    if (rc == -1 && (errno == EBADF || errno == ESRCH || errno == ENOTCONN)) {
        /* ghostd was restarted: reconnect and try once more. */
        name_close(dev->coid);
        dev->coid = name_open(GB_IPC_NAME, 0);
        if (dev->coid != -1) rc = MsgSend(dev->coid, &dev->msg, sizeof dev->msg.hdr + n, dev->msg.data, n);
    }
    if (rc == -1) return EIO;                       /* ghostd is gone */
    if (rnbytes) memcpy(buf, dev->msg.data, rnbytes);
    return EOK;
}

static spi_funcs_t ghost_funcs = {
    .spi_fini = ghost_fini,
    .drvinfo = ghost_drvinfo,
    .devinfo = ghost_devinfo,
    .setcfg = ghost_setcfg,
    .xfer = ghost_xfer,
    .dma_xfer = NULL,
    .dma_allocbuf = NULL,
    .dma_freebuf = NULL,
};

int spi_init(spi_bus_t *bus)
{
    ghost_spi_t *dev = calloc(1, sizeof *dev);
    if (!dev) return ENOMEM;
    dev->busno = bus->busno;

    for (int tries = 0; tries < 50; tries++) {      /* ghostd may still be starting */
        dev->coid = name_open(GB_IPC_NAME, 0);
        if (dev->coid != -1) break;
        usleep(100000);
    }
    if (dev->coid == -1) {
        spi_slogf(0, "spi-ghost: cannot reach ghostd (%s)", strerror(errno));
        free(dev);
        return ENOENT;
    }

    bus->funcs = &ghost_funcs;
    bus->drvhdl = dev;

    /* Apply the configuration from spi.conf to every device on this bus. */
    for (spi_dev_t *d = bus->devlist; d; d = d->next) {
        int rc = ghost_setcfg(dev, d, &d->devinfo.cfg);
        if (rc != EOK) {
            spi_slogf(0, "spi-ghost: bad configuration for %s/%s", bus->name, d->devinfo.name);
            ghost_fini(dev);
            return rc;
        }
    }

    int rc = spi_create_devs(bus->devlist);
    if (rc != EOK) {
        spi_slogf(0, "spi-ghost: spi_create_devs failed (%d)", rc);
        ghost_fini(dev);
        return rc;
    }
    return EOK;
}
