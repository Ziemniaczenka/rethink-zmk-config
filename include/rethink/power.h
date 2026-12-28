/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>

#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

// What may wake the board besides USB power, which always does
#define RETHINK_WAKE_KEYS BIT(0)   // a key press: the matrix stays armed
#define RETHINK_WAKE_SWITCH BIT(1) // the mode switch moved from where it is
// The nPM1300's ship mode instead of System OFF: everything off, only USB
// wakes it (CONFIG_RETHINK_LOW_BATTERY_SHIP_MODE, else System OFF)
#define RETHINK_POWER_SHIP BIT(2)

// Switches the stick, the adapter, the backlight and the LEDs off and enters
// System OFF (or ship mode). Waking reboots the board.
FUNC_NORETURN void rethink_power_off(uint32_t wake);

// The start before this one on battery ended within its first seconds, so
// something may have pulled the supply down: a reason to leave the big loads off
bool rethink_power_cut_short(void);

// Wired mode without USB power: the board powers off shortly
// (src/wired_off.c, CONFIG_RETHINK_WIRED_OFF)
#if IS_ENABLED(CONFIG_RETHINK_WIRED_OFF)
bool rethink_wired_off_pending(void);

// Stays on in wired mode without USB for now, for a test that needs it
// unplugged
#if IS_ENABLED(CONFIG_RETHINK_WIRED_OFF)
void rethink_wired_off_hold(bool hold);
#else
static inline void rethink_wired_off_hold(bool hold) {}
#endif
#else
static inline bool rethink_wired_off_pending(void) { return false; }
#endif
