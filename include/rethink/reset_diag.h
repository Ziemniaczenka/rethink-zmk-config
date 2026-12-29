/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <zephyr/shell/shell.h>

// The last reset's cause as text. True if it was a crash or a hang.
bool rethink_reset_diag_cause(char *buf, size_t len);
// What was recorded before it, in one line. False if nothing was.
bool rethink_reset_diag_record(char *buf, size_t len);
// More about a recorded fatal error, a line each from 0. False past the last.
bool rethink_reset_diag_detail(int line, char *buf, size_t len);

// The last reset's cause and what the firmware recorded just before it (a
// fatal error or a stalled system work queue), for "ble log"
void rethink_reset_diag_print(const struct shell *sh);
