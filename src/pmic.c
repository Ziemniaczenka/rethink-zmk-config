/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */
// The nPM1300 PMIC: BUCK1 off at boot, BUCK2 kept out of its stuck state, and
// the "pmic" shell command.
//
// BUCK1 (nPM_out1_3.3V) only feeds the backlight switch Q3. Its VSET1
// resistor starts it at power-on; the board's regulator-boot-off should then
// switch it off, but Zephyr only switches off a buck that reads as on, from
// BUCKSTATUS's power-good bit, and that bit reads 0 for a running BUCK1 (VO1
// at 3.34 V). So BUCK1 stayed on, at the 3.3 V Zephyr sets, and from a cell
// below about 3.4 V it sat in dropout, drawing about 3 mA. An enable and a
// disable leave its reference count as it was and switch it off; the
// backlight (and "adapter vled on") switch it on when they need it.
//
// BUCK2's stuck state: PWM mode with its power good at 0 (BUCKSTATUS 0x20 or
// 0x28 instead of 0x40 or 0x48), about 3 mA more, System OFF included, until
// the input rises above about 3.35 V or USB comes. A change of its voltage
// without headroom brings it: Zephyr's regulator-init-microvolt (3.3 V) at a
// start from 3.2-3.3 V; src/power.c's change to 3.0 V a second later once
// that was gone. Started from 3.2 V without either, BUCK2 isn't in it. The
// nPM1300's anomaly 27 ("Programming BUCK voltage increases current
// consumption", 1 mA) has the same trigger; as PebbleOS found, a buck keeps
// the state until it is switched off and on. Lowering BUCK2 further or
// forcing its hysteretic mode doesn't clear it.
//
// CONFIG_RETHINK_BUCK2_RESTART:
// - At boot, from a cell under CONFIG_RETHINK_BUCK2_LOW_MV, BUCK2 is set to
//   3.0 V and then switched off and on: it starts again at 3.0 V, with
//   headroom. src/power.c keeps it there until the cell is over
//   CONFIG_RETHINK_BUCK2_HIGH_MV, where the change back to 3.3 V has
//   headroom too.
// - At boot and at each battery check (src/power.c, every 10 s, 20 ms after
//   a change), a BUCK2 in PWM mode is switched off and on.
// The two register writes go one after the other; the nRF and the adapter run
// through the gap on the rail's capacitors. If the second write failed, the
// board would stay off until battery and USB are both disconnected.
//
// CONFIG_RETHINK_USB_1500MA: the nPM1300 limits its USB input to the board's
// vbus-limit-microamp (500 mA) at each plug-in. Charging takes 450 mA of it,
// so the backlight's share came out of the charge current. The nPM1300 reads
// the USB-C source's offer on CC1/CC2 (the Control Board wires them to it);
// half a second after USB power comes, an offer of 1.5 A or 3 A raises the
// limit to 1.5 A, the nPM1300's maximum. Unplugging returns it to 500 mA.
//
// rethink_pmic_run_from_battery(): VBUSSUSPEND, for the backlight's self-test
// (src/backlight_test.c). The nPM1300 keeps it until told otherwise, through a
// reset of the nRF too, so it is cleared at boot.
//
// "pmic" shows the bucks' status and the battery current, now and as last
// read on battery (every 2 s), to see the state after plugging in USB, what
// was done to BUCK2, and the USB input limit.

#include <zephyr/device.h>
#include <zephyr/drivers/mfd/npm13xx.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/npm13xx_charger.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/shell/shell.h>

#include <rethink/pmic.h>

#if IS_ENABLED(CONFIG_ZMK_USB)
#include <zmk/event_manager.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>
#endif

LOG_MODULE_REGISTER(rethink_pmic, LOG_LEVEL_INF);

static const struct device *const pmic = DEVICE_DT_GET(DT_NODELABEL(npm1300));
static const struct device *const buck1 = DEVICE_DT_GET(DT_NODELABEL(npm1300_buck1));
static const struct device *const buck2 = DEVICE_DT_GET(DT_NODELABEL(npm1300_buck2));

#if IS_ENABLED(CONFIG_SENSOR)
static const struct device *const charger = DEVICE_DT_GET(DT_NODELABEL(npm1300_charger));
#endif

#define BUCK_BASE 0x04U
#define BUCK2_ENA_SET 0x02U
#define BUCK2_ENA_CLR 0x03U
#define BUCK_STATUS 0x34U
// BUCKSTATUS [5:4]: BUCK2's mode, 2 = PWM
#define BUCK2_MODE(status) (((status) >> 4) & 3U)
#define BUCK_MODE_PWM 2U

#define VBUSIN_BASE 0x02U
#define VBUSIN_SUSPEND 0x03U

// BUCKSTATUS, or a negative error
static int buck_status(void) {
    uint8_t status;
    int err = mfd_npm13xx_reg_read(pmic, BUCK_BASE, BUCK_STATUS, &status);

    return err ? err : status;
}

#if IS_ENABLED(CONFIG_RETHINK_BUCK2_RESTART)

#if defined(CONFIG_RETHINK_BUCK2_LOW_MV) && CONFIG_RETHINK_BUCK2_LOW_MV > 0 &&                     \
    IS_ENABLED(CONFIG_SENSOR)
#define BOOT_LOW_MV CONFIG_RETHINK_BUCK2_LOW_MV
#else
#define BOOT_LOW_MV 0
#endif

#define BUCK2_LOW_UV 3000000
// Restarts in a row that leave BUCK2 in PWM mode before the checks stop
#define MAX_FAILURES 3

static bool ready;

// What was done at boot; statuses negative for none
static struct {
    int mv;    // battery
    int start; // BUCKSTATUS at boot
    int set;   // 5 ms after setting 3.0 V
    int after; // 5 ms after the restart
    bool lowered;
    bool restarted;
} boot = {.mv = -ENODATA, .start = -ENODATA, .set = -ENODATA, .after = -ENODATA};

// The checks since boot (rethink_pmic_buck2_check)
static struct {
    uint32_t count;
    int64_t uptime_ms;
    int before;
    int after;
    int failures;
} restarts = {.before = -ENODATA, .after = -ENODATA};

static bool stuck(int status) { return status >= 0 && BUCK2_MODE(status) == BUCK_MODE_PWM; }

// Off and on; BUCKSTATUS 5 ms later, or a negative error
static int buck2_restart(void) {
    // Nothing else may run between the two writes
    int prio = k_thread_priority_get(k_current_get());

    k_thread_priority_set(k_current_get(), K_HIGHEST_THREAD_PRIO);
    int err = mfd_npm13xx_reg_write(pmic, BUCK_BASE, BUCK2_ENA_CLR, 1U);
    int on = mfd_npm13xx_reg_write(pmic, BUCK_BASE, BUCK2_ENA_SET, 1U);

    if (on) {
        on = mfd_npm13xx_reg_write(pmic, BUCK_BASE, BUCK2_ENA_SET, 1U);
    }
    k_thread_priority_set(k_current_get(), prio);

    if (err || on) {
        return err ? err : on;
    }
    k_msleep(5);
    return buck_status();
}

#if BOOT_LOW_MV > 0
// The charger's own measurement: the fuel gauge has none yet
static int battery_mv(void) {
    struct sensor_value val;
    int err = device_is_ready(charger) ? sensor_sample_fetch(charger) : -ENODEV;

    if (!err) {
        err = sensor_channel_get(charger, SENSOR_CHAN_GAUGE_VOLTAGE, &val);
    }
    return err ? err : val.val1 * 1000 + val.val2 / 1000;
}
#endif

static void buck2_boot(void) {
    boot.start = buck_status();

#if BOOT_LOW_MV > 0
    boot.mv = battery_mv();
    if (boot.mv > 0 && boot.mv < BOOT_LOW_MV) {
        int err = regulator_set_voltage(buck2, BUCK2_LOW_UV, BUCK2_LOW_UV);

        if (err) {
            LOG_WRN("BUCK2 not set to 3.0 V (%d)", err);
        } else {
            boot.lowered = true;
            k_msleep(5);
            boot.set = buck_status();
        }
    }
#endif

    if (boot.lowered || stuck(boot.start)) {
        boot.after = buck2_restart();
        boot.restarted = true;
    }
    // Negative statuses (none, or an error) show as 0xffffff..
    LOG_INF("BUCK2 at boot: battery %d mV, BUCKSTATUS 0x%02x; set to 3.0 V: %s, 0x%02x; "
            "restarted: %s, 0x%02x",
            boot.mv, boot.start, boot.lowered ? "yes" : "no", boot.set,
            boot.restarted ? "yes" : "no", boot.after);
}

void rethink_pmic_buck2_check(void) {
    if (!ready || restarts.failures >= MAX_FAILURES) {
        return;
    }

    int status = buck_status();

    if (!stuck(status)) {
        return;
    }

    int after = buck2_restart();

    restarts.count++;
    restarts.uptime_ms = k_uptime_get();
    restarts.before = status;
    restarts.after = after;
    LOG_WRN("BUCK2 in PWM mode (BUCKSTATUS 0x%02x): restarted, now 0x%02x", status, after);

    if (after < 0 || stuck(after)) {
        if (++restarts.failures >= MAX_FAILURES) {
            LOG_ERR("BUCK2 still in PWM mode after %d restarts: no more", MAX_FAILURES);
        }
    } else {
        restarts.failures = 0;
    }
}
#endif // CONFIG_RETHINK_BUCK2_RESTART

#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)

#define VBUS_START_UA DT_PROP(DT_NODELABEL(npm1300_charger), vbus_limit_microamp)
#define VBUS_HIGH_UA 1500000
// The source settles its offer before it switches VBUS on; this covers the
// nPM1300's detection
#define VBUS_DELAY K_MSEC(500)

// From the last check: the source's offer (0 none, 500000 default USB, 1500000
// for 1.5 A or 3 A; negative: not read) and the limit then set
static struct {
    int32_t offer_ua;
    int32_t limit_ua;
} vbus = {.offer_ua = -ENODATA, .limit_ua = VBUS_START_UA};

static bool vbus_status(enum sensor_attribute_npm13xx_charger attr) {
    struct sensor_value val;

    return sensor_attr_get(charger, (enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_VBUS_STATUS,
                           (enum sensor_attribute)attr, &val) == 0 &&
           val.val1;
}

static void vbus_check(struct k_work *work) {
    struct sensor_value val;

    // Each plug-in starts at the startup limit
    vbus.limit_ua = VBUS_START_UA;
    if (!vbus_status(SENSOR_ATTR_NPM13XX_CHARGER_VBUS_PRESENT)) {
        vbus.offer_ua = 0;
        return;
    }

    int err = sensor_attr_get(charger, SENSOR_CHAN_CURRENT, SENSOR_ATTR_UPPER_THRESH, &val);

    if (err) {
        vbus.offer_ua = err;
        LOG_WRN("USB source's offer not read (%d): input limit %d mA", err,
                VBUS_START_UA / 1000);
        return;
    }
    vbus.offer_ua = (int32_t)sensor_value_to_micro(&val);
    if (vbus.offer_ua >= VBUS_HIGH_UA) {
        sensor_value_from_micro(&val, VBUS_HIGH_UA);
        err = sensor_attr_set(charger, SENSOR_CHAN_CURRENT, SENSOR_ATTR_CONFIGURATION, &val);
        if (err) {
            LOG_WRN("USB input limit not raised (%d)", err);
        } else {
            vbus.limit_ua = VBUS_HIGH_UA;
        }
    }
    LOG_INF("USB source offers %s: input limit %d mA",
            vbus.offer_ua >= VBUS_HIGH_UA ? "1.5 A or 3 A" : "default USB power",
            vbus.limit_ua / 1000);
}

static K_WORK_DELAYABLE_DEFINE(vbus_work, vbus_check);

// Set by rethink_pmic_quiet: no more checks before System OFF
static atomic_t vbus_quiet;

static int vbus_listener(const zmk_event_t *eh) {
    if (!atomic_get(&vbus_quiet)) {
        k_work_reschedule(&vbus_work, VBUS_DELAY);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rethink_pmic_vbus, vbus_listener);
ZMK_SUBSCRIPTION(rethink_pmic_vbus, zmk_usb_conn_state_changed);
#endif // CONFIG_RETHINK_USB_1500MA

// Powering off: rethink_pmic_quiet
static atomic_t quiet;

int rethink_pmic_run_from_battery(bool on) {
    if (!device_is_ready(pmic) || (on && atomic_get(&quiet))) {
        return -ENODEV;
    }

    int err = mfd_npm13xx_reg_write(pmic, VBUSIN_BASE, VBUSIN_SUSPEND, on);

    // Back is what matters
    for (int i = 0; err && !on && i < 5; i++) {
        k_msleep(10);
        err = mfd_npm13xx_reg_write(pmic, VBUSIN_BASE, VBUSIN_SUSPEND, 0U);
    }
    if (err) {
        LOG_ERR("USB input not switched %s (%d)", on ? "off" : "back on", err);
    }
#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)
    if (!on && !atomic_get(&vbus_quiet)) {
        k_work_reschedule(&vbus_work, VBUS_DELAY);
    }
#endif
    return err;
}

#if IS_ENABLED(CONFIG_SENSOR)
#define ADC_BASE 0x05U
#define ADC_IBAT_STATUS 0x10U
// From ADCIBATMEASSTATUS on: the current's bits 9-2 and, in [5:4], 1-0
#define ADC_IBAT_MSB 8
#define ADC_LSB_B 10
#define IBAT_INVALID BIT(4)
#define IBAT_MODE(status) (((status) >> 2) & 3U)
#define IBAT_MODE_DISCHARGE 1U
#define DISCHARGE_LIMIT_UA DT_PROP(DT_NODELABEL(npm1300_charger), dischg_limit_microamp)

// Zephyr's driver takes a reading for a discharge only if the status is exactly
// 0x04, and as 0 mA otherwise. But the datasheet has the charge current's scale
// in the two lowest bits, and that needn't be 0 when charging was just paused.
static int discharge_read(struct rethink_pmic_battery *b) {
    uint8_t adc[ADC_LSB_B + 1];
    int err = mfd_npm13xx_reg_read_burst(pmic, ADC_BASE, ADC_IBAT_STATUS, adc, sizeof(adc));

    if (err) {
        return err;
    }
    b->ua_status = adc[0];
    b->ua_raw = (adc[ADC_IBAT_MSB] << 2) | ((adc[ADC_LSB_B] >> 4) & 3U);
    b->ua_valid = !(b->ua_status & IBAT_INVALID);
    if (b->ua_valid && IBAT_MODE(b->ua_status) == IBAT_MODE_DISCHARGE) {
        b->ua = -(int32_t)((int64_t)b->ua_raw * DISCHARGE_LIMIT_UA * 112 / 100 / 1023);
    }
    return 0;
}

int rethink_pmic_battery(struct rethink_pmic_battery *b, bool measure) {
    struct sensor_value mv, ma, charge, error, vbus_in;

    if (!device_is_ready(charger) || atomic_get(&quiet)) {
        return -ENODEV;
    }

    int err = measure ? sensor_sample_fetch(charger) : 0;

#define GET(_chan, _val)                                                                           \
    err = err ? err : sensor_channel_get(charger, (enum sensor_channel)(_chan), _val)
    GET(SENSOR_CHAN_GAUGE_VOLTAGE, &mv);
    GET(SENSOR_CHAN_GAUGE_AVG_CURRENT, &ma);
    GET(SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &charge);
    GET(SENSOR_CHAN_NPM13XX_CHARGER_ERROR, &error);
    GET(SENSOR_CHAN_NPM13XX_CHARGER_VBUS_STATUS, &vbus_in);
#undef GET
    if (err) {
        return err;
    }
    *b = (struct rethink_pmic_battery){
        .mv = mv.val1 * 1000 + mv.val2 / 1000,
        .ua = (int32_t)sensor_value_to_micro(&ma),
        .charge = charge.val1,
        .error = error.val1,
        .vbus = vbus_in.val1,
    };
    return discharge_read(b);
}
#endif

int rethink_pmic_usb_limit_ma(bool *high) {
#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)
    *high = vbus.offer_ua >= VBUS_HIGH_UA;
    return vbus.limit_ua / 1000;
#else
    *high = false;
    return DT_PROP(DT_NODELABEL(npm1300_charger), vbus_limit_microamp) / 1000;
#endif
}

static int pmic_init(void) {
    // Left on by a reset in the middle of it
    if (device_is_ready(pmic)) {
        mfd_npm13xx_reg_write(pmic, VBUSIN_BASE, VBUSIN_SUSPEND, 0U);
    }

#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)
    // USB plugged in before boot: the nPM1300 has it, ZMK may report it later
    if (device_is_ready(charger)) {
        k_work_schedule(&vbus_work, VBUS_DELAY);
    }
#endif

    if (!device_is_ready(buck1) || !device_is_ready(buck2)) {
        LOG_WRN("Bucks not ready: left as they are");
        return 0;
    }

#if IS_ENABLED(CONFIG_RETHINK_BUCK2_RESTART)
    buck2_boot();
    ready = true;
#endif

    int err = regulator_enable(buck1);

    if (!err) {
        err = regulator_disable(buck1);
    }
    if (err) {
        LOG_WRN("BUCK1 not switched off (%d)", err);
    }
    return 0;
}

// After the regulator and charger drivers (POST_KERNEL), and after
// src/power.c counts the start (APPLICATION 0): BUCK2's restart is a surge
// from the battery input, and a reset in it must count too
SYS_INIT(pmic_init, APPLICATION, 1);

#if IS_ENABLED(CONFIG_SHELL) && IS_ENABLED(CONFIG_SENSOR)

#define SAMPLE_PERIOD K_SECONDS(2)

struct reading {
    int64_t uptime_ms;
    int status; // BUCKSTATUS, or a negative error
    int32_t ua; // battery current, the charger driver's last measurement
    bool current_ok;
};

static struct reading on_battery = {.status = -ENODATA};

static void read_now(struct reading *r) {
    struct sensor_value val;

    r->uptime_ms = k_uptime_get();
    r->status = buck_status();
    // No fetch: the fuel gauge thread fetches, this reads its last result
    r->current_ok = sensor_channel_get(charger, SENSOR_CHAN_GAUGE_AVG_CURRENT, &val) == 0;
    r->ua = r->current_ok ? (int32_t)sensor_value_to_micro(&val) : 0;
}

static void sample(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(sample_work, sample);

static bool usb_powered(void) {
#if IS_ENABLED(CONFIG_ZMK_USB)
    return zmk_usb_is_powered();
#else
    return false;
#endif
}

static void sample(struct k_work *work) {
    if (!usb_powered()) {
        read_now(&on_battery);
    }
    k_work_schedule(&sample_work, SAMPLE_PERIOD);
}

static int sample_init(void) {
    if (device_is_ready(pmic)) {
        k_work_schedule(&sample_work, SAMPLE_PERIOD);
    }
    return 0;
}

SYS_INIT(sample_init, APPLICATION, 2);

static void sample_quiet(void) { k_work_cancel_delayable(&sample_work); }

static const char *const modes[] = {"auto", "hysteretic", "PWM", "?"};

static void print(const struct shell *sh, const char *what, const struct reading *r) {
    if (r->status < 0) {
        shell_print(sh, "%s: no reading (%d)", what, r->status);
        return;
    }

    uint8_t s = r->status;

    // Nordic's map: [1:0] BUCK1MODE, [2] BUCK1PWRGOOD, [3] BUCK1PWMOK, then
    // the same for BUCK2 in [7:4]
    shell_print(sh, "%s (%lld s): BUCKSTATUS 0x%02x", what, r->uptime_ms / 1000, s);
    for (int b = 0; b < 2; b++) {
        uint8_t f = s >> (4 * b);

        shell_print(sh, "  BUCK%d: mode %s, power good %d, PWM %d", b + 1, modes[f & 3],
                    (f >> 2) & 1, (f >> 3) & 1);
    }
    if (r->current_ok) {
        int32_t ua = r->ua < 0 ? -r->ua : r->ua;

        shell_print(sh, "  Battery current: %s%d.%d mA (negative: discharging)",
                    r->ua < 0 ? "-" : "", ua / 1000, ua % 1000 / 100);
    } else {
        shell_print(sh, "  Battery current: no reading");
    }
}

#if IS_ENABLED(CONFIG_RETHINK_BUCK2_RESTART)
// A BUCKSTATUS as text: "0x48", or "-" for none
static const char *status_str(int status, char *buf, size_t len) {
    if (status < 0) {
        return "-";
    }
    snprintk(buf, len, "0x%02x", (uint8_t)status);
    return buf;
}

static void print_buck2(const struct shell *sh) {
    char a[8], b[8], c[8];

    shell_print(sh, "BUCK2 at boot: battery %d mV, BUCKSTATUS %s", boot.mv,
                status_str(boot.start, a, sizeof(a)));
    if (boot.lowered) {
        shell_print(sh, "  set to 3.0 V: %s; restarted: %s", status_str(boot.set, b, sizeof(b)),
                    status_str(boot.after, c, sizeof(c)));
    } else if (boot.restarted) {
        shell_print(sh, "  in PWM mode, restarted: %s", status_str(boot.after, c, sizeof(c)));
    } else {
        shell_print(sh, "  left as it was");
    }
    if (restarts.count == 0) {
        shell_print(sh, "BUCK2 restarts since: none");
    } else {
        shell_print(sh, "BUCK2 restarts since: %u, last at %lld s: %s before, %s after%s",
                    restarts.count, restarts.uptime_ms / 1000,
                    status_str(restarts.before, a, sizeof(a)),
                    status_str(restarts.after, b, sizeof(b)),
                    restarts.failures >= MAX_FAILURES ? " (stopped: it stays in PWM mode)" : "");
    }
}
#endif

#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)
static void print_vbus(const struct shell *sh) {
    if (!vbus_status(SENSOR_ATTR_NPM13XX_CHARGER_VBUS_PRESENT)) {
        shell_print(sh, "USB: no power");
        return;
    }
    if (vbus.offer_ua < 0) {
        shell_print(sh, "USB: source's offer not read (%d)", vbus.offer_ua);
    } else {
        shell_print(sh, "USB: source offers %s",
                    vbus.offer_ua >= VBUS_HIGH_UA ? "1.5 A or 3 A"
                    : vbus.offer_ua > 0           ? "default USB power"
                                                  : "nothing on CC");
    }
    // At the limit, the nPM1300 takes the load's share from the charge current
    shell_print(sh, "  input limit %d mA, reached now: %s", vbus.limit_ua / 1000,
                vbus_status(SENSOR_ATTR_NPM13XX_CHARGER_VBUS_CUR_LIMIT) ? "yes" : "no");
}
#endif

static int cmd_pmic(const struct shell *sh, size_t argc, char **argv) {
    struct reading now;

    if (!device_is_ready(pmic)) {
        shell_error(sh, "nPM1300 not ready");
        return -ENODEV;
    }
    read_now(&now);
    print(sh, "Now", &now);
    print(sh, "Last on battery", &on_battery);
#if IS_ENABLED(CONFIG_RETHINK_BUCK2_RESTART)
    print_buck2(sh);
#endif
#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)
    print_vbus(sh);
#endif
    return 0;
}

SHELL_CMD_REGISTER(pmic, NULL,
                   "nPM1300 bucks (mode, power good, PWM) and battery current, now and as last "
                   "read on battery (every 2 s); BUCK2 at boot and its restarts; USB input limit",
                   cmd_pmic);

#else
static void sample_quiet(void) {}
#endif // CONFIG_SHELL && CONFIG_SENSOR

void rethink_pmic_quiet(void) {
    // Only written when on: this is just before the quiet time
    uint8_t suspended = 0;

    atomic_set(&quiet, 1);
    if (device_is_ready(pmic) &&
        mfd_npm13xx_reg_read(pmic, VBUSIN_BASE, VBUSIN_SUSPEND, &suspended) == 0 && suspended) {
        mfd_npm13xx_reg_write(pmic, VBUSIN_BASE, VBUSIN_SUSPEND, 0U);
    }
    sample_quiet();
#if IS_ENABLED(CONFIG_RETHINK_USB_1500MA)
    atomic_set(&vbus_quiet, 1);
    k_work_cancel_delayable(&vbus_work);
#endif
}
