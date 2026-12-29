# Configuration

How the adapter and Control Board are assembled ([Hardware options](#hardware-options), `config/rethink.conf`) and the firmware's Kconfig options.

## Hardware options

[config/rethink.conf](../config/rethink.conf) describes how the adapter and Control Board are assembled: jumpers, fitted parts, and where the backlight power comes from. ZMK applies it to every shield whose name starts with `rethink_` (it also looks for `<shield prefix>.conf` in `config/`), locally and in CI. The defaults match a stock adapter and Control Board; change the lines that differ on yours.

| Option | Default | Hardware | Effect |
| --- | --- | --- | --- |
| `CONFIG_RETHINK_EXPANDER_SUPPLY_LED_3V3` / `_TP_3V3` | LED_3V3 | Adapter JP10 | With TP_3V3, P3.12 is switched on before the expander is probed and stays on |
| `CONFIG_RETHINK_PUMP_EN_TIED` | n | Adapter JP1 closed | PUMP_EN (P0_0) left as an input |
| `CONFIG_RETHINK_BOOST_FITTED` | y | U4 (n on Mezz_no_BL, FFC1) | n: the backlight is never powered |
| `CONFIG_RETHINK_BOOST_EN_TIED` | n | Adapter JP2 closed | BOOST_EN (P0_1) left as an input |
| `CONFIG_RETHINK_BACKLIGHT_SUPPLY_BUCK1` / `_VBAT` / `_VSYS` | BUCK1 | Control Board R62 / R59 (VBAT) / VSYS on the next revision | BUCK1: the regulator is switched with the backlight |
| `CONFIG_RETHINK_BACKLIGHT_MAX_DUTY` | 10 (range 1-50), 20 on `rethink_e480`, 30 on `rethink_e580` | | Duty cycle at 100 % brightness, to stay within the supply's current. 10 % until a keyboard is measured; the E580 takes about 5 mA from the battery per 1 %, the E480 about 10. The default of the setting [Highest duty cycle](settings.md#the-settings), which goes up to 50; `backlight max` changes it until reboot |
| `CONFIG_RETHINK_TP1_SUPPLY_5V` / `_3V3` | 5V | Adapter JP6 (+ JP4, JP5) | Read by the pointing stick driver |
| `CONFIG_RETHINK_TP2_SUPPLY_3V3` / `_5V` | 3V3 | Adapter JP7 (+ JP8, JP9) | Read by the pointing stick driver |
| `CONFIG_RETHINK_TP2_RESET_PULL_UP` / `_DOWN` | pull-up | Adapter R22 / R23 | Read by the pointing stick driver |
| `CONFIG_RETHINK_MCUBOOT_NEEDS_POWER_CYCLE` | y | Factory MCUboot (Framework's daisy branch before 2026-10-16) | The recovery hold power-cycles through the nPM1300; n: soft reset |

The expander pin map, the jumpers and which keyboard uses which pin are in the hardware repository: [docs/pinouts/io_expander.md](https://github.com/Ziemniaczenka/ReThink_Keyboard/blob/main/docs/pinouts/io_expander.md).

What a keyboard has (status LEDs, KBD_BL_DTCT pin, backlight) is set by its shield, not here: shields list their LEDs on `&rethink_adapter` and include `rethink_backlight.dtsi` only when the keyboard is backlit.

## Kconfig options

Those that are also a [setting](settings.md#the-settings) are only its default.

| Option | Default | Description |
| --- | --- | --- |
| `CONFIG_RETHINK_PAIRING_BUTTON` | y | Pairing button: tap = next profile, hold = clear profile, triple tap = unlock backlight (hardware tester) |
| `CONFIG_RETHINK_PAIRING_BUTTON_HOLD_MS` | 3000 | Hold time to clear (on release) |
| `CONFIG_RETHINK_PAIRING_BUTTON_RESET_MS` | 7000 | Hold time with Esc or Delete for the stock keymap or settings |
| `CONFIG_RETHINK_PAIRING_BUTTON_USB_RECOVERY` | y | Bootloader when the button is held while plugging in USB, also with a battery connected |
| `CONFIG_RETHINK_PAIRING_BUTTON_RECOVERY_MS` | 10000 | Hold time to reboot into the bootloader with USB plugged in, 0 = off; without USB power a hold this long is ignored |
| `CONFIG_RETHINK_SETTINGS_STUDIO` | y with Studio | The [settings](settings.md) in ReThink's Studio |
| `CONFIG_RETHINK_DIAG` | y with Studio | The [diagnostics](diagnostics.md#in-rethinks-studio) in ReThink's Studio |
| `CONFIG_RETHINK_POWER` | y | Power off (System OFF with everything off) and its reasons below; `power` shell commands |
| `CONFIG_RETHINK_LOW_BATTERY_OFF_MV` | 3300 | Power off on battery below this voltage, until USB; 0 = never |
| `CONFIG_RETHINK_BACKLIGHT_LOW_BATTERY_OFF_MV` | 3400 | Backlight off on battery under this voltage (three readings 10 s apart); it can be switched on again with USB power or 100 mV over it, never by itself; 0 = never |
| `CONFIG_RETHINK_LOW_BATTERY_SHIP_MODE` | y | That power-off in the nPM1300's ship mode (everything off) instead of System OFF |
| `CONFIG_RETHINK_BUCK2_LOW_MV` | 3550 | BUCK2 at 3.0 V under this battery voltage, out of dropout (about 3 mA); 0 = never switched |
| `CONFIG_RETHINK_BUCK2_HIGH_MV` | 3650 | BUCK2 at 3.3 V again over this battery voltage |
| `CONFIG_RETHINK_RESET_LOOP_OFF` | 3 | Ship mode at a start on battery after this many resets in a row (a start counts until 30 s up); 0 = never |
| `CONFIG_RETHINK_PMIC` | y | BUCK1 off at boot (the board's boot-off doesn't take); `pmic` shell command |
| `CONFIG_RETHINK_BUCK2_RESTART` | y | From a cell under `CONFIG_RETHINK_BUCK2_LOW_MV`, BUCK2 set to 3.0 V at boot and switched off and on; at boot and each battery check, a BUCK2 stuck in PWM mode switched off and on |
| `CONFIG_RETHINK_USB_1500MA` | y | USB input limit 1.5 A when a USB-C source offers 1.5 A or 3 A (the nPM1300's CC detection), else the board's 500 mA |
| `CONFIG_RETHINK_IDLE_SLEEP_MIN` | 30 | Power off after this long unused on battery, until a key, USB or the switch; 0 = never |
| `CONFIG_RETHINK_WIRED_OFF` | y | System OFF in wired mode while USB is unplugged |
| `CONFIG_RETHINK_WIRED_OFF_DELAY_MS` | 3000 | Delay before powering off |
| `CONFIG_RETHINK_PAIRING_BUTTON_TAP_WINDOW_MS` | 400 with `RETHINK_BACKLIGHT_TAP_UNLOCK`, else 0 | Maximum gap between taps; 0: a tap acts at once (no triple tap) |
| `CONFIG_RETHINK_CB_LEDS` | y | Control Board LEDs over PWM: errors, low battery, charging, battery level, connecting, profile (src/cb_leds.c; replaces framework-cb's `CONFIG_FRAMEWORK_CB_STATUS_LED`, which the shields set to n) |
| `CONFIG_RETHINK_CB_LEDS_WHITE_BRIGHTNESS` | 80 | White LEDs at full, % duty |
| `CONFIG_RETHINK_CB_LEDS_RGB_BRIGHTNESS` | 80 | RGB LED at full, % duty |
| `CONFIG_RETHINK_CB_LEDS_PROFILE_S` | 3 | How long the profile (and blue, when connected) shows |
| `CONFIG_RETHINK_CB_LEDS_CONNECTING_S` | 10 | Longest connecting animation |
| `CONFIG_RETHINK_CB_LEDS_ERROR_S` | 15 | How long an [error number](diagnostics.md#errors-on-the-leds) shows, after it occurs and after plugging in USB |
| `CONFIG_RETHINK_CB_LEDS_LOW_BATTERY_MV` | 3500 | Red flash every 5 s on battery under this |
| `CONFIG_RETHINK_ADAPTER` | if `rethink,adapter-ctrl` in DT | Adapter bring-up, status LEDs, BOOST_EN, KBD_BL_DTCT |
| `CONFIG_RETHINK_ADAPTER_LED_SELFTEST` | n | Light each status LED in turn at boot |
| `CONFIG_RETHINK_LOCK_LEDS_IDLE_OFF_S` | 180 | Caps Lock and Num Lock LEDs off after this long unused on battery (1.7-3.4 mA each), lit again by the next input; on USB power they stay lit; 0 = never |
| `CONFIG_RETHINK_FN_LOCK` | if `rethink,behavior-fn-lock` in DT | Fn lock, `&fnl`: `rethink_fn_lock.dtsi` on the FFC2 shields |
| `CONFIG_RETHINK_FN_LOCK_LED_IDLE_OFF_S` | 180 | Its LED off after this long unused on battery, as the lock LEDs; 0 = never |
| `CONFIG_RETHINK_ADAPTER_TEST` | n | `adapter` shell commands for bring-up (set by the `rethink-usb-shell` snippet) |
| `CONFIG_RETHINK_MATRIX` | if `rethink,matrix` in DT | Matrix with expander columns, direct keys and ghost-key blocking |
| `CONFIG_RETHINK_BACKLIGHT` | if `rethink,backlight` in DT | Backlight power chain, PWM and interlock (use with `CONFIG_ZMK_BACKLIGHT`) |
| `CONFIG_RETHINK_BACKLIGHT_LOW_PCT`, `CONFIG_RETHINK_BACKLIGHT_FULL_PCT` | 50, 100; 40, 80 on `rethink_e480`; 33, 66 on `rethink_e580` | The two steps of Fn+Space, in % of `CONFIG_RETHINK_BACKLIGHT_MAX_DUTY`; the defaults of their [settings](settings.md#the-settings) |
| `CONFIG_RETHINK_BACKLIGHT_TEST` | y with Studio or a shell | The [backlight self-test](diagnostics.md#backlight-self-test) |
| `CONFIG_RETHINK_BACKLIGHT_RAMP_MS` | 250 | Brightness changes (Fn+Space, idle, power-off) ramp over this long, even in perceived brightness; 0 = at once |
| `CONFIG_RETHINK_BACKLIGHT_RESTORE` | n | The backlight's last step at each start (ZMK saves it 3 s after a change, `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE`); n: each start as the first (`CONFIG_ZMK_BACKLIGHT_ON_START`, off on the FFC2 shields). Either way it stays off until the settings are loaded |
| `CONFIG_RETHINK_BACKLIGHT_IDLE_OFF_S` | 30 | Backlight off after this long without a key, the stick or a button, on battery; the next one lights it again; 0 = never |
| `CONFIG_RETHINK_BACKLIGHT_USB_IDLE_OFF_S` | 0 | The same on USB power |
| `CONFIG_RETHINK_BACKLIGHT_TAP_UNLOCK` | y on `rethink_hw_tester`, else n | Triple tap of the pairing button unlocks the backlight until reboot, bypassing KBD_BL_DTCT |
| `CONFIG_RETHINK_TRACKPOINT` | if `rethink,trackpoint` in DT | Pointing stick power, reset, PS/2 link and pointing |
| `CONFIG_RETHINK_TRACKPOINT_IDLE_OFF_MIN` | 10 | Minutes with neither the stick nor a key used before the stick is powered off; 0 = never |
| `CONFIG_RETHINK_TRACKPOINT_GUARD` | y | After a switch-on on battery that reset the board (a mark in flash), the stick stays off at the next boot until USB power or `&tp TP_ON` |
| `CONFIG_RETHINK_TRACKPOINT_SAMPLE_RATE` | 80 | Reports per second on battery (10, 20, 40, 60, 80, 100, 200); `tp set rate` and the keys change it (kept in flash) |
| `CONFIG_RETHINK_TRACKPOINT_SAMPLE_RATE_USB` | 100 | Reports per second while USB powers the keyboard; `tp set rate_usb` |
| `CONFIG_RETHINK_TRACKPOINT_SLOW_IDLE` | n | Experimental: 80 reports/s after 2 s without movement, the set rate from the next movement packet |
| `CONFIG_RETHINK_TRACKPOINT_SENSITIVITY` | 192 | The stick's force scale (×1.5; 128 = ×1.0, its power-on value); `tp set sensitivity` |
| `CONFIG_RETHINK_TRACKPOINT_NEG_INERTIA` | 6 | The stick's negative inertia, 0 off; `tp set inertia` |
| `CONFIG_RETHINK_TRACKPOINT_SPEED` | 150 | The stick's upper plateau speed (about 667 counts/s; power-on 97, 439 counts/s); `tp set speed` |
| `CONFIG_RETHINK_TRACKPOINT_DRIFT_TIME` | 10 | Hands-off time before drift correction, 107 ms steps (1.07 s; power-on 5); `tp set drift_time` |
| `CONFIG_RETHINK_TRACKPOINT_PRESS_TO_SELECT` | n | Pressing the stick clicks; `tp set press_to_select` |
| `CONFIG_RETHINK_TRACKPOINT_SCROLL` | y | Middle button held: the stick scrolls; the middle button clicks only without movement |
| `CONFIG_RETHINK_TRACKPOINT_MIDDLE_SCROLL` | y | Start with the middle button scrolling; n: a plain middle button. `tp set middle_scroll`, Shift+Fn+F8 |
| `CONFIG_RETHINK_TRACKPOINT_SCROLL_DIVISOR` | 20 | Stick counts per wheel step; `tp set scroll_divisor` |
| `CONFIG_RETHINK_TRACKPOINT_SCROLL_H_DEAD_ZONE` | 2 | Sideways counts per report that don't scroll; `tp set scroll_dead_zone` |
| `CONFIG_ZMK_POINTING_SMOOTH_SCROLLING` (ZMK's) | y with scrolling | The wheel in sixteenths of a step for hosts that set the HID Resolution Multiplier |
| `CONFIG_RETHINK_TRACKPOINT_SHELL` | y with a shell | `tp` shell commands |
| `CONFIG_RETHINK_BLE_SHELL` | y with a shell | `ble conn`: the Bluetooth connection interval; `ble log`: the connections since boot and the last reset's cause |
| `CONFIG_RETHINK_RESET_DIAG` | y with a shell or Studio | Reset cause, and a record of a fatal error (then an immediate reboot) or, with a shell, a work queue stall for after the reset; `diag crash`, `diag stall` |

Hardware options: see [Hardware options](#hardware-options) above.

framework-cb adds `CONFIG_FRAMEWORK_CB_MODE_SWITCH`, `CONFIG_FRAMEWORK_CB_STATUS_LED`, `CONFIG_FRAMEWORK_CB_FUEL_GAUGE` and `CONFIG_FRAMEWORK_CB_WATCHDOG`. See its [README](https://github.com/Ziemniaczenka/zmk-config-fw-cb).
