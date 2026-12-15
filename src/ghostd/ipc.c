/*
 * Bus endpoint: the I2C and SPI drivers send their transfers here over
 * native QNX message passing. Each transfer is one MsgSend/MsgReply pair,
 * so the driver (and through it the application) blocks exactly as long as
 * the simulated transfer takes.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ghostd.h"
#include "gb_ipc.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>

static name_attach_t *g_attach;

static void *ipc_thread(void *arg)
{
    (void)arg;
    gb_ipc_msg_t *msg = malloc(sizeof *msg);
    uint8_t *rx = malloc(GB_IPC_MAX_DATA);
    if (!msg || !rx) { gbd_logf("ipc: out of memory"); goto out; }

    for (;;) {
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(g_attach->chid, msg, sizeof *msg, &info);
        if (rcvid == -1) { if (errno == EINTR) continue; gbd_logf("ipc: MsgReceive: %s", strerror(errno)); break; }

        if (rcvid == 0) {
            /* A pulse. Release the connection state when a driver goes away. */
            struct _pulse *pulse = (struct _pulse *)msg;
            if (pulse->code == _PULSE_CODE_DISCONNECT) ConnectDetach(pulse->scoid);
            continue;
        }
        if (msg->hdr.type == _IO_CONNECT) {     /* name_open() from a driver */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (msg->hdr.type <= _IO_MAX) {         /* any other system message */
            MsgError(rcvid, ENOSYS);
            continue;
        }

        size_t got = (size_t)info.msglen;
        gb_ipc_hdr_t *h = &msg->hdr;
        if (got < sizeof *h || h->tx_len > GB_IPC_MAX_DATA || got < sizeof *h + h->tx_len) {
            MsgError(rcvid, EBADMSG);
            continue;
        }

        if (h->type == GB_IPC_I2C) {
            if (h->rx_len > GB_IPC_MAX_DATA) { MsgError(rcvid, EMSGSIZE); continue; }
            gbd_lock();
            int rc = gb_app_i2c(g_board, h->bus, h->target, msg->data, h->tx_len, rx, h->rx_len);
            gbd_unlock();
            MsgReply(rcvid, rc ? GB_IPC_NACK : 0, rx, rc ? 0 : h->rx_len);
        } else if (h->type == GB_IPC_SPI) {
            gbd_lock();
            gb_app_spi_piece(g_board, h->bus, h->target, msg->data, h->tx_len, (h->flags & GB_IPC_SPI_MORE) != 0,
                             h->sclk_hz);
            gbd_unlock();
            MsgReply(rcvid, 0, msg->data, h->tx_len);
        } else {
            MsgError(rcvid, ENOSYS);
        }
    }
out:
    free(rx);
    free(msg);
    return NULL;
}

int gbd_ipc_start(void)
{
    g_attach = name_attach(NULL, GB_IPC_NAME, 0);
    if (!g_attach) {
        gbd_logf("cannot register the name '%s': %s (is another ghostd running?)", GB_IPC_NAME, strerror(errno));
        return -1;
    }
    pthread_t tid;
    if (pthread_create(&tid, NULL, ipc_thread, NULL)) { gbd_logf("cannot start ipc thread"); return -1; }
    return 0;
}
