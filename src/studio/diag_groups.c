/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// What Studio's diagnostics page shows and can start: the parts of the shell's
// commands ("pmic", "power stat", "ble conn", "ble log", "tp stat",
// "backlight") that help whoever uses the keyboard. Nothing here may harm it.
// Runs in Studio's RPC thread, one request at a time.

#include <stdlib.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zephyr/bluetooth/conn.h>
#include <zmk/ble.h>
#endif
#include <zmk/battery.h>
#include <zmk/endpoints.h>

#include <rethink/backlight.h>
#include <rethink/cb_leds.h>
#include <rethink/pmic.h>
#include <rethink/version.h>
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
#include <rethink/adapter.h>
#endif
#if IS_ENABLED(CONFIG_RETHINK_RESET_DIAG)
#include <rethink/reset_diag.h>
#endif
#if IS_ENABLED(CONFIG_RETHINK_TRACKPOINT)
#include <dt-bindings/rethink/trackpoint.h>
#include <rethink/trackpoint.h>
#endif

#include "diag.h"

// The keyboard

static void read_keyboard(void) {
    uint32_t s = k_uptime_get() / 1000;

    diag_row("Firmware", false, "%s, %s", RETHINK_VERSION, CONFIG_ZMK_KEYBOARD_NAME);
    diag_row("Running for", false, "%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60);
#if IS_ENABLED(CONFIG_RETHINK_RESET_DIAG)
    char buf[107];
    bool crash = rethink_reset_diag_cause(buf, sizeof(buf));

    diag_row("Last start", crash, "%s", buf);
    if (rethink_reset_diag_record(buf, sizeof(buf))) {
        diag_row("Recorded before it", true, "%s", buf);
        for (int i = 0; rethink_reset_diag_detail(i, buf, sizeof(buf)); i++) {
            diag_row(i ? "" : "Details", true, "%s", buf);
        }
    }
#endif
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
    diag_row("Adapter board", !rethink_adapter_ready(), "%s",
             rethink_adapter_ready() ? "found" : "not found");
#endif
#if IS_ENABLED(CONFIG_RETHINK_CB_LEDS)
    uint16_t errors = rethink_cb_leds_errors();

    for (int i = 1; i < 16; i++) {
        if (errors & BIT(i)) {
            diag_row("Error on the LEDs", true, "%d: %s", i, rethink_cb_leds_error_name(i));
        }
    }
#endif
}

#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
static const char *try_leds(void) {
    if (rethink_adapter_led_selftest()) {
        return "Adapter board not found";
    }
#if IS_ENABLED(CONFIG_RETHINK_CB_LEDS)
    rethink_cb_leds_anim(RETHINK_ANIM_START);
#endif
    return NULL;
}
#endif

static const struct diag_action keyboard_actions[] = {
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
    {.name = "Try the LEDs",
     .help = "The keyboard's LEDs one by one, then together, and a sweep over the Control "
             "Board's white ones.",
     .run = try_leds},
#endif
};

// Power

#if IS_ENABLED(CONFIG_RETHINK_PMIC) && IS_ENABLED(CONFIG_SENSOR)
static const char *charging(const struct rethink_pmic_battery *b) {
    if (!(b->vbus & RETHINK_PMIC_VBUS_PRESENT)) {
        return "no USB power";
    }
    if (b->vbus & RETHINK_PMIC_VBUS_SUSPENDED) {
        return "paused for the self-test";
    }
    if (b->charge & RETHINK_PMIC_CHARGE_COMPLETE) {
        return "full";
    }
    if (b->charge & RETHINK_PMIC_CHARGE_TRICKLE) {
        return "slowly, the battery is very low";
    }
    if (b->charge & RETHINK_PMIC_CHARGE_CC) {
        return "yes";
    }
    if (b->charge & RETHINK_PMIC_CHARGE_CV) {
        return "nearly full";
    }
    return "no";
}

static void read_power(void) {
    struct rethink_pmic_battery b;

    if (rethink_pmic_battery(&b, false)) {
        diag_row("Battery", true, "no reading");
        return;
    }

    // An unplugged battery reads about 0 V
    if (b.mv < 2000) {
        diag_row("Battery", true, "none");
    } else {
        diag_row("Battery", false, "%d %%, %d.%02d V", zmk_battery_state_of_charge(), b.mv / 1000,
                 b.mv % 1000 / 10);
        if (b.ua) {
            diag_row("Battery current", false, "%d mA %s", (abs(b.ua) + 500) / 1000,
                     b.ua < 0 ? "out" : "in");
        }
    }
    diag_row("Charging", false, "%s", charging(&b));
    if (b.error) {
        diag_row("Charger error", true, "0x%02x", b.error);
    }
    if (b.vbus & RETHINK_PMIC_VBUS_PRESENT) {
        bool high;
        int limit = rethink_pmic_usb_limit_ma(&high);

        diag_row("USB power", false, "%s, takes up to %d mA%s",
                 high ? "1.5 A or 3 A source" : "standard source", limit,
                 b.vbus & RETHINK_PMIC_VBUS_LIMITED ? ", all of it now" : "");
    }
}
#endif

// Bluetooth

#if IS_ENABLED(CONFIG_ZMK_BLE)
static void read_connection(struct bt_conn *conn, void *data) {
    static const char *const names[] = {"Profile 1", "Profile 2", "Profile 3", "Profile 4",
                                        "Profile 5"};
    int *count = data;
    struct bt_conn_info info;

    if (bt_conn_get_info(conn, &info) || info.state != BT_CONN_STATE_CONNECTED) {
        return;
    }
    (*count)++;

    int profile = zmk_ble_profile_index(info.le.dst);
    uint32_t us = info.le.interval_us;

    diag_row(profile >= 0 && profile < ARRAY_SIZE(names) ? names[profile] : "Not paired", false,
             "connected, up to %u reports a second (every %u.%02u ms), latency %u, timeout %u ms",
             1000000 / us, us / 1000, us % 1000 / 10, info.le.latency, info.le.timeout * 10);
}

static void read_bluetooth(void) {
    int count = 0;

    diag_row("Typing over", false, "%s",
             zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_USB   ? "USB"
             : zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_BLE ? "Bluetooth"
                                                                          : "nothing connected");
    diag_row("Selected profile", false, "%d", zmk_ble_active_profile_index() + 1);
    bt_conn_foreach(BT_CONN_TYPE_LE, read_connection, &count);
    if (!count) {
        diag_row("Connections", false, "none");
    }
}
#endif

// The pointing stick

#if IS_ENABLED(CONFIG_RETHINK_TRACKPOINT)
static void read_stick(void) {
    struct rethink_tp_stats s;
    enum rethink_tp_held held = rethink_tp_held();

    rethink_tp_stats_get(&s);
    diag_row("Stick", held == RETHINK_TP_HELD_GUARD, "%s",
             rethink_tp_pointing()             ? "on"
             : held == RETHINK_TP_HELD_WIRED   ? "off until USB or Bluetooth is there"
             : held == RETHINK_TP_HELD_GUARD   ? "left off: its last start reset the keyboard"
             : rethink_tp_powered()            ? "starting"
                                               : "off");
    if (rethink_tp_pointing()) {
        diag_row("Report rate", false, "%d/s, rate or settings changed %u times",
                 rethink_tp_rate_now(), s.rate_changes);
        // A silent stick looks like one nobody touches
        diag_row("Sends movement", !s.confirmed, "%s, switched on again %u times",
                 s.confirmed ? "yes, says the stick" : "the stick didn't say", s.stream_retries);
    }
    if (s.start_ms) {
        diag_row("Last start took", false, "%u ms", s.start_ms);
    }
    // Lost movement is what one notices; the rest the stick sends again
    diag_row("Movements", s.lost > s.packets / 1000, "%u, %u lost, %u sent again", s.packets,
             s.lost, s.resent);
    diag_row("Bytes with errors", false, "%u of %u",
             s.framing + s.parity + s.gaps + s.overruns, s.bytes);
    diag_row("Commands to it", false, "%u bytes, %u not taken, %u without an answer", s.tx_bytes,
             s.tx_timeouts + s.tx_nacks, s.unanswered);
}

static const char *recalibrate(void) {
    if (!rethink_tp_pointing()) {
        return "The stick is off";
    }
    rethink_tp_request(TP_RECAL);
    return NULL;
}

static const char *restart_stick(void) {
    // Carried out together, off first
    rethink_tp_request(TP_OFF);
    rethink_tp_request(TP_ON);
    return NULL;
}

static const struct diag_action stick_actions[] = {
    {.name = "Recalibrate",
     .help = "For a pointer that drifts. Leave the stick alone for a second.",
     .run = recalibrate,
     .ready = rethink_tp_pointing},
    {.name = "Restart", .help = "Power off and on.", .run = restart_stick},
};
#endif

// The backlight

#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT)
#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TEST)
static bool testing(void) {
    struct rethink_backlight_test t;

    rethink_backlight_test_get(&t);
    return t.running;
}

static bool not_testing(void) { return !testing(); }

static const char *start_test(void) {
    return rethink_backlight_test_start() ? "Running already" : NULL;
}

static const char *stop_test(void) {
    rethink_backlight_test_stop();
    return NULL;
}

static void read_test(void) {
    static const char *const names[] = {
#define NAME(i, _) "At " STRINGIFY(UTIL_X2(UTIL_INC(i))) " %"
        LISTIFY(20, NAME, (, ))};
    struct rethink_backlight_test t;

    BUILD_ASSERT(ARRAY_SIZE(names) == ARRAY_SIZE(t.steps));

    rethink_backlight_test_get(&t);
    if (t.unplug) {
        diag_row("Self-test", true,
                 "Unplug USB now. When all four white LEDs pulse again, plug it in and connect again.");
    } else if (t.running) {
        diag_row("Self-test", false, "running, leave the keyboard alone");
    } else if (t.result) {
        diag_row("Self-test", !t.done, "%s", t.result);
    }
    if (t.usb_failed[0]) {
        diag_row("With USB plugged in", false, "%s", t.usb_failed);
    }
    if (t.done) {
        char advice[96];

        rethink_backlight_test_advice(&t, advice, sizeof(advice));
        diag_row("Suggested", false, "%s", advice);
    }
    if (t.count) {
        diag_row("Dark", false, "%u mA for the keyboard itself, %u.%02u V", t.dark_ma,
                 t.dark_mv / 1000, t.dark_mv % 1000 / 10);
    }
    for (int i = 0; i < t.count; i++) {
        int hours = rethink_backlight_test_hours(t.steps[i].ma);
        int mv = t.steps[i].mv;

        if (hours) {
            diag_row(names[i], false, "%u mA, %u.%02u V, a full battery lasts %d h", t.steps[i].ma,
                     mv / 1000, mv % 1000 / 10, hours);
        } else {
            diag_row(names[i], false, "too little to measure, %u.%02u V", mv / 1000,
                     mv % 1000 / 10);
        }
    }
}
#endif

static void read_backlight(void) {
    struct rethink_backlight_info info;

    rethink_backlight_info(&info);
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
    enum rethink_bl_detect detect = rethink_adapter_bl_detect();

    diag_row("Backlit keyboard", false, "%s%s", rethink_bl_detect_name(detect),
             info.unlocked                   ? ", unlocked by hand"
             : detect != RETHINK_BL_PRESENT ? ", so the backlight stays off"
                                             : "");
#endif
    if (info.duty) {
        diag_row("Now", false, "on, duty cycle %u.%u %%", info.duty / 100, info.duty % 100 / 10);
    } else {
        diag_row("Now", info.low_battery, "%s", info.low_battery ? "off, low battery" : "off");
    }
#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TEST)
    read_test();
#endif
}

static const struct diag_action backlight_actions[] = {
#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TEST)
    {.name = "Run the self-test",
     .help = "Finds how bright this keyboard's backlight may go and what it takes from the "
             "battery, in up to 30 s. It gets very bright. Charging pauses; a key ends it.",
     .run = start_test,
     .ready = not_testing},
    {.name = "Stop", .run = stop_test, .ready = testing},
#endif
};
#endif

bool diag_busy(void) {
#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT) && IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TEST)
    return testing();
#else
    return false;
#endif
}

#define ACTIONS(_a) .actions = _a, .action_count = ARRAY_SIZE(_a)

const struct diag_group diag_groups[] = {
    {.key = "keyboard", .name = "Keyboard", .read = read_keyboard, ACTIONS(keyboard_actions)},
#if IS_ENABLED(CONFIG_RETHINK_PMIC) && IS_ENABLED(CONFIG_SENSOR)
    {.key = "power", .name = "Power", .read = read_power},
#endif
#if IS_ENABLED(CONFIG_ZMK_BLE)
    {.key = "bluetooth", .name = "Bluetooth", .read = read_bluetooth},
#endif
#if IS_ENABLED(CONFIG_RETHINK_TRACKPOINT)
    {.key = "tp", .name = "Pointing stick", .read = read_stick, ACTIONS(stick_actions)},
#endif
#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT)
    {.key = "backlight", .name = "Backlight", .read = read_backlight, ACTIONS(backlight_actions)},
#endif
};

const size_t diag_group_count = ARRAY_SIZE(diag_groups);
