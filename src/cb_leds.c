/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// The Control Board's LEDs: four white ones (PWM20, active low) and the RGB
// one (PWM21), dimmed by PWM. One manager decides what they show, layer by
// layer; the highest active layer that uses a group (white or RGB) has it:
//
// 1. Errors (rethink_cb_leds_error, numbers in rethink/cb_leds.h): red, the
//    number in binary on the white LEDs (LED 1 = 1, 2 = 2, 3 = 4, 4 = 8), one
//    number after the other, 1 s on and 1 s off. For
//    CONFIG_RETHINK_CB_LEDS_ERROR_S after a new error and after plugging in
//    USB, so a standing one (no stick, say) doesn't hide the rest for good.
// 2. Low battery (on battery, under CONFIG_RETHINK_CB_LEDS_LOW_BATTERY_MV):
//    a short red flash every 5 s.
// 3. Charging (USB power): amber breathing while the nPM1300 charges, green
//    once it is done; nothing with charging off or no cell.
// 4. Battery level (on plugging in USB, &cbl CBL_BATTERY, "leds battery"):
//    one white LED per started quarter, the last one dimmed to the rest.
// 5. Connecting (after start, a profile change, the switch to Bluetooth, or a
//    key pressed while no host takes it): the profile's white LED breathes,
//    or blinks fast while the profile is unpaired, until a host connects or
//    CONFIG_RETHINK_CB_LEDS_CONNECTING_MS pass.
// 6. Profile (after connecting, a profile change or start): the profile's
//    white LED, and blue while connected, for CONFIG_RETHINK_CB_LEDS_PROFILE_MS,
//    fading out at the end.
//
// Profiles past the fourth light all four white LEDs. With every LED off the
// PWM driver stops the peripherals (they hold the 16 MHz clock while they
// run) and the work item stops too, unless USB power asks for the charger's
// status each second (read from what the fuel gauge last fetched: no I2C).

#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/init.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>

#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(npm1300_charger))
#include <zephyr/drivers/sensor/npm13xx_charger.h>
#define HAS_CHARGER 1
#else
#define HAS_CHARGER 0
#endif

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/events/ble_active_profile_changed.h>
#endif

#if IS_ENABLED(CONFIG_ZMK_USB)
#include <zmk/usb.h>
#include <zmk/events/usb_conn_state_changed.h>
#endif

#include <zmk/endpoints.h>
#include <zmk/events/endpoint_changed.h>

#include <rethink/cb_leds.h>

LOG_MODULE_REGISTER(rethink_cb_leds, CONFIG_ZMK_LOG_LEVEL);

#define WHITE_PCT CONFIG_RETHINK_CB_LEDS_WHITE_BRIGHTNESS
#define RGB_PCT CONFIG_RETHINK_CB_LEDS_RGB_BRIGHTNESS
#define PROFILE_MS CONFIG_RETHINK_CB_LEDS_PROFILE_MS
#define CONNECTING_MS CONFIG_RETHINK_CB_LEDS_CONNECTING_MS
#define LOW_MV CONFIG_RETHINK_CB_LEDS_LOW_BATTERY_MV
#define ERROR_MS (CONFIG_RETHINK_CB_LEDS_ERROR_S * 1000)

#define TICK_MS 20
#define POLL_MS 1000
#define FADE_MS 300
#define BATTERY_SHOW_MS 3000
#define BREATHE_MS 1600
#define CHARGE_BREATHE_MS 3000
#define PAIR_BLINK_MS 250
#define LOW_FLASH_MS 100
#define LOW_PERIOD_MS 5000
#define ERROR_HALF_MS 1000
// Framework-cb's mode switch work has run by then
#define MODE_SETTLE_MS 100
// Readings in a row under (or over, with the hysteresis) the threshold
#define LOW_READINGS 3
#define LOW_HYST_MV 100

// nPM1300 BCHGCHARGESTATUS
#define CHG_COMPLETE BIT(1)
#define CHG_TRICKLE BIT(2)
#define CHG_CC BIT(3)
#define CHG_CV BIT(4)

enum { LED_R, LED_G, LED_B, LED_W1, LED_W2, LED_W3, LED_W4, N_LEDS };

static const struct pwm_dt_spec pwms[N_LEDS] = {
    [LED_R] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_r)),
    [LED_G] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_g)),
    [LED_B] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_b)),
    [LED_W1] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_w1)),
    [LED_W2] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_w2)),
    [LED_W3] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_w3)),
    [LED_W4] = PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_w4)),
};

#if HAS_CHARGER
static const struct device *const charger = DEVICE_DT_GET(DT_NODELABEL(npm1300_charger));
#endif

#if DT_HAS_CHOSEN(zmk_battery)
static const struct device *const battery = DEVICE_DT_GET(DT_CHOSEN(zmk_battery));
#endif

static K_MUTEX_DEFINE(lock);
// Uptimes (ms) until which a layer shows, 0 for not
static int64_t profile_until;
static int64_t connecting_until;
static int64_t battery_until;
static int64_t start_ms;
static int64_t error_until;
static int64_t error_start;
// Errors 1-15 as bits
static uint16_t errors;
static bool low_battery;
static int low_count;
static bool was_connected;
static int profile = -1;
static bool dead;
// Pulses last set, to skip unchanged channels
static uint32_t last_pulse[N_LEDS];
static bool pwm_ready;

// The LEDs of one PWM
static const struct {
    uint8_t first;
    uint8_t last;
} groups[] = {{LED_R, LED_B}, {LED_W1, LED_W4}};
// Group just gone dark: its PWM is stopped once more on the next tick
static bool settle[ARRAY_SIZE(groups)];

static const char *const error_names[] = {
    [RETHINK_ERR_NO_ADAPTER] = "adapter board not found",
    [RETHINK_ERR_ADAPTER_IO] = "adapter board stopped answering",
    [RETHINK_ERR_NO_STICK] = "pointing stick doesn't answer",
    [RETHINK_ERR_STICK_SELF_TEST] = "pointing stick failed its self-test",
    [RETHINK_ERR_STICK_RESET] = "pointing stick left off: its switch-on reset the board",
    [RETHINK_ERR_MATRIX_ROW] = "matrix row held low",
    [RETHINK_ERR_CRASH] = "restarted after a crash or hang",
    [RETHINK_ERR_RESET_LOOP] = "was off after resets in a row",
    [RETHINK_ERR_CHARGER] = "charger error",
};

static const char *error_name(int code) {
    return code < ARRAY_SIZE(error_names) && error_names[code] ? error_names[code] : "?";
}

static void tick(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(tick_work, tick);

struct frame {
    // 0-255 before gamma and brightness
    uint8_t level[N_LEDS];
    bool rgb_used;
    bool white_used;
    // Next update in ms, 0 for none
    int next;
};

static void want(struct frame *f, int ms) {
    if (ms > 0 && (f->next == 0 || ms < f->next)) {
        f->next = ms;
    }
}

// Triangle wave over period, 0-255
static uint8_t breathe(int64_t now, int period) {
    int phase = now % period;
    int half = period / 2;

    return (phase < half ? phase : period - phase) * 255 / half;
}

static bool usb_powered(void) {
#if IS_ENABLED(CONFIG_ZMK_USB)
    return zmk_usb_is_powered();
#else
    return false;
#endif
}

// The mode switch is on Bluetooth. Not the selected endpoint: that is none
// while no host is connected.
static bool bt_mode(void) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    return zmk_ble_is_enabled();
#else
    return false;
#endif
}

// The profile's host in Bluetooth mode, else USB's
static bool host_connected(void) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    if (bt_mode()) {
        return zmk_ble_active_profile_is_connected();
    }
#endif
#if IS_ENABLED(CONFIG_ZMK_USB)
    return zmk_usb_get_conn_state() == ZMK_USB_CONN_HID;
#else
    return false;
#endif
}

static void white_profile(struct frame *f, uint8_t level) {
    int p = profile < 0 ? 0 : profile;

    for (int i = 0; i < 4; i++) {
        if (p >= 4 || i == p) {
            f->level[LED_W1 + i] = level;
        }
    }
    f->white_used = true;
}

static int soc_pct(void) {
#if DT_HAS_CHOSEN(zmk_battery)
    struct sensor_value val;

    if (sensor_channel_get(battery, SENSOR_CHAN_GAUGE_STATE_OF_CHARGE, &val) == 0) {
        return CLAMP(val.val1, 0, 100);
    }
#endif
    return -1;
}

// With the lock held. A new error shows from its start.
static void error_set(int code, bool on) {
    int64_t now = k_uptime_get();

    if (on && !(errors & BIT(code))) {
        LOG_WRN("Error %d on the LEDs: %s", code, error_name(code));
        if (now >= error_until) {
            error_start = now;
        }
        error_until = now + ERROR_MS;
    }
    WRITE_BIT(errors, code, on);
}

// The nPM1300's charger error register, as last fetched by the fuel gauge
static void check_charger(void) {
#if HAS_CHARGER
    struct sensor_value val;

    if (sensor_channel_get(charger, SENSOR_CHAN_NPM13XX_CHARGER_ERROR, &val) == 0) {
        error_set(RETHINK_ERR_CHARGER, val.val1 != 0);
    }
#endif
}

static void layer_errors(struct frame *f, int64_t now) {
    int count = __builtin_popcount(errors);
    int t = now - error_start;
    int slot = (t / (2 * ERROR_HALF_MS)) % count;
    int code = 0;

    for (int i = 1, n = 0; i < 16; i++) {
        if ((errors & BIT(i)) && n++ == slot) {
            code = i;
            break;
        }
    }
    if ((t / ERROR_HALF_MS) % 2 == 0) {
        f->level[LED_R] = 255;
        for (int i = 0; i < 4; i++) {
            f->level[LED_W1 + i] = (code & BIT(i)) ? 255 : 0;
        }
    }
    f->rgb_used = f->white_used = true;
    want(f, ERROR_HALF_MS - t % ERROR_HALF_MS);
    want(f, error_until - now);
}

static void layer_low_battery(struct frame *f, int64_t now) {
    int phase = now % LOW_PERIOD_MS;

    if (phase < LOW_FLASH_MS) {
        f->level[LED_R] = 255;
        want(f, LOW_FLASH_MS - phase);
    } else {
        want(f, LOW_PERIOD_MS - phase);
    }
    f->rgb_used = true;
}

static void layer_charging(struct frame *f, int64_t now) {
#if HAS_CHARGER
    struct sensor_value val;

    want(f, POLL_MS);
    if (sensor_channel_get(charger, SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &val) != 0) {
        return;
    }
    if (val.val1 & (CHG_TRICKLE | CHG_CC | CHG_CV)) {
        uint8_t b = breathe(now, CHARGE_BREATHE_MS);

        // Amber
        f->level[LED_R] = b;
        f->level[LED_G] = b * 3 / 10;
        f->rgb_used = true;
        want(f, TICK_MS);
    } else if (val.val1 & CHG_COMPLETE) {
        f->level[LED_G] = 255;
        f->rgb_used = true;
    }
#endif
}

static void layer_battery(struct frame *f, int64_t now) {
    int pct = soc_pct();

    if (pct >= 0) {
        for (int i = 0; i < 4; i++) {
            int part = pct - 25 * i;

            // The top LED at least faintly
            f->level[LED_W1 + i] = part <= 0 ? 0 : part >= 25 ? 255 : MAX(part * 255 / 25, 40);
        }
    }
    f->white_used = true;
    want(f, battery_until - now);
}

static void layer_connecting(struct frame *f, int64_t now) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    bool open = zmk_ble_active_profile_is_open();
    int t = now - start_ms;

    if (open) {
        white_profile(f, (t / PAIR_BLINK_MS) % 2 ? 0 : 255);
        want(f, PAIR_BLINK_MS - t % PAIR_BLINK_MS);
    } else {
        // Start bright, so it shows at once
        white_profile(f, 255 - breathe(t, BREATHE_MS));
        want(f, TICK_MS);
    }
    want(f, connecting_until - now);
#endif
}

static void layer_profile(struct frame *f, int64_t now, bool connected) {
    int left = profile_until - now;
    uint8_t level = left >= FADE_MS ? 255 : left * 255 / FADE_MS;

    // A higher layer keeps the white LEDs
    if (bt_mode() && !f->white_used) {
        white_profile(f, level);
    }
    if (connected && !f->rgb_used) {
        f->level[LED_B] = level;
        f->rgb_used = true;
    }
    want(f, left > FADE_MS ? left - FADE_MS : TICK_MS);
}

static void compose(struct frame *f, int64_t now) {
    bool connected = host_connected();

    *f = (struct frame){0};

    if (usb_powered()) {
        check_charger();
    }
    if (errors && now < error_until) {
        layer_errors(f, now);
    }
    if (!f->rgb_used && low_battery && !usb_powered()) {
        layer_low_battery(f, now);
    }
    if (!f->rgb_used && usb_powered()) {
        layer_charging(f, now);
    }
    if (!f->white_used && now < battery_until) {
        layer_battery(f, now);
    }
    if (connecting_until && connected) {
        // The host came: show the profile and blue
        connecting_until = 0;
        profile_until = now + PROFILE_MS;
    }
    if (!f->white_used && bt_mode() && now < connecting_until) {
        layer_connecting(f, now);
    }
    if (now < profile_until) {
        layer_profile(f, now, connected);
    }
}

// Level 0-255 to a pulse: squared for the eye, then the brightness cap
static uint32_t pulse(int i, uint8_t level) {
    uint32_t period = pwms[i].period;
    uint32_t pct = i <= LED_B ? RGB_PCT : WHITE_PCT;

    return (uint64_t)period * level * level * pct / (255 * 255 * 100);
}

static void set(int i, uint32_t p) {
    int err = pwm_set_pulse_dt(&pwms[i], p);

    if (err) {
        LOG_WRN("LED %d: %d", i, err);
    }
    last_pulse[i] = p;
}

// The PWM driver restarts its sequence for each LED it changes and stops the
// PWM with the last one that goes dark. Several LEDs going dark together put
// that stop microseconds behind a start; should it get lost, they would stay
// lit until the next change. So a dark group is stopped again a tick later.
// True if a group waits for that.
static bool apply(const struct frame *f) {
    bool waiting = false;

    for (int g = 0; g < ARRAY_SIZE(groups); g++) {
        bool changed = false;
        bool dark = true;

        for (int i = groups[g].first; i <= groups[g].last; i++) {
            uint32_t p = pulse(i, f->level[i]);

            if (p != last_pulse[i]) {
                set(i, p);
                changed = true;
            }
            dark = dark && p == 0;
        }
        if (changed) {
            settle[g] = dark;
        } else if (settle[g]) {
            settle[g] = false;
            set(groups[g].first, 0);
        }
        waiting = waiting || settle[g];
    }
    return waiting;
}

static void tick(struct k_work *work) {
    k_mutex_lock(&lock, K_FOREVER);
    struct frame f;
    int64_t now = k_uptime_get();

    if (dead || !pwm_ready) {
        k_mutex_unlock(&lock);
        return;
    }
    compose(&f, now);
    k_mutex_unlock(&lock);

    if (apply(&f)) {
        want(&f, TICK_MS);
    }
    if (f.next > 0) {
        k_work_reschedule(&tick_work, K_MSEC(f.next));
    }
}

static void kick(void) { k_work_reschedule(&tick_work, K_NO_WAIT); }

static void show_profile(int64_t now, bool connecting) {
    profile_until = now + PROFILE_MS;
    if (connecting && bt_mode() && !host_connected()) {
        connecting_until = now + CONNECTING_MS;
        start_ms = now;
    }
}

void rethink_cb_leds_show_battery(void) {
    k_mutex_lock(&lock, K_FOREVER);

    battery_until = k_uptime_get() + BATTERY_SHOW_MS;
    k_mutex_unlock(&lock);
    kick();
}

void rethink_cb_leds_error(uint8_t code, bool on) {
    k_mutex_lock(&lock, K_FOREVER);

    if (code >= 1 && code <= 15) {
        error_set(code, on);
    }
    k_mutex_unlock(&lock);
    kick();
}

void rethink_cb_leds_battery_mv(int mv) {
    k_mutex_lock(&lock, K_FOREVER);
    bool was = low_battery;

    if (usb_powered()) {
        low_battery = false;
        low_count = 0;
    } else if (LOW_MV > 0 && mv >= 0 &&
               (low_battery ? mv >= LOW_MV + LOW_HYST_MV : mv < LOW_MV)) {
        // LOW_READINGS in a row switch it, each way
        if (++low_count >= LOW_READINGS) {
            low_battery = !low_battery;
            low_count = 0;
        }
    } else {
        low_count = 0;
    }
    k_mutex_unlock(&lock);

    if (low_battery != was) {
        LOG_INF("Low battery %s at %d mV", low_battery ? "on" : "off", mv);
        kick();
    }
}

void rethink_cb_leds_off(void) {
    k_mutex_lock(&lock, K_FOREVER);

    dead = true;
    k_mutex_unlock(&lock);
    k_work_cancel_delayable(&tick_work);
    if (pwm_ready) {
        for (int i = 0; i < N_LEDS; i++) {
            set(i, 0);
        }
        // The PWMs stop at the end of a period, and must have before System
        // OFF; twice, see apply()
        k_msleep(1);
        for (int g = 0; g < ARRAY_SIZE(groups); g++) {
            set(groups[g].first, 0);
        }
        k_msleep(1);
    }
}

static int cb_leds_listener(const zmk_event_t *eh) {
    k_mutex_lock(&lock, K_FOREVER);
    int64_t now = k_uptime_get();
    bool connected = host_connected();

#if IS_ENABLED(CONFIG_ZMK_BLE)
    const struct zmk_ble_active_profile_changed *pc = as_zmk_ble_active_profile_changed(eh);

    if (pc && pc->index != profile) {
        profile = pc->index;
        show_profile(now, true);
    }
#endif

    const struct zmk_position_state_changed *ps = as_zmk_position_state_changed(eh);

    if (ps && ps->state && bt_mode() && now >= connecting_until &&
        zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_NONE) {
        // Keys pressed while no host listens: show that it is connecting
        show_profile(now, true);
    }

#if IS_ENABLED(CONFIG_ZMK_USB)
    const struct zmk_usb_conn_state_changed *uc = as_zmk_usb_conn_state_changed(eh);
    static bool was_powered;

    if (uc) {
        bool powered = uc->conn_state != ZMK_USB_CONN_NONE;

        if (powered && !was_powered) {
            battery_until = now + BATTERY_SHOW_MS;
            // Standing errors once more
            error_start = now;
            error_until = now + ERROR_MS;
            // Over USB the readings drop under the threshold no more
            low_battery = false;
            low_count = 0;
        }
        was_powered = powered;
    }
#endif

    if (as_zmk_endpoint_changed(eh)) {
        show_profile(now, true);
    }

    if (connected && !was_connected) {
        connecting_until = 0;
        profile_until = now + PROFILE_MS;
    }
    was_connected = connected;
    k_mutex_unlock(&lock);

    kick();
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rethink_cb_leds, cb_leds_listener);
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_position_state_changed);
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_endpoint_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_ble_active_profile_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_USB)
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_usb_conn_state_changed);
#endif

// The switch to Bluetooth changes no endpoint until a host connects, so it is
// followed here (framework-cb's mode_switch.c acts on the same event)
static void mode_changed(struct k_work *work) {
    k_mutex_lock(&lock, K_FOREVER);
    show_profile(k_uptime_get(), true);
    k_mutex_unlock(&lock);
    kick();
}

static K_WORK_DELAYABLE_DEFINE(mode_work, mode_changed);

#define SWITCH DT_NODELABEL(protocol_switch)

static void switch_moved(struct input_event *evt, void *user_data) {
    if (evt->type == INPUT_EV_KEY && evt->code == DT_PROP(SWITCH, zephyr_code)) {
        k_work_reschedule(&mode_work, K_MSEC(MODE_SETTLE_MS));
    }
}

INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_PARENT(SWITCH)), switch_moved, NULL);

static int cb_leds_init(void) {
    for (int i = 0; i < N_LEDS; i++) {
        if (!pwm_is_ready_dt(&pwms[i])) {
            LOG_ERR("PWM for LED %d not ready", i);
            return -ENODEV;
        }
        pwm_set_pulse_dt(&pwms[i], 0);
    }
    pwm_ready = true;
    return 0;
}

SYS_INIT(cb_leds_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

// After settings_load(), once the stored profile is known: the start shows
// the profile and the connecting animation, once the mode switch is read
static int cb_leds_commit(void) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    k_mutex_lock(&lock, K_FOREVER);
    profile = zmk_ble_active_profile_index();
    k_mutex_unlock(&lock);
#endif
    k_work_reschedule(&mode_work, K_MSEC(MODE_SETTLE_MS));
    return 0;
}

#if IS_ENABLED(CONFIG_SETTINGS)
SETTINGS_STATIC_HANDLER_DEFINE(rethink_cb_leds, "rethink_cbl", NULL, NULL, cb_leds_commit, NULL);
#else
SYS_INIT(cb_leds_commit, APPLICATION, 99);
#endif

// &cbl: the LEDs from a key
#define DT_DRV_COMPAT rethink_behavior_cb_leds

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include <dt-bindings/rethink/cb_leds.h>

static int cbl_pressed(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    switch (binding->param1) {
    case CBL_BATTERY:
        rethink_cb_leds_show_battery();
        return ZMK_BEHAVIOR_OPAQUE;
    default:
        return -ENOTSUP;
    }
}

static int cbl_released(struct zmk_behavior_binding *binding,
                        struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api cbl_api = {
    .binding_pressed = cbl_pressed,
    .binding_released = cbl_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &cbl_api);
#endif

#if IS_ENABLED(CONFIG_SHELL)
#include <zephyr/shell/shell.h>

static int cmd_battery(const struct shell *sh, size_t argc, char **argv) {
    rethink_cb_leds_show_battery();
    shell_print(sh, "Level %d %%", soc_pct());
    return 0;
}

static int cmd_error(const struct shell *sh, size_t argc, char **argv) {
    int code = atoi(argv[1]);
    bool on = argc < 3 || atoi(argv[2]) != 0;

    if (code < 1 || code > 15) {
        shell_error(sh, "1-15");
        return -EINVAL;
    }
    rethink_cb_leds_error(code, on);
    return 0;
}

static int cmd_stat(const struct shell *sh, size_t argc, char **argv) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&lock, K_FOREVER);
    uint16_t e = errors;
    bool low = low_battery;
    int p = profile;
    int conn = connecting_until > now ? connecting_until - now : 0;
    int prof = profile_until > now ? profile_until - now : 0;
    int batt = battery_until > now ? battery_until - now : 0;
    int err_ms = error_until > now ? error_until - now : 0;
    k_mutex_unlock(&lock);

    shell_print(sh, "errors 0x%04x, low battery %d, profile %d, connected %d, usb %d, Bluetooth mode %d", e, low,
                p, host_connected(), usb_powered(), bt_mode());
    shell_print(sh, "ms left: errors %d, battery %d, connecting %d, profile %d; level %d %%",
                err_ms, batt, conn, prof, soc_pct());
    for (int i = 1; i < 16; i++) {
        if (e & BIT(i)) {
            shell_print(sh, "error %d: %s", i, error_name(i));
        }
    }
#if HAS_CHARGER
    struct sensor_value val;

    if (sensor_channel_get(charger, SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &val) == 0) {
        shell_print(sh, "charger status 0x%02x", val.val1);
    }
    if (sensor_channel_get(charger, SENSOR_CHAN_NPM13XX_CHARGER_ERROR, &val) == 0) {
        shell_print(sh, "charger error 0x%02x", val.val1);
    }
#endif
    for (int i = 0; i < N_LEDS; i++) {
        shell_print(sh, "  %s %u ns", (const char *[]){"R", "G", "B", "W1", "W2", "W3", "W4"}[i],
                    last_pulse[i]);
    }
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
    leds_cmds, SHELL_CMD(stat, NULL, "What the LEDs show and why", cmd_stat),
    SHELL_CMD(battery, NULL, "Show the battery level on the white LEDs", cmd_battery),
    SHELL_CMD_ARG(error, NULL, "<1-15> [0|1]: set or clear an error code", cmd_error, 2, 1),
    SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(leds, &leds_cmds, "Control Board LEDs", NULL);
#endif
