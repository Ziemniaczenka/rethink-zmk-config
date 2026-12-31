# Shields

A shield is the firmware for one keyboard. This is how each one is wired and what was tested; what the keys and LEDs do is in [Using the keyboard](keyboard.md). To build one: `.\build.ps1 -Shield <shield>` ([Building](building.md)).

## Keyboards

| Shield | Connector | Tested on | Works | Untested |
| --- | --- | --- | --- | --- |
| [`rethink_t420`](#rethink_t420) | Mezzanine | Norwegian ISO, US ANSI | everything | |
| [`rethink_e480`](#rethink_e480) | FFC2 | US ANSI | everything | the two extra ISO keys |
| [`rethink_e580`](#rethink_e580) | FFC2 | US ANSI | typing, LEDs, stick, backlight | each key one by one, the two extra ISO keys |
| [`rethink_t480`](#rethink_t480) | FFC2 | UK ISO, faulty | typing, Caps Lock LED, stick | backlight; U, I, O, P and J |
| [`rethink_l420`](#rethink_l420) | FFC1 | Norwegian ISO | typing, stick | |
| [`rethink_t60`](#rethink_t60) | Mezzanine | US ANSI | typing | stick, the two extra ISO keys |
| [`rethink_t430`](#rethink_t430) | Mezzanine | Norwegian ISO, faulty | | a working keyboard, backlight |

For testing boards and mapping keyboards: [`rethink_scanner`](#rethink_scanner), [`rethink_hw_tester`](#rethink_hw_tester) and [`rethink_bare_tester`](#rethink_bare_tester).

## What the keyboards share

- **Name:** "ReThink" and the model, over USB and Bluetooth, e.g. "ReThink T420".
- **Matrix:** the adapter's, with only the positions the keyboard has. Fn is on HOTKEY, the power button on PWRSWITCH; it sends nothing.
- **Keymap:** each key sends the standard code of its position, so the computer's keyboard layout decides the characters. Keycap functions without a standard key code do nothing: battery, wireless, camera, hibernate, ThinkLight, zoom, eject.
- **Embedded keypad** (L420, T420, T60): the digits on 7-9, U-O, J-L and M, and `/ * - +` on 0, P, `;` and `/` (UK ISO legends), whatever the computer's Num Lock.
- **Mic mute** sends F20, which Linux takes as mic mute.
- **LEDs:** Caps Lock and Num Lock follow the computer. On battery they go off after 3 minutes unused, until the next key or stick movement (`CONFIG_RETHINK_LOCK_LEDS_IDLE_OFF_S`). The power, mute and mic mute LEDs stay dark.
- **Pointing stick:** a mouse, see [Pointing stick](pointing-stick.md). TP1 at 5 V on Mezzanine and FFC1. TP2 at 3.3 V on FFC2 (adapter JP7, JP8, JP9 at 1-2, `CONFIG_RETHINK_TP2_SUPPLY_3V3`), without press-to-select.

To see `position: N` for each key in the log, build with `-Snippet rethink-usb-log`.

## Backlight

On the T480, E480, E580 and T430. The adapter's boost supplies it (BL_5V), with PWM on P1.17.

| Keyboard | Duty cycle, low and high | Battery current |
| --- | --- | --- |
| E480 | 8 and 16 % | 57 mA at 10 %, 122 at 16 % |
| E580 | 10 and 20 % | 53 mA at 10 %, 93-100 at 20 % |
| T480, T430 | 5 and 10 % | not measured |

- **Highest duty cycle** (`CONFIG_RETHINK_BACKLIGHT_MAX_DUTY`): 20 % on the E480, 30 % on the E580, else 10 %. The supply limits it: the E480 is near its limit at 20 %. The [self-test](diagnostics.md#backlight-self-test) finds how high a keyboard may go. This and the two steps are [settings](settings.md#the-settings).
- **Interlock:** it lights only when the keyboard grounds KBD_BL_DTCT (`bl-detect-gpios`), as backlit ones do.
- **Unused:** on battery it goes off after 30 s, and on again at the next key, stick movement or button. With USB power it stays on.
- **Low battery:** under 3.4 V it goes off, so that the keyboard itself runs longer. It can be switched on again with USB power or over 3.5 V.
- **After a start** it is off; `CONFIG_RETHINK_BACKLIGHT_RESTORE=y` brings back the last step.
- **In the shell,** `backlight` shows its state; `backlight khz <1-100>` and `backlight max <1-50>` change the PWM frequency and the highest duty cycle until reboot.

## Each keyboard

### `rethink_t420`

Mezzanine, 2x20 pins. ISO keyboards have 96 keys, ANSI ones 95; the layout `t420_layout` holds all 97 positions, so one firmware runs either. They differ in three: ANSI has `\` above Enter, ISO has `#` left of Enter and `\` right of the left Shift.

- **Keep JP3 open:** the keyboard's ID pins (Mezzanine 25, 27, 29) meet the adapter's backlight PWM, GND and BL_5V.
- **Caps Lock LED** on Mezzanine 21, stick on 37-40.

### `rethink_e480`

FFC2: the 40-pin matrix cable and the 12-pin cable. The same keys in the same places as the [T480](#rethink_t480)'s; all 84 of the ANSI keyboard were scanned.

### `rethink_e580`

FFC2: the 40-pin matrix cable and the 12-pin cable. As the [T480](#rethink_t480) with a numpad: the layout `rethink_e580_layout`, 107 positions, with the numpad on DRV16/17 and SENSE2/3 x DRV9/11/12.

- **Numpad:** sends keypad codes, so the computer's Num Lock picks digits or navigation. Its top row sends keypad `=`, `(`, `)` and Backspace; Windows ignores the brackets.
- **Backlight:** silent at the 50 kHz used. Measurements: [Keyboard power](https://github.com/Ziemniaczenka/ReThink_Keyboard/blob/main/docs/keyboard_power.md).

### `rethink_t480`

FFC2: the 36-pin matrix cable and the 12-pin cable (stick, backlight). The layout `rethink_t480_layout` has 86 positions, all where the T420 has them.

- **Assumed positions:** on the scanned keyboard U, I, O and P never registered and J did at the lightest touch. Those five and the ANSI `\` above Enter are the T420's.
- **Pin 36** of the matrix cable is KBD_ID, on DRV16, which the matrix leaves alone.
- **Stick buttons** come over the matrix cable (pins 33-35) to the adapter and on to the stick.
- **Not assigned:** Bluetooth (F10) and keyboard settings (F11).

### `rethink_l420`

FFC1: the 30-pin matrix cable in J4, the stick's 8-pin cable in J5. The layout `l420_layout` has the ISO keyboard's 85 keys. No backlight and no LEDs.

### `rethink_t60`

Mezzanine, 2x20 pins: the classic 7-row keyboard with narrow navigation keys. As the [T420](#rethink_t420), with the layout `t60_layout`: 94 keys on ANSI, 96 with ISO's two. Win has a position of its own (SENSE2 x DRV11), and there is no mic mute key, backlight or LED.

- **Keep JP3 open,** as on the T420.
- **Fn** returns through Mezzanine 36, which the T60's mainboard grounds. The adapter drives it low (`gnd-gpios`), in System OFF too.
- **Stick buttons** are in the T60's palm rest, not on the keyboard: click by pressing the stick, which Alt+Fn+F8 switches on.

### `rethink_t430`

Mezzanine, 2x20 pins, with or without backlight. As the [T420](#rethink_t420), with the layout `t430_layout`, 91 positions. ISO `#` and ANSI `\` share one, which gives `#` under a UK layout. No embedded keypad.

- **Assumed positions:** the scanned keyboard (04Y0499) had DRV4 open, so 6, 7, Y, U, H, J, N and M never registered, and DRV5 shorted to DRV8. Those keys are at their T420 positions.
- **JP3: close it for a backlit T430 only.** It puts BL_5V on Mezzanine 29, which other Mezzanine keyboards may ground.
- **Backlight detection** is on Mezzanine 21, the Caps Lock LED's pin on the T420; the T430 has no such LED. PWM is on 25.

## Mapping a keyboard

### `rethink_scanner`

Maps a keyboard's matrix: which SENSE and DRV lines each key connects. Build it with the `rethink-usb-shell` snippet.

- **Matrix:** the adapter's whole matrix, as in `rethink_hw_tester`. No key sends anything, so presses don't type into the host; the log shows `Row: r, col: c` for each.
- **Nothing powered for the keyboard:** no backlight (BUCK1 stays off from boot), no status LEDs, TP_3V3 and the charge pump off. Of the `adapter` commands, use only `status`, `in`, `int` and `shorts` with a keyboard connected.
- **LEDMICMUTE held low** (`gnd-gpios`): T60-class keyboards return Fn through Mezzanine 36, which their mainboard grounds, so Fn registers only with it low (`adapter shorts` with Fn held: HOTKEY shorted to LEDMICMUTE). On T420, T430 and FFC2 keyboards the mic mute LED there lights.
- **Name:** "ReThink Scanner".

Mapping a keyboard:

1. With all power removed, connect the keyboard (checks: [First keyboard](https://github.com/Ziemniaczenka/ReThink_Keyboard/blob/main/docs/adapter_bringup.md#5-first-keyboard) in the bring-up procedure), then plug in USB.
2. Optional: write a layout file. One line per physical row, keys left to right, as ZMK key codes; a key without one gets a label in brackets. For example:
   ```text
   ESC F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 F11 F12
   GRAVE N1 N2 N3 N4 N5 N6 N7 N8 N9 N0 MINUS EQUAL BSPC
   [FN] LCTRL LGUI LALT SPACE RALT
   ```
3. Close any terminal on the board's serial port and run one of:
   ```powershell
   python scripts\matrix_scan.py --layout l420.txt   # asks for each key by name
   python scripts\matrix_scan.py --name l420         # press the keys row by row, Enter ends a row
   ```
   The port is found by ZMK's USB IDs (otherwise `--port COMx`). On the PC's keyboard, Enter skips the key asked for, `u` undoes the last one and `q` finishes. After the layout, the script takes keys the layout missed as extras.
4. The script prints which SENSE and DRV lines the keyboard uses and writes to `out\`: `<name>_transform.dtsi` (matrix transform in physical order), `<name>.keymap` (keymap skeleton: `&kp` for key codes, `&none` for labels), `<name>_scan.json` and the raw log.

Watching the matrix, for a keyboard whose keys misbehave or to check every key of a new one: with the same setup, `python scripts\matrix_view.py` draws the matrix in the terminal (112 characters wide) and marks each position: pressed now, held for more than 3 s now or before (a key that registers at the lightest touch, a short), already held when the log started, chatter (a press within 30 ms of the last release, or shorter), pressed before, not yet. Below it, the problems in words and the last events. `--shield rethink_t420` takes key names from a shield with the same matrix and lists the keys not pressed yet; `--log out\t480_iso_scan.log` shows a saved log (the live one goes to `out\matrix_view.log`). The firmware blocks ghost keys, so they don't show.

A keyboard shield includes `rethink_adapter_matrix.dtsi` without the full layout and defines its own physical layout with that transform, as `rethink_l420` does: ZMK sizes the keymap for the largest physical layout enabled. The matrix drives and reads only the columns and direct keys that an enabled transform maps, so a keyboard without keys on DRV16/17 or without HOTKEY/PWRSWITCH saves those I2C transfers on every scan.

## Test firmware

### `rethink_hw_tester`

Tests the ReThink adapter. Everything from `rethink_bare_tester` except its matrix, plus the following:

- **Matrix:** the adapter's whole matrix (`rethink_adapter_matrix.dtsi`, driver `rethink,matrix`, with every position in `rethink_adapter_full_layout.dtsi`): SENSE0-7 by DRV0-14 on the Control Board and DRV15-17 on the expander, plus HOTKEY and PWRSWITCH as direct keys in row 8. Row r, column c = position r*18 + c; HOTKEY and PWRSWITCH are 144 and 145. Columns are open-drain and ghost keys are blocked, as diodeless ThinkPad matrices need. Every position sends a different key (see the keymap), and the log shows `position: N` for each press. Without a keyboard, short a SENSE pin to a DRV pin, e.g. on the Mezzanine connector SENSE0 (pin 5) to DRV15 (pin 30) for position 15, or HOTKEY (pin 1) to GND (pin 34) for 144. Without the adapter, the Control Board part still works on the header.
- **Adapter detection:** probes the PCAL6416A at 0x20 on `i2c22` (first switching on TP_3V3 if the expander runs from it, JP10 2-3). If it doesn't answer, it logs `ReThink adapter not found` and carries on without it.
- **Status LEDs** *(needs adapter)*: all five, as on an FFC2 keyboard with a numpad. At boot, Fn lock/power, mute, mic mute, Caps Lock and Num Lock light one after another, then all together, then go off. After that, Caps Lock and Num Lock follow the host's lock state. A lit LED pulls its expander pin low; an unlit one rests on the expander's pull-up.
- **Idle expander pins** *(needs adapter)*: every pin nothing drives rests on the expander's pull-up (`idle-gpios` in `rethink_adapter.dtsi`), also in System OFF, since a floating input draws up to 80 µA from LED_3V3. TP1/TP2_RST rest on the pull-down instead: R14/R22 go to the pointing stick supplies, which float while off.
- **Backlight power chain:** nPM1300 BUCK1 (if it is the VLED_BL source) → P3.11 (VLED_BL to the adapter) → BOOST_EN (expander P0_1) → PWM 50 kHz on P1.17 (silent on the E580), duty cycle = brightness × `CONFIG_RETHINK_BACKLIGHT_MAX_DUTY`. The chain is on only while the brightness is above 0.
- **Backlight interlock:** KBD_BL_DTCT (expander P1_7) is read with the pull-up enabled at boot and again each time the backlight switches on; a backlit keyboard pulls it low. The pull-up then stays on unless the pin is low. Without a detected backlit keyboard (or without the adapter), the backlight stays locked and logs `Backlight locked`. Triple-press the pairing button to unlock it until reboot (this tester only, `CONFIG_RETHINK_BACKLIGHT_TAP_UNLOCK`: keyboards unlock only for a detected backlit keyboard).
- **Pairing button:** a tap acts 0.4 s later than on the keyboards, to tell it apart from the triple press above.
- **Keymap:** row 0 (KSI0) × KSO0..4 are backlight toggle, down (20 % steps), up, Caps Lock and Num Lock. The backlight starts on at 40 %.
- **Name:** "ReThink HW Test" (BLE names are limited to 16 characters).

Test on a bare Control Board (build with `-Snippet rethink-usb-log` to watch the log):

1. Boot. The log shows `ReThink adapter not found`, `Ready: VLED_BL from BUCK1, max duty 10%`, then `Backlight locked: backlit keyboard unknown`.
2. Triple-press the pairing button. The log shows `Backlight unlocked`, `Adapter missing: BOOST_EN not driven` and `Power chain on`. VLED_BL is now on the 6-pin connector, and P1.17 (KSO17 on the header) carries 40 % × 10 % = 4 % PWM, which reads about 0.13 V on a multimeter.
3. Short KSI0 to KSO1 (down) or KSO2 (up) to change the duty cycle; KSO0 toggles the backlight. Off logs `Power chain off`, and VLED_BL and PWM drop to 0.

### Adapter bring-up shell

Build with `.\build.ps1 -Shield rethink_hw_tester -Snippet rethink-usb-shell` and open the board's USB serial port in a terminal program. The `adapter` commands switch the adapter's supplies one at a time, for an adapter without a keyboard. They bypass the backlight interlock, so don't use them with a keyboard connected, except `status`, `in`, `int` and `shorts`, which only read pins or pull single lines low. The full procedure, with expected readings, is [docs/adapter_bringup.md](https://github.com/Ziemniaczenka/ReThink_Keyboard/blob/main/docs/adapter_bringup.md) in the hardware repository.

| Command | Does |
| --- | --- |
| `adapter status` | TP_3V3, VLED_BL, INT and the level of every expander pin |
| `adapter tp on\|off` | TP_3V3 (P3.12), off from boot. `off` switches the charge pump off first (PUMP_EN low) |
| `adapter pump on\|off` | PUMP_EN: charge pump TP_5V. `on` is refused while TP_3V3 is off: the LM2775's EN must stay within 0.3 V of its supply |
| `adapter vled on\|off` | VLED_BL to the adapter: BUCK1 (if it is the source) and P3.11 |
| `adapter boost on\|off` | BOOST_EN: backlight boost BL_5V (needs VLED_BL) |
| `adapter pwm <0-100>` | Duty cycle on P1.17, limited to `CONFIG_RETHINK_BACKLIGHT_MAX_DUTY` |
| `adapter pin <name> 0\|1\|z\|u\|d` | An expander pin driven low or high, released, or released with its 100 kΩ pull-up or pull-down. Names as in `adapter status` |
| `adapter in` | HOTKEY, PWRSWITCH and KBD_BL_DTCT, read with pull-ups |
| `adapter int [s]` | Waits for INT (P3.06) while an input is shorted to GND, then checks that reading the inputs releases it |
| `adapter shorts` | Drives the 40 lines to the keyboard connectors low one at a time and reports lines that follow (shorted) or are low at rest. The matrix is suspended meanwhile |

Zephyr's `i2c` and `gpio` shells are included too, e.g. `i2c scan i2c@c8000` (only 0x20 should answer). The `gpio` shell covers the Control Board ports only: the expander has no Zephyr GPIO driver (see `include/rethink/expander.h`).

### `rethink_bare_tester`

Tests a bare Control Board; no adapter needed. The switch, pairing button, LEDs and power-off work as on the keyboards ([Using the keyboard](keyboard.md), [Power off](power.md#power-off)); the keyboards' shields are built on this one.

- **Matrix:** 8x15 on the header pins the adapter uses: KSI0-7 (P0.00-P0.07) by KSO0-14 (P1.00, P1.01, P1.18, P1.19, P1.04-P1.14). Columns are driven low and rows pulled up, as on the ThinkPad matrices. Short a KSI pin to a KSO pin to press a key. Each position sends a different key (row r, column c = position r*15 + c, see the keymap). KSO15/16 (P1.15/P1.16, pointing stick) and KSO17 (P1.17, backlight PWM) are left out.
- **Pairing button** on P3.10, **USB/Bluetooth switch** on P3.05, both outside the matrix.
- **P3.11** (Framework's backlight PWM) is disabled. On ReThink it enables the adapter's backlight boost converter.
- **Name:** "ReThink Tester".
