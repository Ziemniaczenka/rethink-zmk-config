/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/sys/util.h>

// Error numbers, 1-15 (docs/diagnostics.md). They are printed in the docs:
// add new ones at the end.
enum rethink_error {
    // The expander didn't answer at boot
    RETHINK_ERR_NO_ADAPTER = 1,
    // It answered at boot, then failed several transfers in a row
    RETHINK_ERR_ADAPTER_IO = 2,
    RETHINK_ERR_NO_STICK = 3,
    RETHINK_ERR_STICK_SELF_TEST = 4,
    // CONFIG_RETHINK_TRACKPOINT_GUARD
    RETHINK_ERR_STICK_RESET = 5,
    RETHINK_ERR_MATRIX_ROW = 6,
    // A fatal error, a stalled work queue or the watchdog ("ble log")
    RETHINK_ERR_CRASH = 7,
    // Ship mode before this start: CONFIG_RETHINK_RESET_LOOP_OFF
    RETHINK_ERR_RESET_LOOP = 8,
    // The nPM1300's charger error register isn't 0
    RETHINK_ERR_CHARGER = 9,
};

// The Control Board's LEDs (src/cb_leds.c, CONFIG_RETHINK_CB_LEDS)
#if IS_ENABLED(CONFIG_RETHINK_CB_LEDS)
// Error shown for a while (red, the number in binary on the white LEDs) or
// cleared; from any thread, also before the LEDs are up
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
