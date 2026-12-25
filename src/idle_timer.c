/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */
// Idle timers for what goes off when the keyboard is unused: the backlight
// and the lock LEDs. One input callback and one USB listener serve them all.
// Use is any input but the mode switch.

#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/slist.h>

#if IS_ENABLED(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif

#include <rethink/idle_timer.h>

#if IS_ENABLED(CONFIG_ZMK_USB)
#include <zmk/event_manager.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>
#endif

static sys_slist_t timers = SYS_SLIST_STATIC_INIT(&timers);
static struct k_spinlock lock;

static bool usb_powered(void) {
#if IS_ENABLED(CONFIG_ZMK_USB)
    return zmk_usb_is_powered();
#else
    return false;
#endif
}

static void check(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct rethink_idle_timer *t = CONTAINER_OF(dwork, struct rethink_idle_timer, check);
    uint32_t timeout = t->timeout_ms(usb_powered());

    // Never: a USB change or a new time checks again
    if (timeout == 0) {
        return;
    }

    uint32_t unused = k_uptime_get_32() - (uint32_t)atomic_get(&t->last_use);

    if (unused < timeout) {
        k_work_schedule(&t->check, K_MSEC(timeout - unused));
        return;
    }
    // Idle until the next input
    if (!atomic_set(&t->idle, 1)) {
        t->changed(true);
    }
}

static void wake(struct k_work *work) {
    struct rethink_idle_timer *t = CONTAINER_OF(work, struct rethink_idle_timer, wake);

    if (atomic_cas(&t->idle, 1, 0)) {
        t->changed(false);
    }
    // The time left, for the power source now
    k_work_reschedule(&t->check, K_NO_WAIT);
}

// all: wake every timer to check again, idle or not (a USB change)
static void note_use(bool all) {
    struct rethink_idle_timer *t;
    uint32_t now = k_uptime_get_32();
    k_spinlock_key_t key = k_spin_lock(&lock);

    SYS_SLIST_FOR_EACH_CONTAINER(&timers, t, node) {
        atomic_set(&t->last_use, now);
        if (all || atomic_get(&t->idle)) {
            k_work_submit(&t->wake);
        }
    }
    k_spin_unlock(&lock, key);
}

#if DT_NODE_EXISTS(DT_NODELABEL(protocol_switch))
#define SWITCH DT_NODELABEL(protocol_switch)

// Framework's gpio-keys entry for the mode switch. Moving it isn't use: to
// wired without USB it powers the board off, and the backlight shouldn't light
// up for that.
static bool mode_switch(const struct input_event *evt) {
    return evt->dev == DEVICE_DT_GET(DT_PARENT(SWITCH)) &&
           evt->code == DT_PROP(SWITCH, zephyr_code);
}
#else
static bool mode_switch(const struct input_event *evt) { return false; }
#endif

static void input_used(struct input_event *evt, void *user_data) {
    if (!mode_switch(evt)) {
        note_use(false);
    }
}

INPUT_CALLBACK_DEFINE(NULL, input_used, NULL);

#if IS_ENABLED(CONFIG_ZMK_USB)
static int usb_listener(const zmk_event_t *eh) {
    note_use(true);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rethink_idle_timer, usb_listener);
ZMK_SUBSCRIPTION(rethink_idle_timer, zmk_usb_conn_state_changed);
#endif

#if IS_ENABLED(CONFIG_SETTINGS)
// The saved settings may hold other times than the ones started with
static int settings_loaded(void) {
    note_use(true);
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rethink_idle_timer, "rethink_idle_timer", NULL, NULL,
                               settings_loaded, NULL);
#endif

void rethink_idle_timer_restart(struct rethink_idle_timer *t) {
    atomic_set(&t->last_use, k_uptime_get_32());
    k_work_submit(&t->wake);
}

void rethink_idle_timer_start(struct rethink_idle_timer *t) {
    k_work_init_delayable(&t->check, check);
    k_work_init(&t->wake, wake);
    atomic_set(&t->last_use, k_uptime_get_32());
    atomic_clear(&t->idle);

    k_spinlock_key_t key = k_spin_lock(&lock);

    sys_slist_append(&timers, &t->node);
    k_spin_unlock(&lock, key);

    k_work_schedule(&t->check, K_NO_WAIT);
}
