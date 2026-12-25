/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/slist.h>

// Goes idle after a time without input (keys, the stick, the buttons; not the
// mode switch) and wakes at the next input. USB plugged in or out counts as
// input. Both functions run on the system work queue.
struct rethink_idle_timer {
    // The time (ms) on battery or with USB power, 0 = never; asked for each time,
    // so it can be a setting
    uint32_t (*timeout_ms)(bool usb);
    void (*changed)(bool idle);

    // Private
    struct k_work_delayable check;
    struct k_work wake;
    atomic_t last_use;
    atomic_t idle;
    sys_snode_t node;
};

#define RETHINK_IDLE_TIMER_DEFINE(name, timeout_ms_, changed_)                                     \
    static struct rethink_idle_timer name = {.timeout_ms = (timeout_ms_), .changed = (changed_)}

// Starts it awake; call once, from an init function after POST_KERNEL 40
void rethink_idle_timer_start(struct rethink_idle_timer *timer);

// timeout_ms() has a new answer: awake, and the time starts afresh. Not needed
// for settings loaded at boot.
void rethink_idle_timer_restart(struct rethink_idle_timer *timer);
