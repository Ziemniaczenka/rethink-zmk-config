/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// The Control Board's LEDs: four white ones (PWM20, active low) and the RGB
// one (PWM21), dimmed by PWM. One manager decides what they show, layer by
// layer; the highest active layer that uses a group (white or RGB) has it:
//
// 0. Feedback to a key (rethink_cb_leds_anim, _bar), a second or less: the
//    two middle white LEDs for the pointing stick, the outer two for the
//    embedded keypad, a bar for the backlight. Also switching on (a sweep from
//    LED 1 to 4: right to left), off (4 to 1) and plugging in USB (filling up
//    from 1, then down to the battery level). Off shows as soon as the switch
//    moves or USB goes; all LEDs stay dark until src/wired_off.c powers off.
// 1. Errors (rethink_cb_leds_error, numbers in rethink/cb_leds.h): red, the
//    number in binary on the white LEDs (LED 1 = 1, 2 = 2, 3 = 4, 4 = 8), one
//    number after the other, 1 s on and 1 s off. For
//    a time (the setting error_s) after a new error and after plugging in
//    USB, so a standing one (no stick, say) doesn't hide the rest for good.
//    Those about the past (a crash, a reset loop) are forgotten once shown
//    with USB in; the others go when their cause does.
// 2. Low battery (on battery, under the setting low_mv): a short red flash every 5 s.
// 3. Charging (USB power): amber breathing while the nPM1300 charges, slow
//    green breathing once it is done; nothing with charging off or no cell.
// 4. Battery level (at start, on plugging in USB, &cbl CBL_BATTERY, "leds battery"):
//    one white LED per started quarter, the last one dimmed to the rest.
// 5. Connecting (after start, a profile change, the switch to Bluetooth, or a
//    key pressed while no host takes it): the profile's white LED pulses,
//    or blinks fast while the profile is unpaired, until a host connects or
//    the setting connecting_s passes.
// 6. Profile (after connecting, a profile change or start): the profile's
//    white LED, and blue while connected, for the setting profile_s, fading out
//    at the end.
//
// The settings (infos[]) switch each of these off by itself, all but the answer
// to the reset keys, and give the brightness.
//
// Profiles past the fourth light all four white LEDs. With every LED off the
// PWM driver stops the peripherals (they hold the 16 MHz clock while they
// run) and the work item stops too, unless USB power asks for the charger's
// status each second (read from what the fuel gauge last fetched: no I2C).

#include <stdlib.h>
#include <string.h>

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
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>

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
#include <rethink/settings.h>

LOG_MODULE_REGISTER(rethink_cb_leds, CONFIG_ZMK_LOG_LEVEL);

#define STICK IS_ENABLED(CONFIG_RETHINK_TRACKPOINT)
#define KEYPAD DT_NODE_HAS_PROP(DT_NODELABEL(cbl), keypad_layer)
#define BACKLIGHT IS_ENABLED(CONFIG_RETHINK_BACKLIGHT)

enum led_setting {
    SET_WHITE,
    SET_RGB,
    SET_START,
    SET_OFF,
    SET_USB,
#if STICK
    SET_STICK,
#endif
#if KEYPAD
    SET_KEYPAD,
#endif
#if BACKLIGHT
    SET_BACKLIGHT,
#endif
    SET_CHARGING,
    SET_CHARGED,
    SET_LOW,
    SET_CONNECTED,
    SET_CONNECTING_S,
    SET_PROFILE_S,
    SET_BATTERY_S,
    SET_ERROR_S,
    SET_LOW_MV,
};

// Under the low-battery cut-off nobody would see it
#define LOW_MV_MIN 3300
#define LOW_MV_DEFAULT                                                                             \
    (CONFIG_RETHINK_CB_LEDS_LOW_BATTERY_MV ? CONFIG_RETHINK_CB_LEDS_LOW_BATTERY_MV : 3500)

#define BRIGHTNESS .unit = "%", .max = 100, RETHINK_SETTING_ZERO_IS("Off")
#define ON .type = RETHINK_SETTING_BOOL, .def = 1, .max = 1

static const struct rethink_setting infos[] = {
    [SET_WHITE] = {.key = "white",
                   .name = "White LEDs' brightness",
                   BRIGHTNESS,
                   .def = CONFIG_RETHINK_CB_LEDS_WHITE_BRIGHTNESS},
    [SET_RGB] = {.key = "rgb",
                 .name = "RGB LED's brightness",
                 BRIGHTNESS,
                 .def = CONFIG_RETHINK_CB_LEDS_RGB_BRIGHTNESS},
    [SET_START] = {.key = "start",
                   .name = "Switching on",
                   .help = "A sweep, then the battery level.",
                   ON},
    [SET_OFF] = {.key = "off", .name = "Switching off", .help = "The sweep back.", ON},
    [SET_USB] = {.key = "usb",
                 .name = "Plugging in USB",
                 .help = "All four fill up, then drop to the battery level.",
                 ON},
#if STICK
    [SET_STICK] = {.key = "stick",
                   .name = "Pointing stick keys",
                   .help = "The middle two show what the key switched.",
                   ON},
#endif
#if KEYPAD
    [SET_KEYPAD] = {.key = "keypad",
                    .name = "Embedded keypad",
                    .help = "The outer two show it going on and off.",
                    ON},
#endif
#if BACKLIGHT
    [SET_BACKLIGHT] = {.key = "backlight",
                       .name = "Backlight level",
                       .help = "A bar when you change the keyboard's backlight.",
                       ON},
#endif
    [SET_CHARGING] = {.key = "charging", .name = "Charging", .help = "Amber, breathing.", ON},
    [SET_CHARGED] = {.key = "charged", .name = "Charged", .help = "Green, breathing slowly.", ON},
    [SET_LOW] = {.key = "low",
                 .name = "Low battery",
                 .help = "A red flash every 5 seconds.",
                 .type = RETHINK_SETTING_BOOL,
                 .def = CONFIG_RETHINK_CB_LEDS_LOW_BATTERY_MV > 0,
                 .max = 1},
    [SET_CONNECTED] = {.key = "connected",
                       .name = "Connected",
                       .help = "Blue, for as long as the profile shows.",
                       ON},
    [SET_CONNECTING_S] = {.key = "connecting_s",
                          .name = "Connecting",
                          .help = "The profile's LED pulses until the computer answers, or blinks "
                                  "to be paired, for at most this long.",
                          .unit = "s",
                          .def = CONFIG_RETHINK_CB_LEDS_CONNECTING_S,
                          .max = 60,
                          RETHINK_SETTING_ZERO_IS("Off")},
    [SET_PROFILE_S] = {.key = "profile_s",
                       .name = "Profile",
                       .help = "How long its LED stays on once connected.",
                       .unit = "s",
                       .def = CONFIG_RETHINK_CB_LEDS_PROFILE_S,
                       .max = 30,
                       RETHINK_SETTING_ZERO_IS("Off")},
    [SET_BATTERY_S] = {.key = "battery_s",
                       .name = "Battery level key",
                       .help = "How long the level shows.",
                       .unit = "s",
                       .def = 3,
                       .min = 1,
                       .max = 30},
    [SET_ERROR_S] = {.key = "error_s",
                     .name = "Error numbers",
                     .help = "How long they show, when something fails and again when USB is "
                             "plugged in.",
                     .unit = "s",
                     .def = CONFIG_RETHINK_CB_LEDS_ERROR_S,
                     .max = 120,
                     RETHINK_SETTING_ZERO_IS("Off"),
                     .advanced = true},
    [SET_LOW_MV] = {.key = "low_mv",
                    .name = "Low battery under",
                    .help = "The battery's voltage. The keyboard switches itself off at about "
                            "3300.",
                    .unit = "mV",
                    .def = LOW_MV_DEFAULT,
                    .min = LOW_MV_MIN,
                    .max = 4000,
                    .advanced = true},
};

static void setting_changed(size_t s);

RETHINK_SETTINGS_GROUP_DEFINE(rethink_settings_4_leds, "leds", "Status LEDs", infos,
                              setting_changed);

static int setting(enum led_setting s) { return rethink_setting_get(&rethink_settings_4_leds, s); }

#define TICK_MS 20
#define POLL_MS 1000
#define FADE_MS 300
// After the start's sweep: short, the profile is waiting
#define BATTERY_START_MS 1000
#define BATTERY_USB_MS 2000
#define PULSE_MS 1600
#define CHARGE_BREATHE_MS 3000
// Slower, and not solid: MCUboot's recovery lights the same green
#define CHARGED_BREATHE_MS 5000
#define PAIR_BLINK_MS 250
#define LOW_FLASH_MS 100
#define LOW_PERIOD_MS 5000
#define ERROR_HALF_MS 1000
// Framework-cb's mode switch work has run by then
#define MODE_SETTLE_MS 100
// USB found this soon after boot was there already: the start's animation does
#define USB_AT_START_MS 2500
// The level is saved when it moved this much, for the next start
#define SOC_SAVE_STEP 5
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
// Forgotten after the present showing
#define PAST_ERRORS (BIT(RETHINK_ERR_CRASH) | BIT(RETHINK_ERR_RESET_LOOP))
static bool forget_past;
static bool low_battery;
static int low_count;
static bool was_connected;
// The level last saved (settings "rethink_cbl/soc"), -1 for none
static int saved_soc = -1;
static int profile = -1;
static bool dead;
// Wired mode without USB: about to be powered off (src/wired_off.c), dark after
// the sweep
static bool leaving;
// Pulses last set, to skip unchanged channels
static uint32_t last_pulse[N_LEDS];
static bool pwm_ready;

// Feedback to keys: steps in which some LEDs go from one level to another
struct step {
    uint16_t ms;
    uint8_t from;
    uint8_t to;
    uint8_t leds;
};

#define MIDDLE (BIT(LED_W2) | BIT(LED_W3))
#define OUTER (BIT(LED_W1) | BIT(LED_W4))
// On: a slow rise, then one blink that ends sharply. Off is what fades out, so
// the two can't be mistaken for each other.
#define RISE(leds) {600, 0, 255, leds}
#define BLINK_ONCE(leds) {120, 0, 0, leds}, {250, 255, 255, leds}
#define BLINK_THEN_DIM(leds) {120, 255, 255, leds}, {100, 0, 0, leds}, {600, 255, 0, leds}

// The stick takes 0.3-0.9 s to start: rises meanwhile, blinks once it runs
static const struct step stick_start[] = {RISE(MIDDLE)};
static const struct step stick_on[] = {BLINK_ONCE(MIDDLE)};
static const struct step stick_off[] = {BLINK_THEN_DIM(MIDDLE)};
static const struct step recal[] = {{200, 0, 255, MIDDLE}, {200, 255, 0, MIDDLE}};
static const struct step recal_ok[] = {{300, 255, 255, MIDDLE | BIT(LED_G)},
                                       {200, 255, 0, MIDDLE | BIT(LED_G)}};
static const struct step recal_failed[] = {
    {150, 255, 255, BIT(LED_R)}, {100, 0, 0, BIT(LED_R)}, {150, 255, 255, BIT(LED_R)}};
// 2 4 2 4: scrolling
static const struct step scroll[] = {{150, 255, 255, BIT(LED_W2)},
                                     {150, 255, 255, BIT(LED_W3)},
                                     {150, 255, 255, BIT(LED_W2)},
                                     {150, 255, 255, BIT(LED_W3)}};
// 2 4, then both stay a moment: a plain button
static const struct step plain[] = {{150, 255, 255, BIT(LED_W2)},
                                    {150, 255, 255, BIT(LED_W3)},
                                    {400, 255, 255, MIDDLE},
                                    {200, 255, 0, MIDDLE}};
// Taps: two for on, one for off
static const struct step tap_on[] = {
    {80, 255, 255, MIDDLE}, {120, 0, 0, MIDDLE}, {80, 255, 255, MIDDLE}};
static const struct step tap_off[] = {{80, 255, 255, MIDDLE}};
static const struct step keypad_on[] = {RISE(OUTER), BLINK_ONCE(OUTER)};
static const struct step keypad_off[] = {BLINK_THEN_DIM(OUTER)};
// Three blinks of everything: unlike any key's
#define ALL_GREEN (MIDDLE | OUTER | BIT(LED_G))
static const struct step reset_done[] = {{150, 255, 255, ALL_GREEN},
                                         {150, 0, 0, ALL_GREEN},
                                         {150, 255, 255, ALL_GREEN},
                                         {150, 0, 0, ALL_GREEN},
                                         {500, 255, 0, ALL_GREEN}};

enum anim_end {
    ANIM_ENDS,
    // Stays at its end, or starts over, until the next one replaces it
    ANIM_HOLDS,
    ANIM_LOOPS,
};

#define ANIM(steps_, end_) {.steps = steps_, .count = ARRAY_SIZE(steps_), .end = end_}

static const struct {
    const struct step *steps;
    uint8_t count;
    uint8_t end;
} anims[RETHINK_ANIM_COUNT] = {
    [RETHINK_ANIM_STICK_START] = ANIM(stick_start, ANIM_HOLDS),
    [RETHINK_ANIM_STICK_ON] = ANIM(stick_on, ANIM_ENDS),
    [RETHINK_ANIM_STICK_OFF] = ANIM(stick_off, ANIM_ENDS),
    [RETHINK_ANIM_RECAL] = ANIM(recal, ANIM_LOOPS),
    [RETHINK_ANIM_RECAL_OK] = ANIM(recal_ok, ANIM_ENDS),
    [RETHINK_ANIM_RECAL_FAILED] = ANIM(recal_failed, ANIM_ENDS),
    [RETHINK_ANIM_SCROLL] = ANIM(scroll, ANIM_ENDS),
    [RETHINK_ANIM_PLAIN_MIDDLE] = ANIM(plain, ANIM_ENDS),
    [RETHINK_ANIM_TAP_ON] = ANIM(tap_on, ANIM_ENDS),
    [RETHINK_ANIM_TAP_OFF] = ANIM(tap_off, ANIM_ENDS),
    [RETHINK_ANIM_KEYPAD_ON] = ANIM(keypad_on, ANIM_ENDS),
    [RETHINK_ANIM_KEYPAD_OFF] = ANIM(keypad_off, ANIM_ENDS),
    [RETHINK_ANIM_RESET] = ANIM(reset_done, ANIM_ENDS),
};

// Sweep: each LED rises and fades, SWEEP_STEP_MS after the one before it
#define SWEEP_STEP_MS 45
#define SWEEP_RISE_MS 40
#define SWEEP_FALL_MS 140
#define PREVIEW_MS 1200
#define SWEEP_MS (3 * SWEEP_STEP_MS + SWEEP_RISE_MS + SWEEP_FALL_MS)
// USB: all four fill up, then drop to the battery level
#define USB_FILL_MS 400
#define USB_DROP_MS 200

// Longest ANIM_HOLDS or ANIM_LOOPS, should nothing replace it
#define ANIM_MAX_MS 4000

static enum rethink_anim anim;
// 0 until its first frame, so a work queue busy at boot can't swallow a sweep
static int64_t anim_start;

// The bar, in 1/255 LEDs: from the last level to the new one, then a moment
#define BAR_MOVE_MS 250
#define BAR_SHOW_MS 1000
static int bar_from;
static int bar_to;
static int64_t bar_start;
static bool bar_on;

// Blue, to show the RGB LED's new brightness
static int64_t preview_until;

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

const char *rethink_cb_leds_error_name(uint8_t code) { return error_name(code); }

uint16_t rethink_cb_leds_errors(void) {
    k_mutex_lock(&lock, K_FOREVER);
    uint16_t e = errors;
    k_mutex_unlock(&lock);
    return e;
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

// The fuel gauge has a level only a second or more after boot, but measures the
// cell's voltage at once: with a cell there, the level saved last until then
static int soc_pct(void) {
#if DT_HAS_CHOSEN(zmk_battery)
    struct sensor_value val;

    if (sensor_channel_get(battery, SENSOR_CHAN_GAUGE_STATE_OF_CHARGE, &val) == 0) {
        return CLAMP(val.val1, 0, 100);
    }
    if (sensor_channel_get(battery, SENSOR_CHAN_GAUGE_VOLTAGE, &val) == 0) {
        return saved_soc;
    }
#endif
    return -1;
}

// White LED i (0-3) at a battery level: one per started quarter, the top one at
// least faintly
static uint8_t battery_level(int i, int pct) {
    int part = pct - 25 * i;

    return part <= 0 ? 0 : part >= 25 ? 255 : MAX(part * 255 / 25, 40);
}

// With the lock held. A new error shows from its start.
static void error_set(int code, bool on) {
    int64_t now = k_uptime_get();

    if (on && !(errors & BIT(code))) {
        LOG_WRN("Error %d on the LEDs: %s", code, error_name(code));
        if (now >= error_until) {
            error_start = now;
        }
        error_until = now + setting(SET_ERROR_S) * 1000;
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

// Levels of a sweep, from LED 1 to 4 or back; false once it is over
static bool sweep(struct frame *f, int t, bool back) {
    for (int i = 0; i < 4; i++) {
        int at = t - SWEEP_STEP_MS * (back ? 3 - i : i);
        int level = at < SWEEP_RISE_MS ? 255 * at / SWEEP_RISE_MS
                                       : 255 - 255 * (at - SWEEP_RISE_MS) / SWEEP_FALL_MS;

        f->level[LED_W1 + i] = CLAMP(level, 0, 255);
    }
    return t < SWEEP_MS;
}

static bool usb_fill(struct frame *f, int t) {
    int pct = soc_pct();

    for (int i = 0; i < 4; i++) {
        int target = battery_level(i, pct);

        f->level[LED_W1 + i] =
            t < USB_FILL_MS
                ? CLAMP(4 * 255 * t / USB_FILL_MS - 255 * i, 0, 255)
                : 255 - (255 - target) * MIN(t - USB_FILL_MS, USB_DROP_MS) / USB_DROP_MS;
    }
    return t < USB_FILL_MS + USB_DROP_MS;
}

// Start, off, USB: no step tables
static void layer_power_anim(struct frame *f, int t) {
    if (!(anim == RETHINK_ANIM_USB ? usb_fill(f, t) : sweep(f, t, anim == RETHINK_ANIM_OFF))) {
        // The layers below from this frame on
        memset(&f->level[LED_W1], 0, 4);
        anim = RETHINK_ANIM_NONE;
        return;
    }
    f->white_used = true;
    want(f, TICK_MS);
}

// Clears anim once it is over
static void layer_anim(struct frame *f, int64_t now) {
    if (anim_start == 0) {
        anim_start = now;
        if (anim == RETHINK_ANIM_START) {
            battery_until = now + SWEEP_MS + BATTERY_START_MS;
        } else if (anim == RETHINK_ANIM_USB) {
            battery_until = now + USB_FILL_MS + USB_DROP_MS + BATTERY_USB_MS;
        }
    }
    if (anims[anim].count == 0) {
        layer_power_anim(f, now - anim_start);
        return;
    }

    int count = anims[anim].count;
    int end = anims[anim].end;
    int t = now - anim_start;
    int total = 0;
    const struct step *s = anims[anim].steps;

    for (int i = 0; i < count; i++) {
        total += s[i].ms;
    }
    if (t >= (end == ANIM_ENDS ? total : ANIM_MAX_MS)) {
        anim = RETHINK_ANIM_NONE;
        return;
    }
    t = end == ANIM_LOOPS ? t % total : MIN(t, total);
    while (count > 1 && t >= s->ms) {
        t -= s->ms;
        s++;
        count--;
    }
    for (int i = 0; i < N_LEDS; i++) {
        if (s->leds & BIT(i)) {
            f->level[i] = s->from + (s->to - s->from) * MIN(t, s->ms) / s->ms;
        }
    }
    f->white_used = true;
    f->rgb_used = s->leds & (BIT(LED_R) | BIT(LED_G) | BIT(LED_B));
    want(f, TICK_MS);
}

static void layer_bar(struct frame *f, int64_t now) {
    int t = now - bar_start;
    int left = BAR_MOVE_MS + BAR_SHOW_MS - t;

    // Down to nothing: over once there
    if (left <= 0 || (bar_to == 0 && t >= BAR_MOVE_MS)) {
        bar_on = false;
        return;
    }
    int at = bar_from + (bar_to - bar_from) * MIN(t, BAR_MOVE_MS) / BAR_MOVE_MS;

    for (int i = 0; i < 4; i++) {
        int level = CLAMP(at - 255 * i, 0, 255);

        f->level[LED_W1 + i] = left < FADE_MS ? level * left / FADE_MS : level;
    }
    f->white_used = true;
    want(f, TICK_MS);
}

static void layer_errors(struct frame *f, int64_t now) {
    int count = __builtin_popcount(errors);
    int t = MAX(now - error_start, 0);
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
        if (!setting(SET_CHARGING)) {
            return;
        }
        uint8_t b = breathe(now, CHARGE_BREATHE_MS);

        // Amber
        f->level[LED_R] = b;
        f->level[LED_G] = b * 3 / 10;
        f->rgb_used = true;
        want(f, TICK_MS);
    } else if ((val.val1 & CHG_COMPLETE) && setting(SET_CHARGED)) {
        f->level[LED_G] = breathe(now, CHARGED_BREATHE_MS);
        f->rgb_used = true;
        want(f, TICK_MS);
    }
#endif
}

static void layer_battery(struct frame *f, int64_t now) {
    int pct = soc_pct();
    int left = battery_until - now;

    // No level (no cell, or none saved before this start): not in the way
    if (pct < 0) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        f->level[LED_W1 + i] = battery_level(i, pct) * MIN(left, FADE_MS) / FADE_MS;
    }
    f->white_used = true;
    want(f, left > FADE_MS ? left - FADE_MS : TICK_MS);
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
        white_profile(f, 255 - breathe(t, PULSE_MS));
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
    if (connected && !f->rgb_used && setting(SET_CONNECTED)) {
        f->level[LED_B] = level;
        f->rgb_used = true;
    }
    want(f, left > FADE_MS ? left - FADE_MS : TICK_MS);
}

static enum rethink_leds_task task;

static void layer_task(struct frame *f, int64_t now) {
    if (task == RETHINK_LEDS_TASK_WORKING) {
        f->level[LED_W2] = f->level[LED_W3] = 255;
    } else {
        uint8_t level = breathe(now, PULSE_MS);

        for (int i = 0; i < 4; i++) {
            f->level[LED_W1 + i] = level;
        }
        want(f, TICK_MS);
    }
}

static void compose(struct frame *f, int64_t now) {
    bool connected = host_connected();

    *f = (struct frame){0};

    if (leaving) {
        if (anim == RETHINK_ANIM_OFF) {
            layer_anim(f, now);
        }
        return;
    }
    if (task != RETHINK_LEDS_TASK_NONE) {
        layer_task(f, now);
        return;
    }
    if (usb_powered()) {
        check_charger();
    }
    if (forget_past && now >= error_until) {
        forget_past = false;
        errors &= ~PAST_ERRORS;
    }
    if (anim != RETHINK_ANIM_NONE) {
        layer_anim(f, now);
    } else if (bar_on) {
        layer_bar(f, now);
    }
    if (now < preview_until && !f->rgb_used) {
        f->level[LED_B] = 255;
        f->rgb_used = true;
        want(f, preview_until - now);
    }
    // Not the red alone while a key's feedback has the white LEDs
    if (errors && now < error_until && !f->white_used && now >= preview_until) {
        layer_errors(f, now);
    }
    if (!f->rgb_used && low_battery && setting(SET_LOW) && !usb_powered()) {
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
        profile_until = now + setting(SET_PROFILE_S) * 1000;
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
    uint32_t pct = setting(i <= LED_B ? SET_RGB : SET_WHITE);

    return (uint64_t)period * level * level * pct / (255 * 255 * 100);
}

static void set(int i, uint32_t p) {
    int err = pwm_set_pulse_dt(&pwms[i], p);

    if (err) {
        LOG_WRN("LED %d: %d", i, err);
    }
    last_pulse[i] = p;
}

static void apply(const struct frame *f) {
    for (int i = 0; i < N_LEDS; i++) {
        uint32_t p = pulse(i, f->level[i]);

        if (p != last_pulse[i]) {
            set(i, p);
        }
    }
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

    apply(&f);
    if (f.next > 0) {
        k_work_reschedule(&tick_work, K_MSEC(f.next));
    }
}

static void kick(void) { k_work_reschedule(&tick_work, K_NO_WAIT); }

static void show_profile(int64_t now, bool connecting) {
    profile_until = now + setting(SET_PROFILE_S) * 1000;
    if (connecting && bt_mode() && !host_connected()) {
        connecting_until = now + setting(SET_CONNECTING_S) * 1000;
        start_ms = now;
    }
}

void rethink_cb_leds_show_battery(void) {
    k_mutex_lock(&lock, K_FOREVER);

    battery_until = k_uptime_get() + setting(SET_BATTERY_S) * 1000;
    k_mutex_unlock(&lock);
    kick();
}

static void show_anim(enum rethink_anim a) {
    k_mutex_lock(&lock, K_FOREVER);
    anim = a;
    anim_start = 0;
    bar_on = false;
    k_mutex_unlock(&lock);
    kick();
}

// Not switched off in the settings
static bool anim_wanted(enum rethink_anim a) {
    switch (a) {
#if STICK
    case RETHINK_ANIM_STICK_START ... RETHINK_ANIM_TAP_OFF:
        return setting(SET_STICK);
#endif
#if KEYPAD
    case RETHINK_ANIM_KEYPAD_ON:
    case RETHINK_ANIM_KEYPAD_OFF:
        return setting(SET_KEYPAD);
#endif
    case RETHINK_ANIM_START:
        return setting(SET_START);
    case RETHINK_ANIM_OFF:
        return setting(SET_OFF);
    case RETHINK_ANIM_USB:
        return setting(SET_USB);
    default:
        return true;
    }
}

void rethink_cb_leds_anim(enum rethink_anim a) {
    if (a < RETHINK_ANIM_COUNT && anim_wanted(a)) {
        show_anim(a);
    }
}

void rethink_cb_leds_task(enum rethink_leds_task t) {
    k_mutex_lock(&lock, K_FOREVER);
    task = t;
    k_mutex_unlock(&lock);
    kick();
}

static void show_bar(int from_pct, int to_pct) {
    k_mutex_lock(&lock, K_FOREVER);
    // Whole LEDs; at least one for anything but 0
    bar_from = from_pct ? 255 * MAX((from_pct * 4 + 50) / 100, 1) : 0;
    bar_to = to_pct ? 255 * MAX((to_pct * 4 + 50) / 100, 1) : 0;
    bar_start = k_uptime_get();
    bar_on = true;
    anim = RETHINK_ANIM_NONE;
    k_mutex_unlock(&lock);
    kick();
}

void rethink_cb_leds_bar(int from_pct, int to_pct) {
#if BACKLIGHT
    if (!setting(SET_BACKLIGHT)) {
        return;
    }
#endif
    show_bar(from_pct, to_pct);
}

// What was switched on or dimmed shows once, to see what it is
static void setting_changed(size_t s) {
    bool on = setting(s);

    switch (s) {
    case SET_WHITE:
        show_bar(100, 100);
        return;
    case SET_RGB:
        k_mutex_lock(&lock, K_FOREVER);
        preview_until = k_uptime_get() + PREVIEW_MS;
        k_mutex_unlock(&lock);
        break;
    case SET_START:
    case SET_OFF:
    case SET_USB:
        if (on) {
            show_anim(s == SET_START ? RETHINK_ANIM_START
                      : s == SET_OFF ? RETHINK_ANIM_OFF
                                     : RETHINK_ANIM_USB);
        }
        break;
#if STICK
    case SET_STICK:
        if (on) {
            show_anim(RETHINK_ANIM_SCROLL);
        }
        break;
#endif
#if KEYPAD
    case SET_KEYPAD:
        if (on) {
            show_anim(RETHINK_ANIM_KEYPAD_ON);
        }
        break;
#endif
#if BACKLIGHT
    case SET_BACKLIGHT:
        if (on) {
            show_bar(0, 100);
        }
        break;
#endif
    default:
        break;
    }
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
    int low_mv = setting(SET_LOW_MV);

    k_mutex_lock(&lock, K_FOREVER);
    bool was = low_battery;

    if (usb_powered()) {
        low_battery = false;
        low_count = 0;
    } else if (mv >= 0 && (low_battery ? mv >= low_mv + LOW_HYST_MV : mv < low_mv)) {
        // LOW_READINGS in a row switch it, each way
        if (++low_count >= LOW_READINGS) {
            low_battery = !low_battery;
            low_count = 0;
        }
    } else {
        low_count = 0;
    }

    int pct = soc_pct();
    bool save = pct >= 0 && (saved_soc < 0 || abs(pct - saved_soc) >= SOC_SAVE_STEP);

    if (save) {
        saved_soc = pct;
    }
    k_mutex_unlock(&lock);

    if (save && IS_ENABLED(CONFIG_SETTINGS)) {
        uint8_t v = pct;

        settings_save_one("rethink_cbl/soc", &v, sizeof(v));
    }
    if (low_battery != was) {
        LOG_INF("Low battery %s at %d mV", low_battery ? "on" : "off", mv);
        kick();
    }
}

// Drawn here: the caller may be on the system work queue, where tick() runs
void rethink_cb_leds_farewell(void) {
    k_mutex_lock(&lock, K_FOREVER);
    dead = true;
    k_mutex_unlock(&lock);
    // Shown already when the switch moved
    if (!pwm_ready || leaving) {
        return;
    }

    int64_t start = k_uptime_get();
    bool on;

    do {
        struct frame f = {0};

        on = setting(SET_OFF) && sweep(&f, k_uptime_get() - start, true);
        apply(&f);
        k_msleep(TICK_MS);
    } while (on);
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
        // The PWMs stop at the end of a period
        k_msleep(1);
    }
}

// With the lock held: wired mode without USB, or not any more
static void set_leaving(bool on) {
    if (on && !leaving) {
        rethink_cb_leds_anim(RETHINK_ANIM_OFF);
    }
    leaving = on;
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

        if (powered) {
            set_leaving(false);
        } else if (was_powered && !bt_mode()) {
            set_leaving(true);
        }
        if (powered && !was_powered) {
            if (now > USB_AT_START_MS) {
                rethink_cb_leds_anim(RETHINK_ANIM_USB);
            }
            // Standing errors once more, after the animation
            error_start = now + USB_FILL_MS + USB_DROP_MS;
            error_until = error_start + setting(SET_ERROR_S) * 1000;
            forget_past = errors & PAST_ERRORS;
            // Over USB the readings drop under the threshold no more
            low_battery = false;
            low_count = 0;
        }
        was_powered = powered;
    }
#endif

#if KEYPAD
    const struct zmk_layer_state_changed *lc = as_zmk_layer_state_changed(eh);

    // The layer's ID, which stays when ZMK Studio moves it
    if (lc && lc->layer == DT_PROP(DT_NODELABEL(cbl), keypad_layer)) {
        rethink_cb_leds_anim(lc->state ? RETHINK_ANIM_KEYPAD_ON : RETHINK_ANIM_KEYPAD_OFF);
    }
#endif

    if (as_zmk_endpoint_changed(eh)) {
        show_profile(now, true);
    }

    if (connected && !was_connected) {
        connecting_until = 0;
        profile_until = now + setting(SET_PROFILE_S) * 1000;
    }
    was_connected = connected;
    k_mutex_unlock(&lock);

    kick();
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rethink_cb_leds, cb_leds_listener);
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_position_state_changed);
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_endpoint_changed);
#if KEYPAD
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_layer_state_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_ble_active_profile_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_USB)
ZMK_SUBSCRIPTION(rethink_cb_leds, zmk_usb_conn_state_changed);
#endif

// The switch to Bluetooth changes no endpoint until a host connects, so it is
// followed here (framework-cb's mode_switch.c acts on the same event)
static void mode_changed(struct k_work *work) {
    static bool started;

    k_mutex_lock(&lock, K_FOREVER);
    // Not at the start: USB may not have reported its power yet
    bool off = started && !bt_mode() && !usb_powered();
    // Back on before the power went
    bool on = !started || (leaving && !off);

    started = true;
    set_leaving(off);
    if (!off) {
        show_profile(k_uptime_get(), true);
    }
    if (on && setting(SET_START)) {
        rethink_cb_leds_anim(RETHINK_ANIM_START);
        // Their full time after it
        profile_until += SWEEP_MS + BATTERY_START_MS;
        if (connecting_until) {
            connecting_until += SWEEP_MS + BATTERY_START_MS;
        }
    }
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
static int cb_leds_set(const char *name, size_t len, settings_read_cb read, void *arg) {
    uint8_t v;

    if (!settings_name_steq(name, "soc", NULL) || len != sizeof(v)) {
        return -ENOENT;
    }
    if (read(arg, &v, sizeof(v)) == sizeof(v) && v <= 100) {
        saved_soc = v;
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rethink_cb_leds, "rethink_cbl", NULL, cb_leds_set, cb_leds_commit,
                               NULL);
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

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
// Names for ZMK Studio
static const struct behavior_parameter_value_metadata cbl_values[] = {
    {.display_name = "Battery Level",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = CBL_BATTERY},
};

static const struct behavior_parameter_metadata_set cbl_set = {
    .param1_values = cbl_values,
    .param1_values_len = ARRAY_SIZE(cbl_values),
};

static const struct behavior_parameter_metadata cbl_metadata = {.sets_len = 1, .sets = &cbl_set};
#endif

static const struct behavior_driver_api cbl_api = {
    .binding_pressed = cbl_pressed,
    .binding_released = cbl_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &cbl_metadata,
#endif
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

static int cmd_anim(const struct shell *sh, size_t argc, char **argv) {
    int n = atoi(argv[1]);

    if (n < 1 || n >= RETHINK_ANIM_COUNT) {
        shell_error(sh, "1-%d", RETHINK_ANIM_COUNT - 1);
        return -EINVAL;
    }
    show_anim(n);
    return 0;
}

static int cmd_bar(const struct shell *sh, size_t argc, char **argv) {
    show_bar(CLAMP(atoi(argv[1]), 0, 100), CLAMP(atoi(argv[2]), 0, 100));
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
    SHELL_CMD_ARG(anim, NULL,
                  "<n>: 1 stick starting, 2 on, 3 off, 4 recalibrating, 5 done, 6 failed, "
                  "7 scroll, 8 plain middle, 9 press-to-select on, 10 off, 11 keypad on, 12 off, "
                  "13 switched on, 14 off, 15 USB plugged in",
                  cmd_anim, 2, 0),
    SHELL_CMD_ARG(bar, NULL, "<from %> <to %>: the backlight's bar", cmd_bar, 3, 0),
    SHELL_CMD_ARG(error, NULL, "<1-15> [0|1]: set or clear an error code", cmd_error, 2, 1),
    SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(leds, &leds_cmds, "Control Board LEDs", NULL);
#endif
