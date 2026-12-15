/*
 * mcp9808: read a Microchip MCP9808 temperature sensor on I2C bus 1, address
 * 0x18, using only QNX's rpi_i2c client library from hardware-component-samples.
 *
 * Built against rpi_i2c with docs/upstream/0001-rpi-i2c-spi-unlock-on-error.patch
 * applied: without it, reopening the bus while the driver is restarting
 * leaves the library's mutex locked.
 *
 * Written from the datasheet (DS25095), not from a GhostBoard header: this is
 * the code you would run on real hardware. Try it with GhostBoard's
 * `chip def=mcp9808` part, or with a real sensor.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "rpi_i2c.h"

#define BUS 1
#define ADDR 0x18

enum { READ_OK, READ_BUS_ERROR, READ_DISAGREE };

/* The MCP9808 sends no checksum, so a bit damaged on the bus looks like a
 * real temperature. The sensor converts every 250 ms or more, so two reads
 * in a row must agree: accept a value only when two consecutive reads do.
 * Returns the 13 temperature bits of the ambient register (the alert flags
 * in bits 15:13 are masked off). */
static int read_ambient(int *raw)
{
    int prev = -1;
    for (int tries = 0; tries < 4; tries++) {
        uint8_t t[2];
        if (smbus_read_block_data(BUS, ADDR, 0x05, t, 2) != I2C_SUCCESS) return READ_BUS_ERROR;
        int v = (t[0] & 0x1F) << 8 | t[1];
        if (v == prev) { *raw = v; return READ_OK; }
        prev = v;
    }
    return READ_DISAGREE;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    uint8_t id[2];
    if (smbus_read_block_data(BUS, ADDR, 0x06, id, 2) != I2C_SUCCESS) {
        fprintf(stderr, "mcp9808: no sensor answered at 0x%02X\n", ADDR);
        return 1;
    }
    unsigned manuf = (unsigned)id[0] << 8 | id[1];
    if (manuf != 0x0054) { fprintf(stderr, "mcp9808: wrong manufacturer id 0x%04X\n", manuf); return 1; }
    printf("mcp9808: manufacturer id 0x%04X ok\n", manuf);

    for (;;) {
        int raw;
        int rc = read_ambient(&raw);
        if (rc == READ_BUS_ERROR) {
            /* Close the bus so the next read opens it again. If the I2C
             * driver crashed and was restarted, the old connection is dead. */
            printf("mcp9808: read failed\n");
            smbus_cleanup(BUS);
        } else if (rc == READ_DISAGREE) {
            printf("mcp9808: readings disagree, discarded\n");
        } else {
            /* Bit 12 is the sign, bits 11:0 the magnitude in 0.0625 C steps
             * (datasheet 5.1.3.1). */
            double c = (raw & 0x1000) ? (raw & 0x0FFF) / 16.0 - 256.0 : (raw & 0x0FFF) / 16.0;
            if (c < -40.0 || c > 125.0)
                printf("mcp9808: %.4f C is outside the sensor's range, discarded\n", c);
            else
                printf("mcp9808: %.4f C\n", c);
        }
        sleep(1);
    }
}
