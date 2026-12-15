/*
 * Host unit tests for the GhostBoard core and part models.
 * Plain C, no QNX: build and run with `make test`.
 *
 * Expected values come from the parts' datasheets, not from the models.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks, g_failed;
static const char *g_test = "";

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        g_checks++;                                                                      \
        if (!(cond)) { g_failed++; printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_test, #cond); } \
    } while (0)
#define CHECK_NEAR(a, b, tol) CHECK(fabs((double)(a) - (double)(b)) <= (tol))

uint8_t gb_crc8_sht(const uint8_t *d, size_t n);
void gb_lcd_line(gb_part_t *p, int line, char out[17]);

static gb_board_t *board(const char *text)
{
    char err[160] = "";
    gb_board_t *b = gb_board_new();
    if (gb_board_load_text(b, text, err, sizeof err)) { printf("  board error: %s\n", err); exit(1); }
    return b;
}

static const char *json_of(gb_board_t *b, const char *name)
{
    static gb_buf_t buf;
    gb_buf_reset(&buf);
    gb_part_json(gb_part_find(b, name), &buf);
    return buf.data;
}

static int has(const char *hay, const char *needle) { return strstr(hay, needle) != NULL; }

/* ------------------------------------------------------------------ core */

static int g_edges[8], g_edge_n;
static void on_edge(void *arg, int pin, int level) { (void)arg; (void)pin; if (g_edge_n < 8) g_edges[g_edge_n++] = level; }

static void test_pins_and_pulls(void)
{
    g_test = "pins";
    gb_board_t *b = board("button name=b pin=20\n");
    gb_app_set_func(b, 20, GB_FUNC_IN);
    CHECK(gb_app_read(b, 20) == 0);                 /* floating, no pull: reads low */
    gb_app_set_pud(b, 20, GB_PUD_UP);
    CHECK(gb_app_read(b, 20) == 1);                 /* pull-up wins while the button is open */
    g_edge_n = 0;
    gb_board_set_edge_hook(b, on_edge, NULL);
    gb_part_set(b, "b", "pressed", 1);
    CHECK(gb_app_read(b, 20) == 0);                 /* pressed: shorted to ground */
    gb_part_set(b, "b", "pressed", 0);
    CHECK(gb_app_read(b, 20) == 1);
    CHECK(g_edge_n == 2 && g_edges[0] == 0 && g_edges[1] == 1);     /* falling, then rising */
    /* An output pin reads back what was written and raises no input edges. */
    gb_app_set_func(b, 5, GB_FUNC_OUT);
    gb_app_write(b, 5, 1);
    CHECK(gb_app_read(b, 5) == 1 && g_edge_n == 2);
    CHECK(gb_app_write(b, 99, 1) == -1);
    gb_board_free(b);
}

static void test_timers_fire_in_order(void)
{
    g_test = "timers";
    gb_board_t *b = board("button name=b pin=20\n");
    gb_app_set_pud(b, 20, GB_PUD_UP);
    gb_set_time(b, 1000);
    gb_part_set(b, "b", "click", 100);              /* press now, release after 100 ms */
    CHECK(gb_app_read(b, 20) == 0);
    CHECK(gb_next_deadline(b) == 1000 + 100000000ULL);
    gb_run_timers(b, 1000 + 99999999ULL);
    CHECK(gb_app_read(b, 20) == 0);
    gb_run_timers(b, 1000 + 100000000ULL);
    CHECK(gb_app_read(b, 20) == 1);
    CHECK(gb_next_deadline(b) == 0);
    gb_board_free(b);
}

static void test_board_file_errors(void)
{
    g_test = "board file";
    char err[160];
    gb_board_t *b = gb_board_new();
    CHECK(gb_board_load_text(b, "nosuchpart pin=1\n", err, sizeof err) == -1 && has(err, "unknown part type"));
    CHECK(gb_board_load_text(b, "led name=a pin=1\nled name=a pin=2\n", err, sizeof err) == -1 && has(err, "duplicate"));
    CHECK(gb_board_load_text(b, "led name=c\n", err, sizeof err) == -1);       /* missing pin */
    CHECK(gb_board_load_text(b, "led name=d pin=77\n", err, sizeof err) == -1); /* no such pin */
    CHECK(gb_board_load_text(b, "# comment only\n\n", err, sizeof err) == 0);
    gb_board_free(b);
}

static void test_i2c_addressing_and_unplug(void)
{
    g_test = "i2c bus";
    gb_board_t *b = board("bh1750 name=l addr=0x23 lux=100\n");
    uint8_t op = 0x10, rx[2];
    CHECK(gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0) == 0);
    CHECK(gb_app_i2c(b, 1, 0x24, &op, 1, NULL, 0) == -1);   /* nothing at this address */
    CHECK(gb_app_i2c(b, 0, 0x23, &op, 1, NULL, 0) == -1);   /* wrong bus */
    CHECK(gb_part_set(b, "l", "fault", GB_FAULT_UNPLUGGED) == 0);
    CHECK(gb_app_i2c(b, 1, 0x23, NULL, 0, rx, 2) == -1);
    CHECK(gb_part_set(b, "l", "fault", GB_FAULT_NONE) == 0);
    CHECK(gb_app_i2c(b, 1, 0x23, NULL, 0, rx, 2) == 0);
    gb_board_free(b);
}

/* ------------------------------------------------------------ GPIO parts */

static void test_led_and_pwm(void)
{
    g_test = "led";
    gb_board_t *b = board("led name=l pin=18\n");
    CHECK(has(json_of(b, "l"), "\"on\":false"));
    gb_app_set_func(b, 18, GB_FUNC_OUT);
    gb_app_write(b, 18, 1);
    CHECK(has(json_of(b, "l"), "\"on\":true"));
    gb_app_pwm_setup(b, 18, 1000, 1024);
    gb_app_pwm_duty(b, 18, 256);
    CHECK(has(json_of(b, "l"), "\"brightness\":0.250"));
    gb_board_free(b);
}

static void test_keypad_matrix(void)
{
    g_test = "keypad";
    gb_board_t *b = board("keypad name=k r1=18 r2=23 r3=24 r4=25 c1=12 c2=16 c3=20 c4=21\n");
    static const int rows[4] = { 18, 23, 24, 25 }, cols[4] = { 12, 16, 20, 21 };
    for (int i = 0; i < 4; i++) {
        gb_app_set_func(b, rows[i], GB_FUNC_OUT);
        gb_app_write(b, rows[i], 1);
        gb_app_set_func(b, cols[i], GB_FUNC_IN);
        gb_app_set_pud(b, cols[i], GB_PUD_UP);
    }
    gb_part_set(b, "k", "hold", 6);                 /* row 1, column 2 */
    int hits = 0, hit_r = -1, hit_c = -1;
    for (int r = 0; r < 4; r++) {
        gb_app_write(b, rows[r], 0);
        for (int c = 0; c < 4; c++)
            if (gb_app_read(b, cols[c]) == 0) { hits++; hit_r = r; hit_c = c; }
        gb_app_write(b, rows[r], 1);
    }
    CHECK(hits == 1 && hit_r == 1 && hit_c == 2);
    gb_board_free(b);
}

static void test_hcsr04_echo_width(void)
{
    g_test = "hcsr04";
    gb_board_t *b = board("hcsr04 name=s trig=13 echo=25 distance=100\n");
    gb_app_set_func(b, 13, GB_FUNC_OUT);
    gb_app_set_func(b, 25, GB_FUNC_IN);
    gb_set_time(b, 1);
    gb_app_write(b, 13, 1);
    gb_app_write(b, 13, 0);                         /* trigger pulse ends: measurement starts */
    uint64_t rise = gb_next_deadline(b);
    gb_run_timers(b, rise);
    CHECK(gb_app_read(b, 25) == 1);
    uint64_t fall = gb_next_deadline(b);
    gb_run_timers(b, fall);
    CHECK(gb_app_read(b, 25) == 0);
    CHECK_NEAR((double)(fall - rise) / 1000.0, 5800.0, 1.0);    /* 58 us per cm, 100 cm */
    gb_board_free(b);
}

static void test_rotary_quadrature(void)
{
    g_test = "rotary";
    gb_board_t *b = board("rotary name=r clk=17 dt=18 sw=27 bounce=0\n");
    gb_app_set_pud(b, 17, GB_PUD_UP);
    gb_app_set_pud(b, 18, GB_PUD_UP);
    gb_part_set(b, "r", "turn", 1);                 /* clockwise: DT closes before CLK */
    CHECK(gb_app_read(b, 18) == 0 && gb_app_read(b, 17) == 1);
    gb_run_timers(b, gb_next_deadline(b));
    CHECK(gb_app_read(b, 18) == 0 && gb_app_read(b, 17) == 0);
    gb_run_timers(b, gb_next_deadline(b));
    gb_run_timers(b, gb_next_deadline(b));
    CHECK(gb_app_read(b, 18) == 1 && gb_app_read(b, 17) == 1);
    CHECK(has(json_of(b, "r"), "\"position\":1"));
    gb_board_free(b);
}

static void test_servo_angle(void)
{
    g_test = "servo";
    gb_board_t *b = board("servo name=s pin=18\n");
    gb_app_pwm_setup(b, 18, 50, 1024);
    gb_app_pwm_duty(b, 18, 77);                     /* 7.52 % of 20 ms = 1.504 ms: centre */
    CHECK(has(json_of(b, "s"), "\"angle\":90."));
    gb_board_free(b);
}

/* ------------------------------------------------------------- I2C parts */

static void test_bh1750(void)
{
    g_test = "bh1750";
    gb_board_t *b = board("bh1750 name=l addr=0x23 lux=1000\n");
    uint8_t rx[2], op;
    CHECK(gb_app_i2c(b, 1, 0x23, NULL, 0, rx, 2) == 0 && rx[0] == 0 && rx[1] == 0);    /* powered down */
    op = 0x10;                                      /* continuous H-resolution: 1.2 counts per lux */
    gb_app_i2c(b, 1, 0x23, &op, 1, rx, 2);
    CHECK((rx[0] << 8 | rx[1]) == 1200);
    op = 0x11;                                      /* H-resolution mode 2: 2.4 counts per lux */
    gb_app_i2c(b, 1, 0x23, &op, 1, rx, 2);
    CHECK((rx[0] << 8 | rx[1]) == 2400);
    op = 0x99;
    CHECK(gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0) == -1);   /* not an opcode */
    /* Measurement time 254 (0x47 then 0x7E): sensitivity times 254/69,
     * 0.11 lx per count in H-resolution mode 2 (datasheet page 11). */
    op = 0x47;
    CHECK(gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0) == 0);
    op = 0x7E;
    CHECK(gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0) == 0);
    op = 0x21;
    gb_app_i2c(b, 1, 0x23, &op, 1, rx, 2);
    CHECK((rx[0] << 8 | rx[1]) == 8835);            /* 1000 * 1.2 * 2 * 254 / 69 */
    op = 0x40;                                      /* measurement time 31, the minimum */
    gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0);
    op = 0x7F;
    gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0);
    op = 0x20;
    gb_app_i2c(b, 1, 0x23, &op, 1, rx, 2);
    CHECK((rx[0] << 8 | rx[1]) == 539);             /* 1000 * 1.2 * 31 / 69 */
    gb_board_free(b);
}

static void test_sht3x(void)
{
    g_test = "sht3x";
    /* Datasheet section 4.12: CRC of 0xBEEF is 0x92. */
    CHECK(gb_crc8_sht((const uint8_t[]){ 0xBE, 0xEF }, 2) == 0x92);
    gb_board_t *b = board("sht3x name=c addr=0x44 temp=25 humidity=50\n");
    uint8_t rx[6];
    CHECK(gb_app_i2c(b, 1, 0x44, NULL, 0, rx, 6) == -1);    /* nothing measured yet: NACK */
    CHECK(gb_app_i2c(b, 1, 0x44, (const uint8_t[]){ 0x2C, 0x06 }, 2, NULL, 0) == 0);
    CHECK(gb_app_i2c(b, 1, 0x44, NULL, 0, rx, 6) == 0);
    double t = -45.0 + 175.0 * (rx[0] << 8 | rx[1]) / 65535.0;
    double h = 100.0 * (rx[3] << 8 | rx[4]) / 65535.0;
    CHECK_NEAR(t, 25.0, 0.01);
    CHECK_NEAR(h, 50.0, 0.01);
    CHECK(rx[2] == gb_crc8_sht(rx, 2) && rx[5] == gb_crc8_sht(rx + 3, 2));
    CHECK(gb_app_i2c(b, 1, 0x44, NULL, 0, rx, 6) == -1);    /* single shot: one result only */
    gb_board_free(b);
}

static void test_pcf8591_previous_conversion(void)
{
    g_test = "pcf8591";
    gb_board_t *b = board("pcf8591 name=a addr=0x48 ain0=11 ain1=22 ain2=33 ain3=44\n");
    uint8_t rx[4], ctl = 0x41;
    gb_app_i2c(b, 1, 0x48, &ctl, 1, rx, 1);
    CHECK(rx[0] == 0x80);                           /* first byte after power-on */
    gb_app_i2c(b, 1, 0x48, &ctl, 1, rx, 1);
    CHECK(rx[0] == 22);                             /* now the channel-1 conversion */
    ctl = 0x44;                                     /* auto-increment from channel 0 */
    gb_app_i2c(b, 1, 0x48, &ctl, 1, rx, 4);
    CHECK(rx[0] == 22 && rx[1] == 11 && rx[2] == 22 && rx[3] == 33);
    gb_board_free(b);
}

static void lcd_nibble(gb_board_t *b, uint8_t nib, int rs)
{
    uint8_t v = (uint8_t)(nib << 4 | 0x08 | (rs ? 1 : 0));
    uint8_t seq[3] = { v, v | 0x04, v };            /* E low, E high, E low */
    gb_app_i2c(b, 1, 0x27, seq, 3, NULL, 0);
}

static void lcd_byte(gb_board_t *b, uint8_t v, int rs) { lcd_nibble(b, v >> 4, rs); lcd_nibble(b, v & 0x0F, rs); }

static void test_lcd1602(void)
{
    g_test = "lcd1602";
    gb_board_t *b = board("lcd1602 name=d addr=0x27\n");
    gb_app_i2c(b, 1, 0x27, (const uint8_t[]){ 0x08 }, 1, NULL, 0);
    /* HD44780 datasheet figure 24: initialising by instruction, 4-bit. */
    lcd_nibble(b, 0x3, 0); lcd_nibble(b, 0x3, 0); lcd_nibble(b, 0x3, 0); lcd_nibble(b, 0x2, 0);
    lcd_byte(b, 0x28, 0);       /* two lines */
    lcd_byte(b, 0x0C, 0);       /* display on */
    lcd_byte(b, 0x01, 0);       /* clear */
    lcd_byte(b, 0x80, 0);       /* line 1, column 0 */
    lcd_byte(b, 'Q', 1); lcd_byte(b, 'N', 1); lcd_byte(b, 'X', 1);
    lcd_byte(b, 0xC0 | 2, 0);   /* line 2, column 2 */
    lcd_byte(b, '8', 1);
    char l0[17], l1[17];
    gb_lcd_line(gb_part_find(b, "d"), 0, l0);
    gb_lcd_line(gb_part_find(b, "d"), 1, l1);
    CHECK(!strcmp(l0, "QNX             "));
    CHECK(!strcmp(l1, "  8             "));
    CHECK(has(json_of(b, "d"), "\"backlight\":true"));
    gb_board_free(b);
}

static void test_bno055(void)
{
    g_test = "bno055";
    gb_board_t *b = board("bno055 name=i addr=0x28\n");
    uint8_t rx[8], reg = 0x00;
    gb_app_i2c(b, 1, 0x28, &reg, 1, rx, 1);
    CHECK(rx[0] == 0xA0);
    gb_part_set(b, "i", "heading", 45);
    reg = 0x1A;
    gb_app_i2c(b, 1, 0x28, &reg, 1, rx, 2);
    CHECK(rx[0] == 0 && rx[1] == 0);                /* config mode: no fusion data */
    gb_app_i2c(b, 1, 0x28, (const uint8_t[]){ 0x3D, 0x0C }, 2, NULL, 0);    /* NDOF */
    gb_app_i2c(b, 1, 0x28, &reg, 1, rx, 2);
    CHECK((int16_t)(rx[0] | rx[1] << 8) == 45 * 16);    /* 16 LSB per degree */
    reg = 0x2E;                                     /* gravity vector, level: (0, 0, 9.81) */
    gb_app_i2c(b, 1, 0x28, &reg, 1, rx, 6);
    CHECK_NEAR((int16_t)(rx[4] | rx[5] << 8) / 100.0, 9.81, 0.01);
    gb_board_free(b);
}

static void test_icm20948(void)
{
    g_test = "icm20948";
    gb_board_t *b = board("icm20948 name=i addr=0x69\n");
    uint8_t rx[6], reg = 0x00;
    gb_app_i2c(b, 1, 0x69, &reg, 1, rx, 1);
    CHECK(rx[0] == 0xEA);
    reg = 0x2D;
    gb_app_i2c(b, 1, 0x69, &reg, 1, rx, 6);
    CHECK(rx[4] == 0 && rx[5] == 0);                /* asleep after reset */
    gb_app_i2c(b, 1, 0x69, (const uint8_t[]){ 0x06, 0x01 }, 2, NULL, 0);    /* wake */
    gb_app_i2c(b, 1, 0x69, &reg, 1, rx, 6);
    CHECK((int16_t)(rx[4] << 8 | rx[5]) == 16384);  /* 1 g on Z at +/-2 g full scale */
    gb_app_i2c(b, 1, 0x69, (const uint8_t[]){ 0x7F, 0x20 }, 2, NULL, 0);    /* bank 2 */
    reg = 0x00;
    gb_app_i2c(b, 1, 0x69, &reg, 1, rx, 1);
    CHECK(rx[0] != 0xEA);                           /* WHO_AM_I lives in bank 0 only */
    gb_board_free(b);
}

/* ------------------------------------------------------------- SPI parts */

static void test_mcp3008_bit_positions(void)
{
    g_test = "mcp3008";
    gb_board_t *b = board("mcp3008 name=j spi=0.0\n");
    gb_part_set(b, "j", "ch3", 0x2A5);
    /* Datasheet figure 6-1: 0x01, then (single | channel) << 4, then a don't-care byte. */
    uint8_t buf[3] = { 0x01, (uint8_t)((0x08 | 3) << 4), 0x00 };
    gb_app_spi(b, 0, 0, buf, 3);
    CHECK(((buf[1] & 0x03) << 8 | buf[2]) == 0x2A5);
    CHECK((buf[1] & 0x04) == 0);                    /* the null bit */
    gb_board_free(b);
}

static void test_max7219(void)
{
    g_test = "max7219";
    gb_board_t *b = board("max7219 name=m spi=0.0\n");
    uint8_t f[2];
    f[0] = 0x01; f[1] = 0xAA; gb_app_spi(b, 0, 0, f, 2);
    CHECK(has(json_of(b, "m"), "\"on\":false"));    /* still in shutdown */
    f[0] = 0x0B; f[1] = 0x07; gb_app_spi(b, 0, 0, f, 2);
    f[0] = 0x0C; f[1] = 0x01; gb_app_spi(b, 0, 0, f, 2);
    CHECK(has(json_of(b, "m"), "\"rows\":[170,0,0,0,0,0,0,0]"));
    gb_board_free(b);
}

static void test_ws281x_decode(void)
{
    g_test = "ws281x";
    gb_board_t *b = board("ws281x name=s spi=0.0 count=2 order=grb\n");
    uint8_t buf[44 + 48 + 8];
    memset(buf, 0, sizeof buf);
    const uint8_t wire[6] = { 0x10, 0xFF, 0x00, 0x00, 0x00, 0x80 };     /* LED0 G,R,B then LED1 G,R,B */
    for (int i = 0; i < 6; i++)
        for (int bit = 0; bit < 8; bit++) buf[44 + i * 8 + bit] = wire[i] >> (7 - bit) & 1 ? 0xFC : 0xC0;
    gb_app_spi(b, 0, 0, buf, sizeof buf);
    CHECK(has(json_of(b, "s"), "\"leds\":[16715776,128]"));     /* 0xFF1000 and 0x000080 */
    gb_board_free(b);
}

/* A controller with a FIFO (src/bsp/spi.c) sends a transfer in pieces while
 * chip select stays down. */
static void test_spi_pieces(void)
{
    g_test = "spi pieces";
    gb_board_t *b = board("mcp3008 name=j spi=0.0\nmax7219 name=m spi=0.1\n");
    gb_part_set(b, "j", "ch3", 0x2A5);
    /* An MCP3008 read moved in two pieces gets the reply it gets in one. */
    uint8_t p1[1] = { 0x01 }, p2[2] = { (uint8_t)((0x08 | 3) << 4), 0x00 }, none[1];
    CHECK(gb_app_spi_piece(b, 0, 0, p1, 1, 1, 0) == 0 && p1[0] == 0);
    CHECK(gb_app_spi_piece(b, 0, 0, p2, 2, 1, 0) == 0 && ((p2[0] & 0x03) << 8 | p2[1]) == 0x2A5);
    CHECK(gb_app_spi_piece(b, 0, 0, none, 0, 0, 0) == 0);          /* chip select rises */
    /* A MAX7219 write in two pieces latches when chip select rises, not before. */
    uint8_t on[2] = { 0x0C, 0x01 }, reg[1] = { 0x01 }, val[1] = { 0x81 };
    gb_app_spi(b, 0, 1, on, 2);
    gb_app_spi_piece(b, 0, 1, reg, 1, 1, 0);
    CHECK(has(json_of(b, "m"), "\"rows\":[0,0,0,0,0,0,0,0]"));
    gb_app_spi_piece(b, 0, 1, val, 1, 0, 0);
    CHECK(has(json_of(b, "m"), "\"rows\":[129,0,0,0,0,0,0,0]"));
    /* The clock the controller used is logged and checked against the part's rating. */
    uint8_t rd[3] = { 0x01, 0x80, 0x00 };
    gb_app_spi_piece(b, 0, 0, rd, 3, 0, 10000000);
    gb_buf_t log;
    gb_buf_init(&log);
    gb_log_json(b, 0, &log);
    CHECK(has(log.data, "j at 10 MHz: tx [01 80 00]"));
    CHECK(has(log.data, "faster than the part is rated for (3.6 MHz)"));
    gb_buf_free(&log);
    gb_board_free(b);
}

void gb_rover_step(gb_part_t *p, double dt);

static void test_rover_closed_loop(void)
{
    g_test = "rover";
    gb_board_t *b = board("drv8833 name=m en=18 ain1=10 ain2=9 bin1=8 bin2=11\n"
                          "hcsr04 name=s trig=13 echo=25\nbno055 name=i addr=0x28\n"
                          "rover name=r motors=m sonar=s imu=i boxes=0 x=1 y=1 speed=0.5\n");
    gb_part_t *r = gb_part_find(b, "r");
    gb_rover_step(r, 0.0);
    CHECK(has(json_of(b, "s"), "\"distance\":191.0"));        /* 3 m arena: 2 m ahead minus 9 cm radius */
    /* Both wheels forward at full duty (left motor mirrored): 0.5 m/s straight. */
    for (int pin = 8; pin <= 11; pin++) gb_app_set_func(b, pin, GB_FUNC_OUT);
    gb_app_set_func(b, 18, GB_FUNC_OUT);
    gb_app_write(b, 18, 1); gb_app_write(b, 10, 1); gb_app_write(b, 11, 1);
    for (int i = 0; i < 50; i++) gb_rover_step(r, 0.02);
    CHECK(has(json_of(b, "r"), "\"x\":1.500,\"y\":1.000"));
    CHECK(has(json_of(b, "s"), "\"distance\":141.0"));
    /* Spin on the spot: right forward, left backward. Heading changes, position does not. */
    gb_app_write(b, 11, 0); gb_app_write(b, 8, 1);
    for (int i = 0; i < 10; i++) gb_rover_step(r, 0.02);
    CHECK(has(json_of(b, "r"), "\"x\":1.500,\"y\":1.000"));
    CHECK(!has(json_of(b, "i"), "\"heading\":0.00"));
    /* Drive into a wall: the robot stops at it and one collision is counted. */
    gb_part_set(b, "r", "heading", 0);
    gb_app_write(b, 8, 0); gb_app_write(b, 11, 1);
    for (int i = 0; i < 300; i++) gb_rover_step(r, 0.02);
    CHECK(has(json_of(b, "r"), "\"collisions\":1"));
    CHECK(has(json_of(b, "s"), "\"distance\":0.0") || has(json_of(b, "s"), "\"distance\":0."));
    gb_board_free(b);
}

static void test_declarative_chips(void)
{
    g_test = "chip";
    gb_set_chip_dir("chips");
    gb_board_t *b = board("chip name=t addr=0x18 def=mcp9808\n"
                          "chip name=p addr=0x68 def=mpu6050\n"
                          "chip name=w addr=0x40 def=ina219\n");
    uint8_t rx[16], reg;
    /* MCP9808 datasheet 5.1.3.1: +25 C reads 0x0190 (400 counts of 0.0625 C). */
    reg = 0x05; gb_app_i2c(b, 1, 0x18, &reg, 1, rx, 2);
    CHECK(rx[0] == 0x01 && rx[1] == 0x90);
    gb_part_set(b, "t", "temp", -0.0625);           /* two's complement, 13 bits */
    gb_app_i2c(b, 1, 0x18, &reg, 1, rx, 2);
    CHECK(rx[0] == 0x1F && rx[1] == 0xFF);
    gb_part_set(b, "t", "temp", 125);
    gb_app_i2c(b, 1, 0x18, &reg, 1, rx, 2);
    CHECK(rx[0] == 0x07 && rx[1] == 0xD0);
    reg = 0x06; gb_app_i2c(b, 1, 0x18, &reg, 1, rx, 2);     /* manufacturer id */
    CHECK(rx[0] == 0x00 && rx[1] == 0x54);
    uint8_t wr[3] = { 0x06, 0xAA, 0xBB };           /* read-only: write is ignored */
    gb_app_i2c(b, 1, 0x18, wr, 3, NULL, 0);
    gb_app_i2c(b, 1, 0x18, &reg, 1, rx, 2);
    CHECK(rx[1] == 0x54);
    wr[0] = 0x01;                                   /* config is writable */
    gb_app_i2c(b, 1, 0x18, wr, 3, NULL, 0);
    reg = 0x01; gb_app_i2c(b, 1, 0x18, &reg, 1, rx, 2);
    CHECK(rx[0] == 0xAA && rx[1] == 0xBB);
    /* MPU-6050: WHO_AM_I, then a burst read across accel X, Y, Z. */
    reg = 0x75; gb_app_i2c(b, 1, 0x68, &reg, 1, rx, 1);
    CHECK(rx[0] == 0x68);
    gb_part_set(b, "p", "ax", 0.5);
    reg = 0x3B; gb_app_i2c(b, 1, 0x68, &reg, 1, rx, 6);
    CHECK((int16_t)(rx[0] << 8 | rx[1]) == 8192 && (int16_t)(rx[4] << 8 | rx[5]) == 16384);
    /* INA219 bus voltage 5 V = 1250 counts of 4 mV in bits 15:3. */
    reg = 0x02; gb_app_i2c(b, 1, 0x40, &reg, 1, rx, 2);
    CHECK((rx[0] << 8 | rx[1]) == (1250 << 3));
    CHECK(gb_part_set(b, "t", "nokey", 1) == -1);
    gb_board_free(b);
    /* A broken chip file is rejected with a message, not a crash. */
    char err[160];
    gb_board_t *e = gb_board_new();
    CHECK(gb_board_load_text(e, "chip name=x addr=0x10 def=does_not_exist\n", err, sizeof err) == -1);
    CHECK(gb_board_load_text(e, "chip name=y addr=0x10 def=../etc/passwd\n", err, sizeof err) == -1);
    gb_board_free(e);
}

static void test_relay(void)
{
    g_test = "relay";
    gb_board_t *b = board("relay name=r pin=17 load=magnet\nrelay name=lo pin=18 active=low\n");
    CHECK(has(json_of(b, "r"), "\"on\":false"));
    gb_app_set_func(b, 17, GB_FUNC_OUT);
    gb_app_write(b, 17, 1);
    CHECK(has(json_of(b, "r"), "\"on\":true,\"activations\":1"));
    gb_app_write(b, 17, 0);
    gb_app_write(b, 17, 1);
    CHECK(has(json_of(b, "r"), "\"activations\":2"));
    /* A low-triggered module is energized by a low output. */
    gb_app_set_func(b, 18, GB_FUNC_OUT);
    gb_app_write(b, 18, 1);
    gb_app_write(b, 18, 0);
    CHECK(has(json_of(b, "lo"), "\"on\":true"));
    gb_board_free(b);
}

static unsigned popcount8(unsigned v) { unsigned n = 0; for (; v; v &= v - 1) n++; return n; }

static unsigned bh1750_read(gb_board_t *b)
{
    uint8_t rx[2] = {0, 0};
    if (gb_app_i2c(b, 1, 0x23, NULL, 0, rx, 2)) return 0xFFFFFFFFu;
    return (unsigned)(rx[0] << 8 | rx[1]);
}

static void test_faults(void)
{
    g_test = "faults";
    CHECK(gb_fault_parse("bitflip") == GB_FAULT_BITFLIP && gb_fault_parse("unplug") == GB_FAULT_UNPLUGGED);
    CHECK(gb_fault_parse("4") == GB_FAULT_STUCK && gb_fault_parse("melted") == -1 && gb_fault_parse("9") == -1);

    gb_board_t *b = board("bh1750 name=l addr=0x23 lux=1000\n");
    uint8_t op = 0x10;
    gb_app_i2c(b, 1, 0x23, &op, 1, NULL, 0);        /* continuous H-resolution, as the sample does */
    CHECK(bh1750_read(b) == 1200);

    /* nack: at rate 1 every transfer fails, at rate 0 none does. */
    gb_part_set(b, "l", "fault_rate", 1);
    CHECK(gb_part_set(b, "l", "fault", GB_FAULT_NACK) == 0);
    CHECK(bh1750_read(b) == 0xFFFFFFFFu && bh1750_read(b) == 0xFFFFFFFFu);
    gb_part_set(b, "l", "fault_rate", 0);
    CHECK(bh1750_read(b) == 1200);
    CHECK(gb_part_set(b, "l", "fault_rate", 1.5) == -1);

    /* bitflip: exactly one bit differs from the true reading. */
    gb_part_set(b, "l", "fault_rate", 1);
    gb_part_set(b, "l", "fault", GB_FAULT_BITFLIP);
    for (int i = 0; i < 20; i++) {
        unsigned v = bh1750_read(b);
        CHECK(popcount8((v ^ 1200) & 0xFF) + popcount8((v ^ 1200) >> 8) == 1);
    }

    /* stuck: the value read when the fault was set comes back after the light changes. */
    gb_part_set(b, "l", "fault", GB_FAULT_STUCK);
    CHECK(bh1750_read(b) == 1200);
    gb_part_set(b, "l", "lux", 2000);
    CHECK(bh1750_read(b) == 1200 && bh1750_read(b) == 1200);
    gb_part_set(b, "l", "fault", GB_FAULT_NONE);
    CHECK(bh1750_read(b) == 2400);
    CHECK(gb_part_find(b, "l")->fx.injected > 20);
    CHECK(has(json_of(b, "l"), "\"fault_name\":\"none\""));
    gb_board_free(b);

    /* Same seed, same faults: a campaign can be repeated exactly. */
    unsigned seq[2][8];
    for (int run = 0; run < 2; run++) {
        gb_board_t *r = board("bh1750 name=l addr=0x23 lux=1000 fault=bitflip fault_rate=0.5\n");
        gb_part_set(r, "l", "fault_seed", 42);
        gb_app_i2c(r, 1, 0x23, &op, 1, NULL, 0);
        for (int i = 0; i < 8; i++) seq[run][i] = bh1750_read(r);
        gb_board_free(r);
    }
    CHECK(!memcmp(seq[0], seq[1], sizeof seq[0]));

    /* SHT3x: CRC-8 catches every single-bit error, so a program that checks it never prints a corrupted value. */
    gb_board_t *s = board("sht3x name=c addr=0x44 temp=25 humidity=50 fault=bitflip fault_rate=1\n");
    for (int i = 0; i < 50; i++) {
        uint8_t rx[6];
        gb_app_i2c(s, 1, 0x44, (const uint8_t[]){ 0x2C, 0x06 }, 2, NULL, 0);
        CHECK(gb_app_i2c(s, 1, 0x44, NULL, 0, rx, 6) == 0);
        CHECK(rx[2] != gb_crc8_sht(rx, 2) || rx[5] != gb_crc8_sht(rx + 3, 2));
    }
    gb_board_free(s);

    /* SPI has no acknowledge: a loose wire reads as 0xFF and the transfer "succeeds". */
    gb_board_t *j = board("mcp3008 name=j spi=0.0 fault=nack fault_rate=1\n");
    uint8_t buf[3] = { 0x01, 0x80, 0x00 };
    CHECK(gb_app_spi(j, 0, 0, buf, 3) == 0 && buf[1] == 0xFF && buf[2] == 0xFF);
    gb_board_free(j);

    /* glitch: spurious edges on an input while active, none after it is cleared. */
    gb_board_t *g = board("button name=btn pin=20\n");
    gb_app_set_func(g, 20, GB_FUNC_IN);
    gb_app_set_pud(g, 20, GB_PUD_UP);
    g_edge_n = 0;
    gb_board_set_edge_hook(g, on_edge, NULL);
    gb_part_set(g, "btn", "fault_rate", 1);
    gb_part_set(g, "btn", "fault", GB_FAULT_GLITCH);
    for (uint64_t t = 0; t < 2000000000ULL; t += 1000000ULL) gb_run_timers(g, t);
    CHECK(g_edge_n >= 4);
    gb_part_set(g, "btn", "fault", GB_FAULT_NONE);
    int n = g_edge_n;
    CHECK(gb_app_read(g, 20) == 1);                 /* back to the pull-up level */
    for (uint64_t t = 2000000000ULL; t < 3000000000ULL; t += 1000000ULL) gb_run_timers(g, t);
    CHECK(g_edge_n == n);
    gb_board_free(g);

    char err[160];
    gb_board_t *e = gb_board_new();
    CHECK(gb_board_load_text(e, "bh1750 name=x addr=0x23 fault=melted\n", err, sizeof err) == -1 && has(err, "unknown fault"));
    gb_board_free(e);
}


/* ---------------------------------------------- PCA9685 and the motor HAT */

static int pca_wr(gb_board_t *b, int addr, const uint8_t *d, size_t n) { return gb_app_i2c(b, 1, addr, d, n, NULL, 0); }
static uint8_t pca_rd(gb_board_t *b, int addr, uint8_t reg)
{
    uint8_t v = 0xEE;
    gb_app_i2c(b, 1, addr, &reg, 1, &v, 1);
    return v;
}
static void pca_reg(gb_board_t *b, int addr, uint8_t reg, uint8_t v) { uint8_t d[2] = {reg, v}; pca_wr(b, addr, d, 2); }
static void pca_chan(gb_board_t *b, int addr, int c, int on, int off)
{
    uint8_t d[5] = {(uint8_t)(6 + 4 * c), (uint8_t)(on & 0xFF), (uint8_t)(on >> 8), (uint8_t)(off & 0xFF), (uint8_t)(off >> 8)};
    pca_wr(b, addr, d, 5);
}
/* The number after "key": in a part's JSON (the first one). */
static double json_num(const char *j, const char *key)
{
    char k[40];
    snprintf(k, sizeof k, "\"%s\":", key);
    const char *at = strstr(j, k);
    if (!at) return NAN;
    at += strlen(k);
    return strtod(*at == '[' ? at + 1 : at, NULL);
}
/* Wake the chip at a given PRE_SCALE with auto-increment on, as most drivers do. */
static void pca_start(gb_board_t *b, int addr, uint8_t prescale)
{
    pca_reg(b, addr, 0x00, 0x11);       /* sleep, so PRE_SCALE takes the write */
    pca_reg(b, addr, 0xFE, prescale);
    pca_reg(b, addr, 0x00, 0x21);       /* awake, auto-increment, ALLCALL */
}

static void test_pca9685_registers(void)
{
    g_test = "pca9685";
    gb_board_t *b = board("pca9685 name=pwm addr=0x40 servo=0\n");
    /* Power-up values (datasheet Table 5, 6, 7 and 8). */
    CHECK(pca_rd(b, 0x40, 0x00) == 0x11);
    CHECK(pca_rd(b, 0x40, 0x01) == 0x04);
    CHECK(pca_rd(b, 0x40, 0xFE) == 0x1E);
    CHECK(pca_rd(b, 0x40, 0x09) == 0x10);            /* LED0_OFF_H: full OFF */
    CHECK_NEAR(json_num(json_of(b, "pwm"), "freq"), 25e6 / (4096.0 * 31), 0.1);

    /* Awake without auto-increment: all four data bytes land in LED0_ON_L. */
    pca_reg(b, 0x40, 0x00, 0x01);
    pca_chan(b, 0x40, 0, 0x0123, 0x0345);
    CHECK(pca_rd(b, 0x40, 0x06) == 0x03);            /* the last byte written */
    CHECK(pca_rd(b, 0x40, 0x07) == 0x00 && pca_rd(b, 0x40, 0x08) == 0x00 && pca_rd(b, 0x40, 0x09) == 0x10);
    CHECK(json_num(json_of(b, "pwm"), "duty") == 0);

    /* PRE_SCALE is blocked while awake, accepted asleep, never below 3. */
    pca_reg(b, 0x40, 0xFE, 121);
    CHECK(pca_rd(b, 0x40, 0xFE) == 0x1E);
    pca_reg(b, 0x40, 0x00, 0x11);
    pca_reg(b, 0x40, 0xFE, 121);
    CHECK(pca_rd(b, 0x40, 0xFE) == 121);
    pca_reg(b, 0x40, 0xFE, 1);
    CHECK(pca_rd(b, 0x40, 0xFE) == 3);

    /* With auto-increment: ON = 500, OFF = 800 at 50 Hz is a 1.46 ms pulse. */
    pca_start(b, 0x40, 121);
    pca_chan(b, 0x40, 0, 500, 800);
    const char *j = json_of(b, "pwm");
    CHECK_NEAR(json_num(j, "freq"), 25e6 / (4096.0 * 122), 0.01);
    CHECK_NEAR(json_num(j, "pulse_us"), 300 / 4096.0 / (25e6 / (4096.0 * 122)) * 1e6, 1);
    CHECK_NEAR(json_num(j, "angle"), (300 / 4096.0 / (25e6 / (4096.0 * 122)) * 1e6 - 500) / 2000 * 180, 0.2);
    CHECK(has(j, "\"signal\":true"));
    /* OFF before ON wraps around the 4096-count period. */
    pca_chan(b, 0x40, 0, 900, 500);
    CHECK_NEAR(json_num(json_of(b, "pwm"), "duty"), (4096 - 400) / 4096.0, 1e-4);

    /* Full OFF beats full ON. */
    pca_chan(b, 0x40, 1, 0x1000, 0x1000);
    CHECK(pca_rd(b, 0x40, 0x0B) == 0x10 && pca_rd(b, 0x40, 0x0D) == 0x10);
    pca_chan(b, 0x40, 1, 0x1000, 0);
    j = json_of(b, "pwm");
    CHECK(has(j, "\"duty\":[0.9023,1.0000,"));

    /* ALL_LED registers load every channel and read as zero. */
    uint8_t all[5] = {0xFA, 0, 0, 0, 0x10};
    pca_wr(b, 0x40, all, 5);
    CHECK(pca_rd(b, 0x40, 0x09) == 0x10 && pca_rd(b, 0x40, 0x45) == 0x10);
    CHECK(pca_rd(b, 0x40, 0xFD) == 0);

    /* Auto-increment wraps from LED15_OFF_H to MODE1. */
    uint8_t wrap[4] = {0x44, 0xAA, 0xFF, 0x01};
    pca_wr(b, 0x40, wrap, 4);
    CHECK(pca_rd(b, 0x40, 0x44) == 0xAA && pca_rd(b, 0x40, 0x45) == 0x1F);   /* bits 7..5 reserved */
    CHECK(pca_rd(b, 0x40, 0x00) == 0x01);

    /* SWRST: the general call address with the byte 0x06 resets the chip;
     * any other general call byte is not acknowledged. A write of 0 to
     * register 0x06 at the chip's own address is just LED0_ON_L. */
    uint8_t not_reset[2] = {0x06, 0x00};
    pca_wr(b, 0x40, not_reset, 2);
    CHECK(pca_rd(b, 0x40, 0x00) == 0x01 && pca_rd(b, 0x40, 0x06) == 0x00);
    uint8_t swrst = 0x06, other = 0x05;
    CHECK(gb_app_i2c(b, 1, 0x00, &other, 1, NULL, 0) == -1);
    CHECK(gb_app_i2c(b, 1, 0x00, &swrst, 1, NULL, 0) == 0);
    CHECK(pca_rd(b, 0x40, 0x00) == 0x11 && pca_rd(b, 0x40, 0xFE) == 0x1E && pca_rd(b, 0x40, 0x45) == 0x10);
    gb_board_free(b);

    /* A servo with no valid pulse train stays where it is. */
    b = board("pca9685 name=pwm addr=0x41 servo=3\n");
    pca_reg(b, 0x41, 0x00, 0x01);                    /* awake at the default 200 Hz, auto-increment off */
    pca_chan(b, 0x41, 3, 500, 800);
    j = json_of(b, "pwm");
    CHECK(has(j, "\"signal\":false") && json_num(j, "angle") == 90);
    gb_board_free(b);
}

static void test_motorhat(void)
{
    g_test = "motorhat";
    char err[160];
    gb_board_t *e = gb_board_new();
    CHECK(gb_board_load_text(e, "motorhat name=h dc=1 stepper=1\n", err, sizeof err) == -1);
    gb_board_free(e);

    /* DC motor on M3: PWM on channel 2, IN1 on 4, IN2 on 3. */
    gb_board_t *b = board("motorhat name=hat addr=0x60 dc=3\n");
    pca_start(b, 0x60, 3);
    pca_chan(b, 0x60, 2, 0x1000, 0);                 /* enable fully on */
    pca_chan(b, 0x60, 4, 0, 1024);                   /* IN1 25 % */
    pca_chan(b, 0x60, 3, 0, 0x1000);                 /* IN2 off */
    const char *j = json_of(b, "hat");
    CHECK_NEAR(json_num(j, "speed"), 25.0, 0.05);
    CHECK(has(j, "\"state\":\"drive\""));
    pca_chan(b, 0x60, 4, 0, 0x1000);
    pca_chan(b, 0x60, 3, 0, 3072);
    CHECK_NEAR(json_num(json_of(b, "hat"), "speed"), -75.0, 0.05);
    pca_chan(b, 0x60, 4, 0x1000, 0);
    pca_chan(b, 0x60, 3, 0x1000, 0);
    CHECK(has(json_of(b, "hat"), "\"state\":\"brake\""));
    pca_chan(b, 0x60, 4, 0, 0x1000);
    pca_chan(b, 0x60, 3, 0, 0x1000);
    CHECK(has(json_of(b, "hat"), "\"state\":\"coast\""));
    gb_board_free(b);

    /* Stepper on port 1: coils in Adafruit's order AIN2 (9), BIN1 (11), AIN1 (10), BIN2 (12). */
    static const int coil_ch[4] = {9, 11, 10, 12};
    b = board("motorhat name=hat addr=0x60 stepper=1\n");
    pca_start(b, 0x60, 3);
    pca_chan(b, 0x60, 8, 0x1000, 0);
    pca_chan(b, 0x60, 13, 0x1000, 0);
    #define COILS(m) do { int m_ = (m); for (int k_ = 0; k_ < 4; k_++) pca_chan(b, 0x60, coil_ch[k_], m_ >> k_ & 1 ? 0x1000 : 0, m_ >> k_ & 1 ? 0 : 0x1000); } while (0)
    COILS(1);                                        /* home on AIN2 */
    for (int step = 1; step <= 8; step++) COILS(1 << (step % 4));    /* eight full steps forward */
    j = json_of(b, "hat");
    CHECK_NEAR(json_num(j, "steps"), 8, 1e-6);
    CHECK(json_num(j, "back") == 0 && json_num(j, "reversals") == 0);
    gb_part_set(b, "hat", "reset_counters", 1);
    /* Half steps backward, as a correct INTERLEAVE sequence: 0, -45, -90, -135, -180 degrees. */
    static const int back_half[4] = {0x9, 0x8, 0xC, 0x4};     /* {AIN2,BIN2} {BIN2} {AIN1,BIN2} {AIN1} */
    for (int i = 0; i < 4; i++) COILS(back_half[i]);
    j = json_of(b, "hat");
    CHECK_NEAR(json_num(j, "steps"), 6, 1e-6);
    CHECK(json_num(j, "fwd") == 0 && json_num(j, "reversals") == 0);
    /* A field that flips half a turn gives the rotor no direction: a stall. */
    COILS(0x1);                                      /* from {AIN1} straight to {AIN2} */
    CHECK(json_num(json_of(b, "hat"), "slips") == 1);
    gb_board_free(b);

    /* The pattern a truncating division picks for the first half step back
     * from the start ({AIN2,BIN1}, the forward half step) turns the rotor forward. */
    b = board("motorhat name=hat addr=0x60 stepper=1\n");
    pca_start(b, 0x60, 3);
    pca_chan(b, 0x60, 8, 0x1000, 0);
    pca_chan(b, 0x60, 13, 0x1000, 0);
    COILS(0x1);                                      /* home on AIN2 */
    COILS(0x3);                                      /* {AIN2,BIN1} where {AIN2,BIN2} was asked for */
    j = json_of(b, "hat");
    CHECK(json_num(j, "fwd") == 1 && json_num(j, "back") == 0);
    CHECK_NEAR(json_num(j, "steps"), 0.5, 1e-6);
    #undef COILS
    gb_board_free(b);
}

int main(void)
{
    static void (*const tests[])(void) = {
        test_pins_and_pulls, test_timers_fire_in_order, test_board_file_errors, test_i2c_addressing_and_unplug,
        test_led_and_pwm, test_keypad_matrix, test_hcsr04_echo_width, test_rotary_quadrature, test_servo_angle,
        test_bh1750, test_sht3x, test_pcf8591_previous_conversion, test_lcd1602, test_bno055, test_icm20948,
        test_mcp3008_bit_positions, test_max7219, test_ws281x_decode, test_spi_pieces, test_rover_closed_loop, test_declarative_chips, test_faults, test_relay,
        test_pca9685_registers, test_motorhat,
    };
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) tests[i]();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
