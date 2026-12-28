/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// The backlight's self-test: how high its duty cycle may go on this keyboard,
// and what each takes from the battery.
//
// No voltage of the backlight's supply reaches the nRF, so this goes by the
// battery's: its current (the nPM1300 measures it in steps of 1.1 mA) grows
// evenly with the duty cycle, about 5 mA per 1 % on an E580, for as long as
// BUCK1 and the boost converter keep up, and flattens once they don't. But the
// reading may flatten by itself: on the E580 at 50 mA from 12 % up, where a
// meter showed 76 mA at 15 % and 95 at 20. So that alone is no limit: up to the
// highest duty cycle now in use the test goes on, and then leaves it to the
// eye. The nPM1300 only measures the discharge current, so with USB plugged in the board
// runs from the battery meanwhile (rethink_pmic_run_from_battery); USB, and
// with it Studio, stays connected. Should that not work, it asks to unplug USB,
// runs then, and keeps the result until USB is back. The Control Board's white
// LEDs tell: the middle two while measuring (from the unlit reading on, so they
// don't count), all four pulsing when it is about the cable.
//
// The duty cycle goes up in steps of 2 %, about a second each, until the first
// of: the battery sags, BUCK1 nears its limit, the current is flat over the
// highest duty cycle now in use, 40 %. Suggested is where BUCK1 has a quarter
// left, or else four fifths of the last good step. It doesn't change the
// setting.

#include <errno.h>
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include <rethink/backlight.h>
#include <rethink/cb_leds.h>
#include <rethink/pmic.h>
#include <rethink/power.h>

LOG_MODULE_DECLARE(rethink_backlight, CONFIG_RETHINK_BACKLIGHT_LOG_LEVEL);

#define STEP RETHINK_BACKLIGHT_TEST_STEP
#define SETTLE_MS 300
// The nPM1300 measures a moment, and the converters draw in pulses: single
// readings are off by more than half. So as many as fit into this, unevenly
// spaced not to fall in step with anything: 200 or so.
#define WINDOW_MS 800
// USB off, charging stopped, the battery's voltage back from charging
#define SWITCH_MS 1000
// Whether it runs from the battery shows with the backlight on: unlit, the
// board may take less than the nPM1300 can measure, which then says 0
#define PROBE_DUTY 1000
// To unplug USB, and to plug it in again to see the result
#define UNPLUG_MS 60000
#define PLUG_IN_MS 120000

// Under START_MV, or without a battery, it doesn't start; it ends under STOP_MV
// or SAG_MV below the unlit value
#define START_MV 3600
#define STOP_MV 3500
#define SAG_MV 200

// The rise over two steps, in % of the greatest so far, below which the current
// counts as flat. Not judged under MIN_RISE_MA, lost in the noise, nor needed
// then. Not compared with the first steps', which read 0.
#define FLAT_PCT 40
#define MIN_RISE_MA 4
// Less than this at 10 %: no backlight connected
#define NO_LOAD_MA 2
#define NO_LOAD_STEP (10 / STEP - 1)

// BUCK1 may give 200 mA. Its output is estimated from the battery's side.
#define BUCK1_STOP_MA 150
#define BUCK1_MV 3300
#define BUCK1_EFFICIENCY_PCT 90

#define MARGIN_PCT 80

// Framework's battery (Control Board schematic)
#define BATTERY_MAH 1200
// Less than this it can't tell
#define MIN_HOURS_MA 10

static struct rethink_backlight_test test;
static K_MUTEX_DEFINE(lock);
static K_SEM_DEFINE(go, 0, 1);
static atomic_t stop;

struct reading {
    int ma;
    int mv;
};

// With the chip's readings, to find out why
static const char *not_discharging(const struct rethink_pmic_battery *b) {
    static char text[80];

    snprintk(text, sizeof(text), "Not running from the battery (current 0x%02x %u, USB 0x%02x)",
             b->ua_status, b->ua_raw, b->vbus);
    return text;
}

// The nPM1300's USB input is switched off (rethink_pmic_run_from_battery)
static bool usb_off;

// NULL, or why there is no reading. Some are marked invalid: a few tries.
static const char *read_battery(struct rethink_pmic_battery *b) {
    for (int i = 0; i < 5; i++) {
        if (rethink_pmic_battery(b, true)) {
            return "The power chip doesn't answer";
        }
        if (b->ua_valid && b->ua <= 0) {
            return (b->vbus & RETHINK_PMIC_VBUS_PRESENT) && !usb_off ? "USB was plugged in too soon"
                                                                     : NULL;
        }
        k_msleep(20);
    }
    return not_discharging(b);
}

// NULL, or why the test can't go on
static const char *measure(struct reading *r) {
    int64_t ua = 0;
    int32_t most = 0;
    int mv = 0;
    int n = 0;

    k_msleep(SETTLE_MS);
    for (int64_t end = k_uptime_get() + WINDOW_MS; k_uptime_get() < end; n++) {
        struct rethink_pmic_battery b;

        if (atomic_get(&stop)) {
            return "Stopped";
        }

        const char *why = read_battery(&b);

        if (why) {
            return why;
        }
        // At once, not on average
        if (b.mv < STOP_MV) {
            return "The battery is too low to go on: charge it for a full result";
        }
        ua -= b.ua;
        mv += b.mv;
        most = MAX(most, -b.ua);
        k_msleep(1 + n % 4);
    }
    if (!n) {
        return "Stopped";
    }
    r->ma = (ua / n + 500) / 1000;
    r->mv = mv / n;
    LOG_INF("Self-test: %d readings, %d mA on average, %d at most", n, r->ma, most / 1000);
    return NULL;
}

static const char *force_error(int err) {
    switch (err) {
    case -EACCES:
        return "Backlight locked: no backlit keyboard detected";
    case -EAGAIN:
        return "Backlight off for the low battery";
    default:
        return "Powering off";
    }
}

static int buck1_ma(const struct reading *r) {
    return r->ma * r->mv / 100 * BUCK1_EFFICIENCY_PCT / BUCK1_MV;
}

// The rise to step n over two steps against the greatest so far. The steps are
// written by this thread only.
static bool flat(int n, int ma, int best_rise) {
    return best_rise >= MIN_RISE_MA && (ma - test.steps[n - 2].ma) * 100 < best_rise * FLAT_PCT;
}

struct verdict {
    // The last step that worked, and what to use, in %; 0: nothing to say
    int good;
    int suggested;
    // The step from which the current was flat to the end, 0 if it wasn't
    int flat;
};

// Why it ended. The steps go to test.steps.
static const char *steps(struct verdict *v) {
    struct rethink_backlight_info info;
    struct reading unlit;
    int flat_from = 0;
    int buck1_before = 0;
    int best_rise = 0;

    rethink_backlight_info(&info);
    rethink_backlight_force(0);
    const char *why = measure(&unlit);

    if (why) {
        return why;
    }
    if (unlit.mv < START_MV) {
        return "Battery too low: charge it first";
    }
    k_mutex_lock(&lock, K_FOREVER);
    test.dark_ma = unlit.ma;
    test.dark_mv = unlit.mv;
    k_mutex_unlock(&lock);

    for (int n = 0; n < ARRAY_SIZE(test.steps); n++) {
        int duty = (n + 1) * STEP;
        int err = rethink_backlight_force(duty * 100);
        struct reading r;

        if (err) {
            return force_error(err);
        }
        why = measure(&r);
        if (why) {
            return why;
        }
        r.ma = MAX(r.ma - unlit.ma, 0);
        if (n > 2 && flat(n, r.ma, best_rise)) {
            // Once more, before it counts
            struct reading again;

            why = measure(&again);
            if (why) {
                return why;
            }
            r.ma = (r.ma + MAX(again.ma - unlit.ma, 0)) / 2;
        }
        LOG_INF("Self-test: %d %%, %d mA, %d mV", duty, r.ma, r.mv);

        k_mutex_lock(&lock, K_FOREVER);
        test.steps[n].duty = duty;
        test.steps[n].ma = r.ma;
        test.steps[n].mv = r.mv;
        test.count = n + 1;
        k_mutex_unlock(&lock);

        if (r.mv < unlit.mv - SAG_MV) {
            return "The battery's voltage sagged";
        }
        if (n >= 2) {
            if (n == NO_LOAD_STEP && r.ma < NO_LOAD_MA) {
                v->good = 0;
                return "No current: is the backlight's cable connected?";
            }
            v->good = duty;
            v->suggested = duty * MARGIN_PCT / 100;
            if (n == 2 || !flat(n, r.ma, best_rise)) {
                flat_from = 0;
            } else if (!flat_from) {
                flat_from = duty - STEP;
            }
            if (flat_from && duty >= MIN(info.max_duty, RETHINK_BACKLIGHT_TEST_LIMIT)) {
                v->flat = flat_from;
                return "The measured current stopped rising";
            }
            best_rise = MAX(best_rise, r.ma - test.steps[n - 2].ma);
        }

        int buck1 = buck1_ma(&r);

        if (IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_SUPPLY_BUCK1) && buck1 >= BUCK1_STOP_MA) {
            // Where it got there, between the last two steps
            v->suggested = duty - STEP + (BUCK1_STOP_MA - buck1_before) * STEP /
                                             (buck1 - buck1_before);
            return "Near the limit of the backlight's supply";
        }
        buck1_before = buck1;
    }
    return "All steps worked";
}

static bool usb_present(void) {
    struct rethink_pmic_battery b;

    return rethink_pmic_battery(&b, true) == 0 && (b.vbus & RETHINK_PMIC_VBUS_PRESENT);
}

static void set_unplug(bool on) {
    k_mutex_lock(&lock, K_FOREVER);
    test.unplug = on;
    k_mutex_unlock(&lock);
}

// rethink_wired_off_hold() is on
static bool held;

// The result is gone with the power: time to plug USB in again, unless the next
// test starts
static void wait_plugged_in(void) {
    rethink_cb_leds_task(RETHINK_LEDS_TASK_CABLE);
    for (int ms = 0; ms < PLUG_IN_MS && !usb_present() && k_sem_count_get(&go) == 0; ms += 200) {
        k_msleep(200);
    }
    // USB's own report comes a little after the voltage
    k_msleep(SWITCH_MS);
    rethink_wired_off_hold(false);
    held = false;
}

// NULL once USB is out
static const char *wait_unplugged(void) {
    // Or the keyboard would switch off in wired mode, which Studio needs
    rethink_wired_off_hold(true);
    held = true;
    set_unplug(true);
    rethink_cb_leds_task(RETHINK_LEDS_TASK_CABLE);

    bool out = false;

    for (int ms = 0; ms < UNPLUG_MS && !out && !atomic_get(&stop); ms += 200) {
        k_msleep(200);
        out = !usb_present();
    }
    set_unplug(false);
    rethink_cb_leds_task(RETHINK_LEDS_TASK_WORKING);
    if (!out) {
        return atomic_get(&stop) ? "Stopped" : "USB wasn't unplugged";
    }
    k_msleep(SWITCH_MS);
    return NULL;
}

// USB's power off, the board on battery. NULL if it worked; *why set if the test
// can't go on either way.
static const char *switch_over(const char **why) {
    struct rethink_pmic_battery b;

    if (rethink_pmic_run_from_battery(true)) {
        return "The power chip doesn't answer";
    }
    usb_off = true;
    k_msleep(SWITCH_MS);

    int err = rethink_backlight_force(PROBE_DUTY);

    if (err) {
        *why = force_error(err);
        return NULL;
    }
    k_msleep(SETTLE_MS);

    const char *failed = read_battery(&b);

    return failed ? failed : b.ua == 0 ? not_discharging(&b) : NULL;
}

static const char *run(struct verdict *v) {
    struct rethink_pmic_battery b;

    if (rethink_pmic_battery(&b, true)) {
        return "The power chip doesn't answer";
    }
    // Before USB goes off: without a battery that would cut the power
    if (b.mv < START_MV) {
        return "Battery too low, or none connected";
    }

    const char *why = NULL;

    if (b.vbus & RETHINK_PMIC_VBUS_PRESENT) {
        const char *failed = switch_over(&why);

        if (failed) {
            LOG_WRN("Self-test: USB power not switched off: %s", failed);
            k_mutex_lock(&lock, K_FOREVER);
            snprintk(test.usb_failed, sizeof(test.usb_failed), "%s", failed);
            k_mutex_unlock(&lock);
            rethink_backlight_force(-1);
            rethink_pmic_run_from_battery(false);
            usb_off = false;
            why = wait_unplugged();
        }
    }
    if (!why) {
        why = steps(v);
    }

    rethink_backlight_force(-1);
    rethink_pmic_run_from_battery(false);
    usb_off = false;
    return why;
}

static void test_thread(void *p1, void *p2, void *p3) {
    for (;;) {
        k_sem_take(&go, K_FOREVER);

        struct verdict v = {0};

        rethink_cb_leds_task(RETHINK_LEDS_TASK_WORKING);

        const char *why = run(&v);

        LOG_INF("Self-test: %s; good up to %d %%", why, v.good);
        k_mutex_lock(&lock, K_FOREVER);
        test.result = why;
        test.good = v.good;
        test.suggested = v.suggested;
        test.flat = v.flat;
        // A few steps cut short say nothing about the highest
        test.done = v.good > 0 && !atomic_get(&stop);
        test.running = false;
        k_mutex_unlock(&lock);

        if (held) {
            wait_plugged_in();
        }
        rethink_cb_leds_task(RETHINK_LEDS_TASK_NONE);
    }
}

K_THREAD_DEFINE(rethink_bl_test, 1536, test_thread, NULL, NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO,
                0, 0);

int rethink_backlight_test_start(void) {
    k_mutex_lock(&lock, K_FOREVER);
    bool running = test.running;

    if (!running) {
        test = (struct rethink_backlight_test){.running = true};
        atomic_clear(&stop);
        k_sem_give(&go);
    }
    k_mutex_unlock(&lock);
    return running ? -EALREADY : 0;
}

void rethink_backlight_test_stop(void) { atomic_set(&stop, 1); }

void rethink_backlight_test_get(struct rethink_backlight_test *t) {
    k_mutex_lock(&lock, K_FOREVER);
    *t = test;
    k_mutex_unlock(&lock);
}

void rethink_backlight_test_advice(const struct rethink_backlight_test *t, char *buf, size_t len) {
    if (t->flat) {
        snprintk(buf, len, "Look whether it gets brighter over %u %%; if not, %u %% is the highest",
                 t->flat, t->flat);
    } else {
        snprintk(buf, len, "Highest duty cycle %u %% (worked up to %u %%)", t->suggested, t->good);
    }
}

int rethink_backlight_test_hours(int ma) { return ma >= MIN_HOURS_MA ? BATTERY_MAH / ma : 0; }

static int key_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);

    if (ev && ev->state) {
        rethink_backlight_test_stop();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rethink_bl_test, key_listener);
ZMK_SUBSCRIPTION(rethink_bl_test, zmk_position_state_changed);
