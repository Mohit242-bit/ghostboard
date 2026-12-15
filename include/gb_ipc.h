/*
 * Message protocol between the bus drivers (i2c-ghost, spi-ghost) and ghostd.
 * Plain QNX synchronous message passing over a channel found by name.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef GB_IPC_H
#define GB_IPC_H

#include <stdint.h>

#define GB_IPC_NAME "ghostboard"
/* Message types must sit above _IO_MAX so they never look like system I/O. */
#define GB_IPC_I2C  0x4701
#define GB_IPC_SPI  0x4702
#define GB_IPC_MAX_DATA 16384

typedef struct {
    uint16_t type;      /* GB_IPC_* */
    uint16_t flags;     /* SPI: GB_IPC_SPI_MORE */
    int32_t  bus;
    int32_t  target;    /* I2C address or SPI device number */
    uint32_t tx_len;    /* bytes in data[] to send */
    uint32_t rx_len;    /* I2C: bytes to read back. SPI: ignored (full duplex) */
    uint32_t sclk_hz;   /* SPI: the clock rate the bytes moved at, if the sender knows it; else 0 */
} gb_ipc_hdr_t;

/* SPI: chip select stays asserted after these bytes; more of the same
 * transfer follows. A controller with a FIFO (src/bsp/spi.c) sends a
 * transfer in pieces as it moves it, and a last piece, possibly empty,
 * when chip select rises. */
#define GB_IPC_SPI_MORE 0x0001

typedef struct {
    gb_ipc_hdr_t hdr;
    uint8_t      data[GB_IPC_MAX_DATA];
} gb_ipc_msg_t;

/* The reply status is 0 on success or GB_IPC_NACK. Reply data is the bytes read. */
#define GB_IPC_NACK 1

#endif
