/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/sys/util.h>

// Stops this module's own accesses to the nPM1300 (the shell's sampling, the
// USB-C check), for the quiet time before System OFF: an access right before
// it let the system timer wake the nRF54L again at once (src/power.c)
void rethink_pmic_quiet(void);

// Switches BUCK2 off and on if BUCKSTATUS shows it stuck in PWM mode, for the
// battery check (src/pmic.c)
#if IS_ENABLED(CONFIG_RETHINK_BUCK2_RESTART)
void rethink_pmic_buck2_check(void);
#else
static inline void rethink_pmic_buck2_check(void) {}
#endif

// The charger's readings
struct rethink_pmic_battery {
    int mv;
    // Negative: discharging. 0 with USB power and nothing to charge.
    int32_t ua;
    // BCHGCHARGESTATUS, BCHGERRREASON, VBUSINSTATUS
    uint8_t charge;
    uint8_t error;
    uint8_t vbus;
    // As the chip gave the current: ADCIBATMEASSTATUS and 10 bits of 1.12 times
    // the discharge limit
    // A discharge under about 2 mA reads 0, and the chip may mark a reading
    // invalid
    bool ua_valid;
    uint8_t ua_status;
    uint16_t ua_raw;
};

#define RETHINK_PMIC_CHARGE_COMPLETE BIT(1)
#define RETHINK_PMIC_CHARGE_TRICKLE BIT(2)
#define RETHINK_PMIC_CHARGE_CC BIT(3)
#define RETHINK_PMIC_CHARGE_CV BIT(4)
#define RETHINK_PMIC_VBUS_PRESENT BIT(0)
#define RETHINK_PMIC_VBUS_LIMITED BIT(1)
#define RETHINK_PMIC_VBUS_SUSPENDED BIT(4)

// measure: now (about 1 ms); otherwise as the fuel gauge last did, every few
// seconds. An error without a charger, or once powering off.
int rethink_pmic_battery(struct rethink_pmic_battery *b, bool measure);

// Runs the board from the battery with USB plugged in (the nPM1300's suspend
// mode): charging pauses, but VBUSOUT stays up and so does USB. Without a
// battery this cuts the power: check the voltage first. Always switch it back;
// a restart does too.
int rethink_pmic_run_from_battery(bool on);

// The USB input limit in mA, and whether the source offers 1.5 A or 3 A
int rethink_pmic_usb_limit_ma(bool *high);
