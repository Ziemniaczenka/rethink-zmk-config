/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT rethink_backlight

#include <math.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/led.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/util.h>

#include <rethink/backlight.h>
#include <rethink/cb_leds.h>
#include <rethink/idle_timer.h>
#include <rethink/power.h>
#include <rethink/settings.h>

#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
#include <rethink/adapter.h>
#endif

// ZMK loads its saved backlight state in settings_load(), from main(), after
// every SYS_INIT. The power chain is held off until then; at the settings'
// commit, unless the setting "restore" is on, ZMK's state goes back to a
// first start's.
#define HOLD_FOR_SETTINGS (IS_ENABLED(CONFIG_SETTINGS) && IS_ENABLED(CONFIG_ZMK_BACKLIGHT))

#if HOLD_FOR_SETTINGS
#include <zephyr/settings/settings.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_BACKLIGHT)
#include <zmk/backlight.h>
#endif

LOG_MODULE_REGISTER(rethink_backlight, CONFIG_RETHINK_BACKLIGHT_LOG_LEVEL);

BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) == 1, "Exactly one rethink,backlight node");

#define HAS(prop) DT_INST_NODE_HAS_PROP(0, prop)

// The most the setting max_duty takes, to try a keyboard out; above the
// keyboard's default BUCK1 may not keep up
#define DUTY_LIMIT 50

// ZMK's brightness at the low one of the two steps (CONFIG_ZMK_BACKLIGHT_BRT_STEP
// on keyboards)
#define LOW_STEP 50

// Duty cycle changes ramp over the setting ramp_ms in steps of this
#define RAMP_STEP_MS 10

enum {
    SET_LOW,
    SET_FULL,
    SET_IDLE_S,
    SET_USB_IDLE_S,
#if HOLD_FOR_SETTINGS
    SET_RESTORE,
#endif
    SET_RAMP_MS,
    SET_MAX_DUTY,
};

static const struct rethink_setting infos[] = {
    [SET_LOW] = {.key = "low",
                 .name = "Brightness, first step",
                 .help = "Of the highest duty cycle, under Advanced. Less saves battery.",
                 .unit = "%",
                 .def = CONFIG_RETHINK_BACKLIGHT_LOW_PCT,
                 .min = 10,
                 .max = 100},
    [SET_FULL] = {.key = "full",
                  .name = "Brightness, second step",
                  .unit = "%",
                  .def = CONFIG_RETHINK_BACKLIGHT_FULL_PCT,
                  .min = 10,
                  .max = 100},
    [SET_IDLE_S] = {.key = "idle_s",
                    .name = "Off when unused, on battery",
                    .help = "No key, stick or button for this long. The next one lights it again.",
                    .unit = "s",
                    .def = CONFIG_RETHINK_BACKLIGHT_IDLE_OFF_S,
                    .max = 600,
                    RETHINK_SETTING_ZERO_IS("Never")},
    [SET_USB_IDLE_S] = {.key = "usb_idle_s",
                        .name = "Off when unused, with USB power",
                        .unit = "s",
                        .def = CONFIG_RETHINK_BACKLIGHT_USB_IDLE_OFF_S,
                        .max = 600,
                        RETHINK_SETTING_ZERO_IS("Never")},
#if HOLD_FOR_SETTINGS
    [SET_RESTORE] = {.key = "restore",
                     .name = "Remember after switching off",
                     .help = "The last step comes back at each start. Off: starts dark.",
                     .type = RETHINK_SETTING_BOOL,
                     .def = IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_RESTORE),
                     .max = 1},
#endif
    [SET_RAMP_MS] = {.key = "ramp_ms",
                     .name = "Fading",
                     .help = "How long a change of brightness takes.",
                     .unit = "ms",
                     .def = CONFIG_RETHINK_BACKLIGHT_RAMP_MS,
                     .max = 2000,
                     RETHINK_SETTING_ZERO_IS("At once"),
                     .advanced = true},
    [SET_MAX_DUTY] = {.key = "max_duty",
                      .name = "Highest duty cycle",
                      .help = "What 100 % brightness is. On the E580, 1 % takes about 5 mA from "
                              "the battery.",
                      .warning = "Too high for the keyboard's supply, the backlight flickers or "
                                 "the keyboard restarts. Go up in small steps, on battery.",
                      .unit = "%",
                      .def = CONFIG_RETHINK_BACKLIGHT_MAX_DUTY,
                      .min = 1,
                      .max = DUTY_LIMIT,
                      .advanced = true},
};

static void setting_changed(size_t s);

RETHINK_SETTINGS_GROUP_DEFINE(rethink_settings_3_backlight, "backlight", "Backlight", infos,
                              setting_changed);

static int setting(size_t s) { return rethink_setting_get(&rethink_settings_3_backlight, s); }

static int ramp_steps(void) { return MAX(setting(SET_RAMP_MS) / RAMP_STEP_MS, 1); }

// VLED_BL from VBAT or VSYS leaves BUCK1 alone
#define SWITCH_VIN (HAS(vin_supply) && IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_SUPPLY_BUCK1))

struct backlight_config {
    struct pwm_dt_spec pwm;
    uint32_t power_on_delay_ms;
#if HAS(enable_gpios)
    struct gpio_dt_spec enable;
#endif
#if SWITCH_VIN
    const struct device *vin;
#endif
};

struct backlight_data {
    struct k_mutex lock;
    // From DT; "backlight khz" changes it until reboot
    uint32_t period_ns;
    uint8_t brightness;
    // Duty cycle in 0.01 % now, and the ramp toward ramp_to
    uint16_t duty;
    uint16_t ramp_from;
    uint16_t ramp_to;
    // rethink_backlight_force()'s, or -1
    int16_t forced;
    uint8_t ramp_step;
    uint8_t ramp_steps;
    bool powered;
    bool unlocked;
    bool warned;
    bool held;
    bool idle;
    bool low_battery;
    bool shut_down;
};

static const struct device *const backlight = DEVICE_DT_INST_GET(0);

static void ramp_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(ramp_work, ramp_handler);

// Read again before each power-on, not trusted from boot: the keyboard may
// have been swapped or reseated since
static bool detected(void) {
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
    return rethink_adapter_bl_redetect() == RETHINK_BL_PRESENT;
#else
    return false;
#endif
}

static const char *detect_name(void) {
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
    return rethink_bl_detect_name(rethink_adapter_bl_detect());
#else
    return "unknown";
#endif
}

static void boost_set(bool on) {
#if IS_ENABLED(CONFIG_RETHINK_ADAPTER)
    int err = rethink_adapter_boost_set(on);
    if (err == -ENODEV && on) {
        LOG_WRN("Adapter missing: BOOST_EN not driven");
    }
#endif
}

static void power_on(const struct device *dev) {
    const struct backlight_config *cfg = dev->config;

#if SWITCH_VIN
    int err = regulator_enable(cfg->vin);
    if (err) {
        LOG_ERR("Failed to enable the VLED_BL supply (%d)", err);
    }
#endif
#if HAS(enable_gpios)
    gpio_pin_set_dt(&cfg->enable, 1);
#endif
    boost_set(true);

    k_msleep(cfg->power_on_delay_ms);
    LOG_INF("Power chain on");
}

static void power_off(const struct device *dev) {
    const struct backlight_config *cfg = dev->config;

    boost_set(false);
#if HAS(enable_gpios)
    gpio_pin_set_dt(&cfg->enable, 0);
#endif
#if SWITCH_VIN
    regulator_disable(cfg->vin);
#endif

    LOG_INF("Power chain off");
}

// Call with data->lock held
static int set_duty(const struct device *dev, uint16_t duty) {
    const struct backlight_config *cfg = dev->config;
    struct backlight_data *data = dev->data;

    data->duty = duty;
    int err = pwm_set_dt(&cfg->pwm, data->period_ns,
                         (uint32_t)((uint64_t)data->period_ns * duty / 10000));
    if (err) {
        LOG_ERR("Failed to set PWM (%d)", err);
    }
    return err;
}

// Brightness looks roughly like the square root of the duty cycle: steps even
// in that, so a ramp doesn't jump at its low end
static uint16_t ramp_duty(uint16_t from, uint16_t to, int step, int steps) {
    float a = sqrtf(from);
    float b = sqrtf(to);
    float p = a + (b - a) * (float)step / (float)steps;

    return (uint16_t)(p * p + 0.5f);
}

// The target reached: the power chain goes off at 0. Call with data->lock held
static void ramp_done(const struct device *dev) {
    struct backlight_data *data = dev->data;

    if (data->ramp_to == 0 && data->powered) {
        power_off(dev);
        data->powered = false;
    }
}

// Call with data->lock held
static int ramp_start(const struct device *dev, uint16_t target) {
    struct backlight_data *data = dev->data;

    data->ramp_from = data->duty;
    data->ramp_to = target;
    data->ramp_step = 0;
    data->ramp_steps = ramp_steps();
    if (setting(SET_RAMP_MS) == 0 || data->duty == target || data->forced >= 0) {
        k_work_cancel_delayable(&ramp_work);
        // Also applies a new PWM period
        int err = set_duty(dev, target);
        ramp_done(dev);
        return err;
    }
    k_work_reschedule(&ramp_work, K_NO_WAIT);
    return 0;
}

static void ramp_handler(struct k_work *work) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    if (!data->shut_down && data->duty != data->ramp_to) {
        data->ramp_step++;
        set_duty(backlight, data->ramp_step >= data->ramp_steps
                                ? data->ramp_to
                                : ramp_duty(data->ramp_from, data->ramp_to, data->ramp_step,
                                            data->ramp_steps));
        if (data->duty == data->ramp_to) {
            ramp_done(backlight);
        } else {
            k_work_schedule(&ramp_work, K_MSEC(RAMP_STEP_MS));
        }
    }
    k_mutex_unlock(&data->lock);
}

// The duty cycle in 0.01 % for ZMK's brightness: the two steps' settings, and
// even between them for a brightness ZMK was given otherwise (&bl BL_SET)
static uint16_t target_duty(uint8_t brightness) {
    // Cycling from ZMK's start value of 1 gives 51
    int b = brightness == LOW_STEP + 1 ? LOW_STEP : brightness;
    int low = setting(SET_LOW);
    int max = setting(SET_MAX_DUTY);

    if (b <= LOW_STEP) {
        return low * b * max / LOW_STEP;
    }
    return (low * (100 - b) + setting(SET_FULL) * (b - LOW_STEP)) * max / (100 - LOW_STEP);
}

// Call with data->lock held
static int apply(const struct device *dev) {
    struct backlight_data *data = dev->data;
    bool force = data->forced >= 0;
    bool want = force ? data->forced > 0 : data->brightness > 0;

    if (data->shut_down || data->low_battery || (!force && (data->held || data->idle))) {
        want = false;
    } else if (want && !IS_ENABLED(CONFIG_RETHINK_BOOST_FITTED)) {
        if (!data->warned) {
            LOG_WRN("Backlight off: boost converter U4 not fitted (RETHINK_BOOST_FITTED=n)");
            data->warned = true;
        }
        want = false;
    } else if (want && !data->powered && !data->unlocked && !detected()) {
        if (!data->warned) {
            LOG_WRN("Backlight locked: backlit keyboard %s.%s", detect_name(),
                    IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TAP_UNLOCK)
                        ? " Triple-press the pairing button to unlock until reboot."
                        : "");
            data->warned = true;
        }
        want = false;
    }

    if (want && !data->powered) {
        power_on(dev);
        data->powered = true;
    }

    // Off: the power chain goes off once the ramp reaches 0
    return ramp_start(dev, !want ? 0 : force ? data->forced : target_duty(data->brightness));
}

int rethink_backlight_force(int duty) {
    struct backlight_data *data = backlight->data;
    int err;

    k_mutex_lock(&data->lock, K_FOREVER);
    if (duty > 0 && data->shut_down) {
        err = -ESHUTDOWN;
    } else if (duty > 0 && data->low_battery) {
        err = -EAGAIN;
    } else {
        data->forced = MIN(duty, 10000);
        err = apply(backlight);
        if (!err && duty > 0 && !data->powered) {
            err = -EACCES;
        }
    }
    k_mutex_unlock(&data->lock);
    return err;
}

void rethink_backlight_info(struct rethink_backlight_info *info) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    *info = (struct rethink_backlight_info){
        .duty = data->duty,
        .max_duty = setting(SET_MAX_DUTY),
        .unlocked = data->unlocked,
        .low_battery = data->low_battery,
    };
    k_mutex_unlock(&data->lock);
}

static int backlight_set_brightness(const struct device *dev, uint32_t led, uint8_t value) {
    struct backlight_data *data = dev->data;

    if (led != 0) {
        return -EINVAL;
    }

    k_mutex_lock(&data->lock, K_FOREVER);
    int from = data->ramp_to ? data->brightness : 0;

    data->brightness = MIN(value, 100);
    LOG_DBG("Brightness %d%%", data->brightness);
    // Warn again on the next attempt to switch on
    if (data->brightness == 0) {
        data->warned = false;
    }
    int err = apply(dev);
    // A user's change on the Control Board's LEDs: not the start's (held) or
    // the low-battery cut-off's, and nothing if the backlight stays locked
    int to = data->ramp_to ? data->brightness : 0;

    if (from != to && !data->held && !data->low_battery) {
        rethink_cb_leds_bar(from, to);
    }
    k_mutex_unlock(&data->lock);

    return err;
}

void rethink_backlight_unlock(void) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    if (!data->unlocked) {
        data->unlocked = true;
        LOG_WRN("Backlight unlocked by user (backlit keyboard %s)", detect_name());
        apply(backlight);
    }
    k_mutex_unlock(&data->lock);
}

// ZMK's own state is switched off both ways: it may have been switched on
// while held, and only the user switches the backlight on again (high power,
// hardly noticed in daylight)
static void zmk_off(void) {
#if IS_ENABLED(CONFIG_ZMK_BACKLIGHT)
    zmk_backlight_set_brt(0);
#endif
}

void rethink_backlight_low_battery(bool low) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    bool change = data->low_battery != low;
    k_mutex_unlock(&data->lock);
    if (!change) {
        return;
    }

    if (!low) {
        // Still held: nothing lights
        zmk_off();
    }
    k_mutex_lock(&data->lock, K_FOREVER);
    data->low_battery = low;
    if (low) {
        LOG_WRN("Backlight off: low battery");
    } else {
        LOG_INF("Backlight may be switched on again: USB power or the battery recovered");
    }
    apply(backlight);
    k_mutex_unlock(&data->lock);
    if (low) {
        // Held now: ramps out
        zmk_off();
    }
}

static void idle_changed(bool idle) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    data->idle = idle;
    apply(backlight);
    k_mutex_unlock(&data->lock);
}

static uint32_t idle_timeout_ms(bool usb) {
    return setting(usb ? SET_USB_IDLE_S : SET_IDLE_S) * 1000U;
}

RETHINK_IDLE_TIMER_DEFINE(idle_timer, idle_timeout_ms, idle_changed);

static void setting_changed(size_t s) {
    struct backlight_data *data = backlight->data;

    if (s == SET_LOW || s == SET_FULL || s == SET_MAX_DUTY) {
        k_mutex_lock(&data->lock, K_FOREVER);
        apply(backlight);
        k_mutex_unlock(&data->lock);
    } else if (s == SET_IDLE_S || s == SET_USB_IDLE_S) {
        rethink_idle_timer_restart(&idle_timer);
    }
}

void rethink_backlight_shutdown(void) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    data->shut_down = true;
    uint16_t from = data->duty;
    k_mutex_unlock(&data->lock);
    // A ramp step running now saw shut_down, or rescheduled itself before it
    k_work_cancel_delayable(&ramp_work);

    // Dims to off over the ramp time, in this thread: nothing else changes it
    // now, and the power-off may run on the system work queue
    int steps = ramp_steps();

    for (int step = 1; step < steps && from > 0; step++) {
        k_mutex_lock(&data->lock, K_FOREVER);
        set_duty(backlight, ramp_duty(from, 0, step, steps));
        k_mutex_unlock(&data->lock);
        k_msleep(RAMP_STEP_MS);
    }

    k_mutex_lock(&data->lock, K_FOREVER);
    set_duty(backlight, 0);
    data->ramp_to = 0;
    ramp_done(backlight);
    k_mutex_unlock(&data->lock);
}

static int backlight_init(const struct device *dev) {
    const struct backlight_config *cfg = dev->config;
    struct backlight_data *data = dev->data;
    int err;

    k_mutex_init(&data->lock);
    data->held = HOLD_FOR_SETTINGS;
    data->forced = -1;
    data->period_ns = cfg->pwm.period;

    if (!pwm_is_ready_dt(&cfg->pwm)) {
        LOG_ERR("PWM not ready");
        return -ENODEV;
    }

#if HAS(enable_gpios)
    err = gpio_pin_configure_dt(&cfg->enable, GPIO_OUTPUT_INACTIVE);
    if (err) {
        LOG_ERR("Failed to configure the VLED_BL switch (%d)", err);
        return err;
    }
#endif

    err = pwm_set_pulse_dt(&cfg->pwm, 0);
    if (err) {
        LOG_ERR("Failed to stop PWM (%d)", err);
    }

    rethink_idle_timer_start(&idle_timer);

    LOG_INF("Ready: VLED_BL from %s, PWM %u Hz, backlit keyboard %s",
            IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_SUPPLY_BUCK1)  ? "BUCK1"
            : IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_SUPPLY_VBAT) ? "VBAT"
                                                               : "VSYS",
            (uint32_t)(NSEC_PER_SEC / data->period_ns), detect_name());
    return 0;
}

#if HOLD_FOR_SETTINGS
static bool cut_short(void) {
#if IS_ENABLED(CONFIG_RETHINK_POWER)
    return rethink_power_cut_short();
#else
    return false;
#endif
}

// After ZMK's backlight loaded its state, which only set the brightness while
// held. Only the first commit: a later settings_load() leaves it alone.
static int backlight_settings_commit(void) {
    struct backlight_data *data = backlight->data;

    if (!data->held) {
        return 0;
    }
    // Nor after a start that was cut short: with a duty cycle too high for the
    // supply, the backlight coming back by itself could do that each time
    if (!setting(SET_RESTORE) || cut_short()) {
        // As at a first start; still held, so nothing is powered yet
        zmk_backlight_set_brt(CONFIG_ZMK_BACKLIGHT_BRT_START);
        if (!IS_ENABLED(CONFIG_ZMK_BACKLIGHT_ON_START)) {
            zmk_backlight_off();
        }
    }
    k_mutex_lock(&data->lock, K_FOREVER);
    data->held = false;
    apply(backlight);
    k_mutex_unlock(&data->lock);
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rethink_backlight, "rethink_backlight", NULL, NULL,
                               backlight_settings_commit, NULL);
#endif

#if IS_ENABLED(CONFIG_SHELL)
// The value of a "<min-max>" argument, or a negative error
static long arg_in(const struct shell *sh, const char *arg, long min, long max) {
    int err = 0;
    long val = shell_strtol(arg, 10, &err);

    if (err || val < min || val > max) {
        shell_error(sh, "Expected %ld-%ld", min, max);
        return -EINVAL;
    }
    return val;
}

static void print_state(const struct shell *sh, const struct backlight_data *data) {
    shell_print(sh, "Brightness %d%%: duty %u.%02u%% (max %d%%), PWM %u Hz, power chain %s",
                data->brightness, data->duty / 100, data->duty % 100, setting(SET_MAX_DUTY),
                (uint32_t)(NSEC_PER_SEC / data->period_ns), data->powered ? "on" : "off");
    shell_print(sh, "Backlit keyboard %s%s%s%s", detect_name(),
                data->unlocked ? ", unlocked by user" : "",
                data->low_battery ? "; off for the low battery" : "",
                data->idle ? "; off while unused" : "");
}

static int cmd_backlight(const struct shell *sh, size_t argc, char **argv) {
    struct backlight_data *data = backlight->data;

    k_mutex_lock(&data->lock, K_FOREVER);
    print_state(sh, data);
    k_mutex_unlock(&data->lock);
    return 0;
}

static int cmd_khz(const struct shell *sh, size_t argc, char **argv) {
    struct backlight_data *data = backlight->data;
    long khz = arg_in(sh, argv[1], 1, 100);

    if (khz < 0) {
        return khz;
    }
    k_mutex_lock(&data->lock, K_FOREVER);
    data->period_ns = NSEC_PER_SEC / (khz * 1000);
    int err = apply(backlight);
    print_state(sh, data);
    k_mutex_unlock(&data->lock);
    return err;
}

static int cmd_max(const struct shell *sh, size_t argc, char **argv) {
    struct backlight_data *data = backlight->data;
    long max = arg_in(sh, argv[1], 1, DUTY_LIMIT);

    if (max < 0) {
        return max;
    }
    if (max > CONFIG_RETHINK_BACKLIGHT_MAX_DUTY) {
        shell_warn(sh, "Above %d%%: BUCK1 (200 mA) may not keep up; watch VLED_BL and BL_5V",
                   CONFIG_RETHINK_BACKLIGHT_MAX_DUTY);
    }

    int err = rethink_setting_set(&rethink_settings_3_backlight, SET_MAX_DUTY, max,
                                  RETHINK_SETTING_TRY);

    k_mutex_lock(&data->lock, K_FOREVER);
    print_state(sh, data);
    k_mutex_unlock(&data->lock);
    return err;
}

#if IS_ENABLED(CONFIG_RETHINK_BACKLIGHT_TEST)
static int cmd_test(const struct shell *sh, size_t argc, char **argv) {
    struct rethink_backlight_test t;
    int shown = 0;
    bool last = argc > 1 && strcmp(argv[1], "last") == 0;
    bool told = false;

    if (argc > 1 && !last) {
        shell_error(sh, "Expected last, not %s", argv[1]);
        return -EINVAL;
    }

    int err = last ? 0 : rethink_backlight_test_start();

    if (err) {
        shell_error(sh, "Running already");
        return err;
    }
    if (!last) {
        shell_print(sh, "Leave the keyboard alone for up to 30 s; a key press ends the test.");
    }
    shell_print(sh, "Duty  Battery current  Voltage  A full battery lasts");
    do {
        k_msleep(100);
        rethink_backlight_test_get(&t);
        if (t.unplug && !told) {
            shell_print(sh, "USB power didn't switch off. Unplug USB now, plug it in when all four "
                            "white LEDs pulse again, then: backlight test last");
            told = true;
        }
        for (; shown < t.count; shown++) {
            if (shown == 0) {
                shell_print(sh, "Dark: the board takes %u mA, %u mV", t.dark_ma, t.dark_mv);
            }
            shell_print(sh, "%3u %%  %12u mA  %4u mV  %d h", t.steps[shown].duty,
                        t.steps[shown].ma, t.steps[shown].mv,
                        rethink_backlight_test_hours(t.steps[shown].ma));
        }
    } while (t.running);
    if (t.usb_failed[0]) {
        shell_print(sh, "With USB plugged in: %s", t.usb_failed);
    }
    shell_print(sh, "%s", t.result ? t.result : "Not run since the start");
    if (t.done) {
        char advice[96];

        rethink_backlight_test_advice(&t, advice, sizeof(advice));
        shell_print(sh, "Suggested: %s. Now %d %%", advice, setting(SET_MAX_DUTY));
    }
    return 0;
}
#endif

SHELL_STATIC_SUBCMD_SET_CREATE(
    backlight_cmds,
    SHELL_COND_CMD_ARG(CONFIG_RETHINK_BACKLIGHT_TEST, test, NULL,
                       "[last]: battery current at rising duty cycles, and the highest to use; "
                       "last: the last result again",
                       cmd_test, 1, 1),
    SHELL_CMD_ARG(khz, NULL, "<1-100>: PWM frequency in kHz, until reboot", cmd_khz, 2, 0),
    SHELL_CMD_ARG(max, NULL,
                  "<1-" STRINGIFY(DUTY_LIMIT) ">: duty cycle at full brightness, %, until reboot",
                  cmd_max, 2, 0),
    SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(backlight, &backlight_cmds,
                   "Keyboard backlight: brightness, duty cycle, PWM frequency, interlock",
                   cmd_backlight);
#endif

static DEVICE_API(led, backlight_api) = {
    .set_brightness = backlight_set_brightness,
};

static const struct backlight_config config = {
    .pwm = PWM_DT_SPEC_INST_GET(0),
    .power_on_delay_ms = DT_INST_PROP(0, power_on_delay_ms),
#if HAS(enable_gpios)
    .enable = GPIO_DT_SPEC_INST_GET(0, enable_gpios),
#endif
#if SWITCH_VIN
    .vin = DEVICE_DT_GET(DT_INST_PHANDLE(0, vin_supply)),
#endif
};

static struct backlight_data data;

// After rethink,adapter-ctrl, which samples KBD_BL_DTCT
DEVICE_DT_INST_DEFINE(0, backlight_init, NULL, &data, &config, POST_KERNEL,
                      CONFIG_RETHINK_BACKLIGHT_INIT_PRIORITY, &backlight_api);
