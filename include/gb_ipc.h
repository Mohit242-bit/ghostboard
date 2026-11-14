/*
 * Message protocol between the bus drivers (i2c-ghost, spi-ghost) and ghostd.
 * Plain QNX synchronous message passing over a channel found by name.
 *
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
    uint16_t reserved;
    int32_t  bus;
    int32_t  target;    /* I2C address or SPI device number */
    uint32_t tx_len;    /* bytes in data[] to send */
    uint32_t rx_len;    /* I2C: bytes to read back. SPI: ignored (full duplex) */
} gb_ipc_hdr_t;

typedef struct {
    gb_ipc_hdr_t hdr;
    uint8_t      data[GB_IPC_MAX_DATA];
} gb_ipc_msg_t;

/* The reply status is 0 on success or GB_IPC_NACK. Reply data is the bytes read. */
#define GB_IPC_NACK 1

#endif
