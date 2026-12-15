/*
 * Two SPI devices on one bus at different clock rates, set up the way QNX's
 * samples set them up (rpi_spi_configure_device()): the MCP3008 on CE0 at
 * 1 MHz, as the mcp-3008-joystick sample sets it, and the MAX7219 on CE1 at
 * 10 MHz, as the led-max7219-matrix-8x8 sample sets it. Then it talks to
 * each in turn. GhostBoard's bus log shows the clock each transfer really
 * moved at (tests/bsp/run.py).
 *
 *   spi-rates [rounds]     default 2
 *   spi-rates long         one 100-byte transfer to CE1 at 1 MHz: longer than
 *                          3/4 of the controller's FIFO
 *   spi-rates dma          CE1 at 10 MHz with 32-bit words, the way the
 *                          ws281x library sets its strip up, so the driver
 *                          moves its transfers by DMA; then CE0 at 2 MHz;
 *                          then a 64-byte transfer to CE1
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rpi_spi.h"

#define MODE (SPI_MODE_BODER_MSB | SPI_MODE_WORD_WIDTH_8 | SPI_MODE_CPHA_0)

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "long") == 0) {
        uint8_t buf[100];
        for (int i = 0; i < 100; i += 2) { buf[i] = 0x0C; buf[i + 1] = 0x01; }   /* MAX7219: shutdown off */
        if (rpi_spi_configure_device(0, 1, MODE, 1000000) != SPI_SUCCESS ||
            rpi_spi_write_read_data(0, 1, buf, NULL, sizeof buf) != SPI_SUCCESS) {
            fprintf(stderr, "spi-rates: the 100-byte transfer failed\n");
            return 1;
        }
        printf("100 bytes to CE1: done\n");
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "dma") == 0) {
        static uint8_t frame[64];
        for (int i = 0; i < 64; i += 2) { frame[i] = 0x0C; frame[i + 1] = 0x01; }      /* MAX7219: shutdown off */
        if (rpi_spi_configure_device(0, 1, SPI_MODE_BODER_MSB | SPI_MODE_WORD_WIDTH_32 | SPI_MODE_CPHA_0,
                                     10000000) != SPI_SUCCESS ||
            rpi_spi_configure_device(0, 0, MODE, 2000000) != SPI_SUCCESS) {
            fprintf(stderr, "spi-rates: cannot configure the devices\n");
            return 1;
        }
        if (rpi_spi_write_read_data(0, 1, frame, NULL, sizeof frame) != SPI_SUCCESS) {
            fprintf(stderr, "spi-rates: the 64-byte transfer failed\n");
            return 1;
        }
        printf("64 bytes to CE1 by DMA: done\n");
        return 0;
    }
    int rounds = argc > 1 ? atoi(argv[1]) : 2;
    if (rpi_spi_configure_device(0, 0, MODE, 1000000) != SPI_SUCCESS ||
        rpi_spi_configure_device(0, 1, MODE, 10000000) != SPI_SUCCESS) {
        fprintf(stderr, "spi-rates: cannot configure the devices\n");
        return 1;
    }
    for (int i = 0; i < rounds; i++) {
        uint8_t cmd[3] = { 0x01, 0x80, 0x00 }, in[3] = { 0 };   /* MCP3008: channel 0, single-ended */
        if (rpi_spi_write_read_data(0, 0, cmd, in, 3) != SPI_SUCCESS) {
            fprintf(stderr, "spi-rates: read from CE0 failed\n");
            return 1;
        }
        printf("MCP3008 on CE0, channel 0: %u\n", (unsigned)((in[1] & 0x03) << 8 | in[2]));
        uint8_t wr[2] = { 0x0C, 0x01 };                          /* MAX7219: shutdown off */
        if (rpi_spi_write_read_data(0, 1, wr, NULL, 2) != SPI_SUCCESS) {
            fprintf(stderr, "spi-rates: write to CE1 failed\n");
            return 1;
        }
        printf("MAX7219 on CE1: written\n");
    }
    return 0;
}
