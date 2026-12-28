/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// Fn lock: while it is on, the F keys do without Fn what they do with it, and
// the other way round. The keymap looks a pressed key up with the Fn layer's
// state flipped (zmk_keymap_position_layers, patches/zmk/0008), so it swaps
// whatever the two layers hold, ZMK Studio's changes included, and holds,
// combos and sticky keys work as for any key. The layer itself stays as the Fn
// key has it: nothing else sees a difference.
//
// &fnl switches it from a key. The LED is the adapter's LEDPWR line: the Fn
// lock LED on FFC2 keyboards.

#define DT_DRV_COMPAT rethink_behavior_fn_lock

#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/keymap.h>

#include <dt-bindings/rethink/fn_lock.h>
#include <rethink/adapter.h>
#include <rethink/idle_timer.h>
#include <rethink/settings.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) == 1, "Exactly one Fn lock");

#define FN_LAYER DT_INST_PROP(0, fn_layer)

static const uint16_t positions[] = DT_INST_PROP(0, positions);

enum { SET_LOCK, SET_START, SET_LED, SET_LED_IDLE_S };

// SET_LOCK's values
enum { F_KEYS, SYMBOLS };
// SET_START's
enum { START_AS_LEFT, START_F_KEYS, START_SYMBOLS };
// SET_LED's
enum { LED_NEVER, LED_WITH_SYMBOLS, LED_WITH_F_KEYS };

static const struct rethink_setting_choice locks[] = {
    {F_KEYS, "F1-F11"},
    {SYMBOLS, "Keycap symbols"},
};
static const struct rethink_setting_choice starts[] = {
    {START_AS_LEFT, "As it was left"},
    {START_F_KEYS, "F1-F11"},
    {START_SYMBOLS, "Keycap symbols"},
};
static const struct rethink_setting_choice led_modes[] = {
    {LED_WITH_SYMBOLS, "With keycap symbols"},
    {LED_WITH_F_KEYS, "With F1-F11"},
    {LED_NEVER, "Never"},
};

#define CHOICES(_c)                                                                                \
    .type = RETHINK_SETTING_CHOICE, .choices = (_c), .choices_count = ARRAY_SIZE(_c)

static const struct rethink_setting infos[] = {
    [SET_LOCK] = {.key = "lock",
                  .name = "F1-F11 without Fn",
                  .help = "Fn+Esc switches it; with Fn they do the other. F12 stays F12.",
                  CHOICES(locks),
                  .def = F_KEYS},
    [SET_START] = {.key = "start",
                   .name = "After switching on",
                   .help = "Also after sleep.",
                   CHOICES(starts),
                   .def = START_AS_LEFT},
    [SET_LED] = {.key = "led",
                 .name = "Fn lock LED lights",
                 .help = "Newer ThinkPads light it with F1-F12.",
                 CHOICES(led_modes),
                 .def = LED_WITH_SYMBOLS},
    [SET_LED_IDLE_S] = {.key = "led_idle_s",
                        .name = "LED off when unused",
                        .help = "On battery. The next key lights it again.",
                        .unit = "s",
                        .def = CONFIG_RETHINK_FN_LOCK_LED_IDLE_OFF_S,
                        .max = 1800,
                        RETHINK_SETTING_ZERO_IS("Never")},
};

static void setting_changed(size_t s);

// On the page after the keys'
RETHINK_SETTINGS_GROUP_DEFINE(rethink_settings_2a_fn_lock, "fn_lock", "Fn lock", infos,
                              setting_changed);

static int setting(size_t s) { return rethink_setting_get(&rethink_settings_2a_fn_lock, s); }

zmk_keymap_layers_state_t zmk_keymap_position_layers(uint32_t position,
                                                     zmk_keymap_layers_state_t layers) {
    if (setting(SET_LOCK) == SYMBOLS) {
        for (size_t i = 0; i < ARRAY_SIZE(positions); i++) {
            if (positions[i] == position) {
                return layers ^ BIT(FN_LAYER);
            }
        }
    }
    return layers;
}

static atomic_t led_idle;

static void led_update(void) {
    int mode = setting(SET_LED);
    bool symbols = setting(SET_LOCK) == SYMBOLS;

    rethink_adapter_led_set(RETHINK_LED_PWR, !atomic_get(&led_idle) &&
                                                 ((mode == LED_WITH_SYMBOLS && symbols) ||
                                                  (mode == LED_WITH_F_KEYS && !symbols)));
}

static void idle_changed(bool idle) {
    atomic_set(&led_idle, idle);
    led_update();
}

static uint32_t idle_timeout_ms(bool usb) { return usb ? 0 : setting(SET_LED_IDLE_S) * 1000U; }

RETHINK_IDLE_TIMER_DEFINE(led_timer, idle_timeout_ms, idle_changed);

static void setting_changed(size_t s) {
    if (s == SET_LED_IDLE_S) {
        rethink_idle_timer_restart(&led_timer);
    } else {
        led_update();
    }
}

static int fn_lock_init(void) {
    rethink_idle_timer_start(&led_timer);
    return 0;
}

SYS_INIT(fn_lock_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

// The saved settings are in. Only at the start: a later settings_load() leaves
// the lock as it is.
static int settings_loaded(void) {
    static bool started;

    if (!started && setting(SET_START) != START_AS_LEFT) {
        rethink_setting_set(&rethink_settings_2a_fn_lock, SET_LOCK,
                            setting(SET_START) == START_SYMBOLS ? SYMBOLS : F_KEYS,
                            RETHINK_SETTING_KEEP);
    }
    started = true;
    led_update();
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rethink_fn_lock, "rethink_fn_lock", NULL, NULL, settings_loaded,
                               NULL);

static int fnl_pressed(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    int lock;

    switch (binding->param1) {
    case FNL_OFF:
        lock = F_KEYS;
        break;
    case FNL_ON:
        lock = SYMBOLS;
        break;
    case FNL_TOG:
        lock = setting(SET_LOCK) == SYMBOLS ? F_KEYS : SYMBOLS;
        break;
    default:
        return -EINVAL;
    }

    int err = rethink_setting_set(&rethink_settings_2a_fn_lock, SET_LOCK, lock,
                                  RETHINK_SETTING_KEEP);

    return err ? err : ZMK_BEHAVIOR_OPAQUE;
}

static int fnl_released(struct zmk_behavior_binding *binding,
                        struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
// Names for ZMK Studio
static const struct behavior_parameter_value_metadata fnl_values[] = {
    {.display_name = "On/Off",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = FNL_TOG},
    {.display_name = "On: Keycap Symbols",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = FNL_ON},
    {.display_name = "Off: F1-F11",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = FNL_OFF},
};

static const struct behavior_parameter_metadata_set fnl_set = {
    .param1_values = fnl_values,
    .param1_values_len = ARRAY_SIZE(fnl_values),
};

static const struct behavior_parameter_metadata fnl_metadata = {.sets_len = 1, .sets = &fnl_set};
#endif

static const struct behavior_driver_api fnl_api = {
    .binding_pressed = fnl_pressed,
    .binding_released = fnl_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &fnl_metadata,
#endif
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &fnl_api);
