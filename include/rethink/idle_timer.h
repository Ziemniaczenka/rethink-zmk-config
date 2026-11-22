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
// mode switch) and wakes at the next input. One time on battery, another on USB
// power; 0 = never. USB plugged in or out counts as input. changed() runs on
// the system work queue.
struct rethink_idle_timer {
    uint32_t battery_ms;
    uint32_t usb_ms;
    void (*changed)(bool idle);

    // Private
    struct k_work_delayable check;
    struct k_work wake;
    atomic_t last_use;
    atomic_t idle;
    sys_snode_t node;
};

#define RETHINK_IDLE_TIMER_DEFINE(name, battery_ms_, usb_ms_, changed_)                            \
    static struct rethink_idle_timer name = {                                                      \
        .battery_ms = (battery_ms_), .usb_ms = (usb_ms_), .changed = (changed_)}

// Starts it awake; call once, from an init function after POST_KERNEL 40
void rethink_idle_timer_start(struct rethink_idle_timer *timer);
