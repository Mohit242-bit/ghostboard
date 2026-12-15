/*
 * Replays I2C transfers against GhostBoard's part models, one command per
 * line on stdin, one answer per line on stdout. Driven by run.py.
 *
 *   board <board-file line>        add a part, e.g. "sht3x name=c addr=0x45"
 *   set <part> <key> <value>       set an input, e.g. "set c temp 25.8"
 *   w <addr> <hex bytes...>        write; answers ACK or NACK
 *   r <addr> <count>               read; answers "ACK <hex bytes>" or NACK
 *   text <part> <line>             what a character LCD shows on line 0 or 1
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gb_lcd_line(gb_part_t *p, int line, char out[17]);

int main(void)
{
    gb_board_t *b = gb_board_new();
    char line[512], text[4096] = "";
    int loaded = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        char *rest = strchr(line, ' ');
        if (rest) *rest++ = 0;
        else rest = line + strlen(line);
        if (!strcmp(line, "board")) {
            /* Parts are collected first and the board is loaded on the first transfer. */
            strncat(text, rest, sizeof text - strlen(text) - 2);
            strcat(text, "\n");
            continue;
        }
        if (!loaded) {
            char err[160] = "";
            if (gb_board_load_text(b, text, err, sizeof err)) { printf("ERROR %s\n", err); return 1; }
            loaded = 1;
        }
        if (!strcmp(line, "set")) {
            char name[32], key[16];
            double v;
            if (sscanf(rest, "%31s %15s %lf", name, key, &v) != 3) { printf("ERROR bad set\n"); continue; }
            printf("%s\n", gb_part_set(b, name, key, v) == 0 ? "OK" : "ERROR");
        } else if (!strcmp(line, "w")) {
            uint8_t tx[64];
            size_t n = 0;
            char *s = strtok(rest, " ");
            int addr = (int)strtol(s ? s : "0", NULL, 0);
            while ((s = strtok(NULL, " ")) && n < sizeof tx) tx[n++] = (uint8_t)strtol(s, NULL, 16);
            printf("%s\n", gb_app_i2c(b, 1, addr, tx, n, NULL, 0) == 0 ? "ACK" : "NACK");
        } else if (!strcmp(line, "r")) {
            int addr, count;
            uint8_t rx[64];
            if (sscanf(rest, "%i %i", &addr, &count) != 2 || count < 1 || count > (int)sizeof rx) {
                printf("ERROR bad read\n");
                continue;
            }
            if (gb_app_i2c(b, 1, addr, NULL, 0, rx, (size_t)count) != 0) { printf("NACK\n"); continue; }
            printf("ACK");
            for (int i = 0; i < count; i++) printf(" %02X", rx[i]);
            printf("\n");
        } else if (!strcmp(line, "text")) {
            char name[32], out[17];
            int row;
            gb_part_t *p;
            if (sscanf(rest, "%31s %i", name, &row) != 2 || !(p = gb_part_find(b, name)) ||
                strcmp(p->ops->type, "lcd1602")) {
                printf("ERROR bad text\n");
                continue;
            }
            gb_lcd_line(p, row, out);
            printf("TEXT %s|\n", out);
        } else {
            printf("ERROR unknown command %s\n", line);
        }
    }
    gb_board_free(b);
    return 0;
}
