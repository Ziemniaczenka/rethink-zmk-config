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

// Feedback to a key, a second or less ("leds anim" in the shell shows them)
enum rethink_anim {
    RETHINK_ANIM_NONE,
    // Until _ON (or _NONE); likewise _RECAL until _RECAL_OK or _FAILED
    RETHINK_ANIM_STICK_START,
    RETHINK_ANIM_STICK_ON,
    RETHINK_ANIM_STICK_OFF,
    RETHINK_ANIM_RECAL,
    RETHINK_ANIM_RECAL_OK,
    RETHINK_ANIM_RECAL_FAILED,
    // The middle button scrolls, or is a plain one
    RETHINK_ANIM_SCROLL,
    RETHINK_ANIM_PLAIN_MIDDLE,
    // Press-to-select
    RETHINK_ANIM_TAP_ON,
    RETHINK_ANIM_TAP_OFF,
    // The embedded keypad's layer (keypad-layer on &cbl)
    RETHINK_ANIM_KEYPAD_ON,
    RETHINK_ANIM_KEYPAD_OFF,
    // Not keys: switched on (then the battery level), off, USB plugged in (then
    // the battery level)
    RETHINK_ANIM_START,
    RETHINK_ANIM_OFF,
    RETHINK_ANIM_USB,
    // The keymap or the settings back to stock (src/pairing_button.c)
    RETHINK_ANIM_RESET,
    RETHINK_ANIM_COUNT,
};

// Something that takes a while, in place of everything else the LEDs show
enum rethink_leds_task {
    RETHINK_LEDS_TASK_NONE,
    // The middle two, steady: they don't disturb a current measurement
    RETHINK_LEDS_TASK_WORKING,
    // All four pulse: unplug USB, or plug it in
    RETHINK_LEDS_TASK_CABLE,
};

// The Control Board's LEDs (src/cb_leds.c, CONFIG_RETHINK_CB_LEDS)
#if IS_ENABLED(CONFIG_RETHINK_CB_LEDS)
// Error shown for a while (red, the number in binary on the white LEDs) or
// cleared; from any thread, also before the LEDs are up
void rethink_cb_leds_error(uint8_t code, bool on);
// The errors shown now, a bit for each number; their names
uint16_t rethink_cb_leds_errors(void);
const char *rethink_cb_leds_error_name(uint8_t code);
void rethink_cb_leds_anim(enum rethink_anim anim);
void rethink_cb_leds_task(enum rethink_leds_task task);
// A level (backlight) on the white LEDs as a bar, moving from one to another
void rethink_cb_leds_bar(int from_pct, int to_pct);
// The battery level on the white LEDs for a few seconds
void rethink_cb_leds_show_battery(void);
// Each battery reading in mV (-1 for none): the low-battery warning
void rethink_cb_leds_battery_mv(int mv);
// The switch-off animation, in the caller's thread (about 0.3 s); the LEDs
// show nothing after it
void rethink_cb_leds_farewell(void);
// Every LED off for good (power-off)
void rethink_cb_leds_off(void);
#else
static inline void rethink_cb_leds_error(uint8_t code, bool on) {}
static inline void rethink_cb_leds_anim(enum rethink_anim anim) {}
static inline void rethink_cb_leds_task(enum rethink_leds_task task) {}
static inline void rethink_cb_leds_bar(int from_pct, int to_pct) {}
static inline void rethink_cb_leds_show_battery(void) {}
static inline void rethink_cb_leds_battery_mv(int mv) {}
static inline void rethink_cb_leds_farewell(void) {}
static inline void rethink_cb_leds_off(void) {}
#endif
