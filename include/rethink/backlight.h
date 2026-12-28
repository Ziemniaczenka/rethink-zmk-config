/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/sys/util.h>

// Allow the backlight power chain without a detected backlit keyboard, until reboot
void rethink_backlight_unlock(void);

// Low battery (the battery check in src/power.c): the backlight goes off, ZMK's
// state too, and can't be switched on until called with false. It stays off
// then too, until the user switches it on.
void rethink_backlight_low_battery(bool low);

// Dims the backlight out and switches the power chain off for good, ignoring
// later brightness changes: for the power-off, before its quiet time, since
// switching BUCK1 off is an access to the nPM1300 (src/power.c)
void rethink_backlight_shutdown(void);

struct rethink_backlight_info {
    // Duty cycle now, in 0.01 %
    uint16_t duty;
    // The highest, what 100 % brightness is, in %
    uint8_t max_duty;
    bool unlocked;
    bool low_battery;
};

void rethink_backlight_info(struct rethink_backlight_info *info);

// A duty cycle in 0.01 % in place of the user's step, at once and also while
// unused, for the self-test; negative: back to the step. -EACCES if locked
// (no backlit keyboard detected) or without the boost converter, -EAGAIN for a
// low battery, -ESHUTDOWN when powering off.
int rethink_backlight_force(int duty);

// The self-test (src/backlight_test.c): raises the duty cycle in steps on
// battery power and measures what each takes from the battery
#define RETHINK_BACKLIGHT_TEST_STEP 2
#define RETHINK_BACKLIGHT_TEST_LIMIT 40

struct rethink_backlight_test {
    bool running;
    // Running, but it needs USB unplugged first
    bool unplug;
    // Why it couldn't run with USB plugged in; empty if it could
    char usb_failed[80];
    // It measured something: `suggested` is set
    bool done;
    // Why it ended; NULL if it never ran
    const char *result;
    // The board's own, with the backlight off. The steps' are without it.
    uint16_t dark_ma;
    uint16_t dark_mv;
    uint8_t count;
    struct {
        // Duty cycle in %, the backlight's share of the battery current, the
        // battery's voltage
        uint8_t duty;
        uint16_t ma;
        uint16_t mv;
    } steps[RETHINK_BACKLIGHT_TEST_LIMIT / RETHINK_BACKLIGHT_TEST_STEP];
    // The highest duty cycle that worked and what to use, in %
    uint8_t good;
    uint8_t suggested;
    // If not 0: the measured current was flat from this duty cycle to the end,
    // which may be the supply or the measuring; `suggested` says nothing then
    uint8_t flat;
};

// What to do with the result, once `done`
void rethink_backlight_test_advice(const struct rethink_backlight_test *t, char *buf, size_t len);

// Runs in its own thread, up to 30 s, or longer if it waits for USB to be
// unplugged; a key press ends it. -EALREADY while
// running.
int rethink_backlight_test_start(void);
void rethink_backlight_test_stop(void);
void rethink_backlight_test_get(struct rethink_backlight_test *t);
// Hours a full battery lasts at this current; 0 if it is too small to tell
int rethink_backlight_test_hours(int ma);
