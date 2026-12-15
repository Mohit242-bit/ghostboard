/*
 * Part registry. To add a part: write its gb_part_ops_t in src/parts and list
 * it here. See docs/adding-a-part.md.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <string.h>

extern const gb_part_ops_t gb_part_led, gb_part_rgbled, gb_part_relay, gb_part_button, gb_part_pir, gb_part_seg7, gb_part_seg7x4,
    gb_part_keypad, gb_part_rotary, gb_part_hcsr04, gb_part_servo, gb_part_drv8833;
extern const gb_part_ops_t gb_part_bh1750, gb_part_sht3x, gb_part_pcf8591, gb_part_lcd1602, gb_part_sn3218;
extern const gb_part_ops_t gb_part_max7219, gb_part_mcp3008, gb_part_ws281x;
extern const gb_part_ops_t gb_part_bno055, gb_part_icm20948, gb_part_rover, gb_part_chip;
extern const gb_part_ops_t gb_part_pca9685, gb_part_motorhat;

static const gb_part_ops_t *const all_parts[] = {
    &gb_part_led, &gb_part_rgbled, &gb_part_relay, &gb_part_button, &gb_part_pir, &gb_part_seg7, &gb_part_seg7x4,
    &gb_part_keypad, &gb_part_rotary, &gb_part_hcsr04, &gb_part_servo, &gb_part_drv8833,
    &gb_part_bh1750, &gb_part_sht3x, &gb_part_pcf8591, &gb_part_lcd1602, &gb_part_sn3218,
    &gb_part_max7219, &gb_part_mcp3008, &gb_part_ws281x,
    &gb_part_bno055, &gb_part_icm20948, &gb_part_rover, &gb_part_chip,
    &gb_part_pca9685, &gb_part_motorhat,
};

int gb_num_ops(void) { return (int)(sizeof all_parts / sizeof all_parts[0]); }
const gb_part_ops_t *gb_ops_at(int i) { return i >= 0 && i < gb_num_ops() ? all_parts[i] : NULL; }

const gb_part_ops_t *gb_find_ops(const char *type)
{
    for (int i = 0; i < gb_num_ops(); i++)
        if (!strcmp(all_parts[i]->type, type)) return all_parts[i];
    return NULL;
}
