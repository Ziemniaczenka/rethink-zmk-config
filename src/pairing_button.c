/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/mfd/npm13xx.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/reboot.h>

#include <zmk/ble.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/matrix.h>
#include <zmk/usb.h>
#include <zmk/workqueue.h>

#include <rethink/cb_leds.h>
#include <rethink/settings.h>

#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT)
#include <rethink/backlight.h>
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

// Framework's gpio-keys entry for the pairing button (P3.10, active low)
#define BUTTON DT_NODELABEL(pairing_button)

#define TAP_WINDOW K_MSEC(CONFIG_RETHINK_PAIRING_BUTTON_TAP_WINDOW_MS)
#define HOLD_TIME K_MSEC(CONFIG_RETHINK_PAIRING_BUTTON_HOLD_MS)
#define RECOVERY_TIME                                                                              \
    K_MSEC(CONFIG_RETHINK_PAIRING_BUTTON_RECOVERY_MS - CONFIG_RETHINK_PAIRING_BUTTON_HOLD_MS)

BUILD_ASSERT(CONFIG_RETHINK_PAIRING_BUTTON_RECOVERY_MS == 0 ||
                 CONFIG_RETHINK_PAIRING_BUTTON_RECOVERY_MS > CONFIG_RETHINK_PAIRING_BUTTON_HOLD_MS,
             "The recovery hold must be longer than the clear hold");

// Held this long after USB power came, for the bootloader
#define USB_CHECK_TIME K_MSEC(300)

static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON, gpios);

static unsigned int taps;
static bool held;

// Profile actions are meaningless while the mode switch has Bluetooth off
static bool ble_on(const char *action) {
    if (!zmk_ble_is_enabled()) {
        LOG_INF("Pairing button: %s ignored, Bluetooth is off (mode switch)", action);
        return false;
    }

    return true;
}

// The factory MCUboot (Framework's daisy branch before c4a29622f1) only
// checks its button after a power-on or pin reset, so a soft reset boots the
// application again. A PMIC reset power-cycles the nRF instead.
#define PMIC DT_NODELABEL(npm1300)
#define USE_PMIC_RESET                                                                             \
    (IS_ENABLED(CONFIG_RETHINK_MCUBOOT_NEEDS_POWER_CYCLE) && DT_NODE_HAS_STATUS_OKAY(PMIC) &&      \
     IS_ENABLED(CONFIG_MFD_NPM13XX))

static void reboot_to_bootloader(void) {
    // Still held at reset, so MCUboot enters USB serial recovery
    LOG_WRN("Pairing button held: rebooting into the bootloader");
    k_msleep(100);

#if USE_PMIC_RESET
    int err = mfd_npm13xx_reset(DEVICE_DT_GET(PMIC));

    if (err == 0) {
        // Power is cut within a few ms
        k_msleep(500);
    }
    LOG_ERR("nPM1300 reset did not power-cycle the board (%d), soft reset instead", err);
    k_msleep(100);
#endif

    sys_reboot(SYS_REBOOT_COLD);
}

// The long hold. Only with USB power: without it the bootloader has nobody to
// talk to, and a button pressed in a bag would drain the battery there. Then
// the button does nothing more, so such a press doesn't clear the profile.
static void recovery(struct k_work *work) {
    if (zmk_usb_is_powered()) {
        reboot_to_bootloader();
        return;
    }
    held = false;
    LOG_INF("Pairing button still held, no USB power: ignored");
}

static K_WORK_DELAYABLE_DEFINE(recovery_work, recovery);

// Holding the button while plugging in USB. Without a battery that resets the
// board and MCUboot sees the button itself; with one the board runs on, or
// wakes from System OFF in a way the factory MCUboot doesn't check it after,
// and this does the same. The pin rather than the input events, which don't
// tell of a button held since before the start.
static void usb_check(struct k_work *work) {
    if (gpio_pin_get_dt(&button) == 1 && zmk_usb_is_powered()) {
        reboot_to_bootloader();
    }
}

static K_WORK_DELAYABLE_DEFINE(usb_check_work, usb_check);

static int usb_listener(const zmk_event_t *eh) {
    static bool powered;
    bool now = zmk_usb_is_powered();

    // Not for enumerating, which changes the state too
    if (IS_ENABLED(CONFIG_RETHINK_PAIRING_BUTTON_USB_RECOVERY) && now && !powered &&
        gpio_pin_get_dt(&button) == 1) {
        k_work_schedule(&usb_check_work, USB_CHECK_TIME);
    }
    powered = now;
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rethink_pairing_button_usb, usb_listener);
ZMK_SUBSCRIPTION(rethink_pairing_button_usb, zmk_usb_conn_state_changed);

static void hold(struct k_work *work) {
    taps = 0;
    held = true;
    LOG_INF("Pairing button held: release to clear profile %d%s", zmk_ble_active_profile_index(),
            CONFIG_RETHINK_PAIRING_BUTTON_RECOVERY_MS ? ", keep holding with USB plugged in for the bootloader"
                                                      : "");

    if (CONFIG_RETHINK_PAIRING_BUTTON_RECOVERY_MS) {
        k_work_schedule(&recovery_work, RECOVERY_TIME);
    }
}

// Runs once no further tap arrived within the tap window
static void taps_done(struct k_work *work) {
    unsigned int count = taps;

    taps = 0;

    switch (count) {
    case 1:
        if (ble_on("next profile")) {
            LOG_INF("Pairing button tapped: next profile");
            zmk_ble_prof_next();
        }
        break;
#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TAP_UNLOCK)
    case 3:
        LOG_INF("Pairing button triple-tapped: unlocking backlight");
        rethink_backlight_unlock();
        break;
#endif
    default:
        LOG_INF("Pairing button tapped %u times: ignored", count);
        break;
    }
}

static K_WORK_DELAYABLE_DEFINE(hold_work, hold);
static K_WORK_DELAYABLE_DEFINE(taps_work, taps_done);

#if DT_HAS_COMPAT_STATUS_OKAY(rethink_reset_keys)
// The button with Esc or Delete: back to stock, whatever the keymap. While the
// button is held, keys go nowhere else.
#define RESET_KEYS DT_COMPAT_GET_ANY_STATUS_OKAY(rethink_reset_keys)
#define KEYMAP_KEY DT_PROP(RESET_KEYS, keymap_position)
#define SETTINGS_KEY DT_PROP(RESET_KEYS, settings_position)
#define NO_KEY UINT32_MAX

BUILD_ASSERT(KEYMAP_KEY < ZMK_KEYMAP_LEN && SETTINGS_KEY < ZMK_KEYMAP_LEN);

// Pressed while the button was held, so their release is nobody else's either
static ATOMIC_DEFINE(swallowed, ZMK_KEYMAP_LEN);
static uint32_t reset_key = NO_KEY;

static void reset_to_stock(struct k_work *work) {
    int err;

    if (reset_key == KEYMAP_KEY) {
        LOG_WRN("Pairing button and Esc held: stock keymap");
        // What isn't saved first: the reset skips a key that is stock now but
        // not in flash
        zmk_keymap_discard_changes();
        err = zmk_keymap_reset_settings();
    } else if (reset_key == SETTINGS_KEY) {
        LOG_WRN("Pairing button and Delete held: stock settings");
        err = IS_ENABLED(CONFIG_RETHINK_SETTINGS) ? rethink_settings_reset(NULL) : -ENOTSUP;
    } else {
        return;
    }

    reset_key = NO_KEY;
    if (err) {
        LOG_ERR("Not reset (%d)", err);
    } else {
        rethink_cb_leds_anim(RETHINK_ANIM_RESET);
    }
}

static K_WORK_DELAYABLE_DEFINE(reset_work, reset_to_stock);

static void reset_cancel(void) {
    reset_key = NO_KEY;
    k_work_cancel_delayable(&reset_work);
}

static int position_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);

    if (!ev || ev->position >= ZMK_KEYMAP_LEN) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (!ev->state) {
        if (ev->position == reset_key) {
            reset_cancel();
        }
        return atomic_test_and_clear_bit(swallowed, ev->position) ? ZMK_EV_EVENT_HANDLED
                                                                  : ZMK_EV_EVENT_BUBBLE;
    }

    if (gpio_pin_get_dt(&button) != 1) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    // The button is for this key now: neither a tap nor a hold
    taps = 0;
    held = false;
    k_work_cancel_delayable(&hold_work);
    k_work_cancel_delayable(&recovery_work);
    atomic_set_bit(swallowed, ev->position);

    // A second key: not what was meant
    reset_cancel();
    if (ev->position == KEYMAP_KEY || ev->position == SETTINGS_KEY) {
        reset_key = ev->position;
        // Off the system work queue: flash writes, one per key changed
        k_work_schedule_for_queue(zmk_workqueue_lowprio_work_q(), &reset_work, HOLD_TIME);
    }
    return ZMK_EV_EVENT_HANDLED;
}

// Before the keymap's: modules are linked ahead of ZMK's own sources
ZMK_LISTENER(rethink_pairing_button_keys, position_listener);
ZMK_SUBSCRIPTION(rethink_pairing_button_keys, zmk_position_state_changed);
#else
static void reset_cancel(void) {}
#endif

static void button_changed(struct input_event *evt, void *user_data) {
    if (evt->type != INPUT_EV_KEY || evt->code != DT_PROP(BUTTON, zephyr_code)) {
        return;
    }

    if (evt->value) {
        k_work_cancel_delayable(&taps_work);
        held = false;
        k_work_schedule(&hold_work, HOLD_TIME);
        return;
    }
    reset_cancel();

    // Released after the hold time, before the reboot
    if (held) {
        held = false;
        k_work_cancel_delayable(&recovery_work);
        if (ble_on("clear profile")) {
            LOG_INF("Pairing button released: clearing profile %d",
                    zmk_ble_active_profile_index());
            zmk_ble_clear_bonds();
        }
        return;
    }

    // Released before the hold time
    if (k_work_delayable_is_pending(&hold_work)) {
        k_work_cancel_delayable(&hold_work);
        taps++;
        k_work_reschedule(&taps_work, TAP_WINDOW);
    }
}

INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_PARENT(BUTTON)), button_changed, NULL);
