/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <zephyr/toolchain.h>

// What the diagnostics page shows (diag_groups.c), for the subsystem that sends
// it (diag_subsystem.c)

struct diag_action {
    const char *name;
    const char *help;
    // Starts it and returns at once: NULL, or why not
    const char *(*run)(void);
    // NULL: always
    bool (*ready)(void);
};

struct diag_group {
    const char *key;
    const char *name;
    // Adds the rows with diag_row()
    void (*read)(void);
    const struct diag_action *actions;
    size_t action_count;
};

extern const struct diag_group diag_groups[];
extern const size_t diag_group_count;

bool diag_busy(void);

// Only from a group's read(). The name isn't copied, the value is.
void diag_row(const char *name, bool warning, const char *fmt, ...) __printf_like(3, 4);
