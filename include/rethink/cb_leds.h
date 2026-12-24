/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

// The Control Board's LEDs (src/cb_leds.c, CONFIG_RETHINK_CB_LEDS)
#if IS_ENABLED(CONFIG_RETHINK_CB_LEDS)
// Error 1-15 shown (red, the number in binary on the white LEDs) or cleared
void rethink_cb_leds_error(uint8_t code, bool on);
// The battery level on the white LEDs for a few seconds
void rethink_cb_leds_show_battery(void);
// Each battery reading in mV (-1 for none): the low-battery warning
void rethink_cb_leds_battery_mv(int mv);
// Every LED off for good (power-off)
void rethink_cb_leds_off(void);
#else
static inline void rethink_cb_leds_error(uint8_t code, bool on) {}
static inline void rethink_cb_leds_show_battery(void) {}
static inline void rethink_cb_leds_battery_mv(int mv) {}
static inline void rethink_cb_leds_off(void) {}
#endif
