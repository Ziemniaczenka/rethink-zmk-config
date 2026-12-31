First release of the ReThink keyboard firmware, for two ThinkPad keyboards on the ReThink adapter and Framework's Wireless Touchpad Keyboard Control Board.

| Keyboard | File |
| --- | --- |
| ThinkPad T420 | `rethink_t420.signed.bin` |
| ThinkPad E480 | `rethink_e480.signed.bin` |

**Install:** open the [update page](https://ziemniaczenka.github.io/rethink-zmk-config/) in a browser on a computer (not Safari), hold the pairing button while plugging in USB until the green LED stays on, and press "Update the keyboard". More, also for the command line: [Flashing a release](https://github.com/Ziemniaczenka/rethink-zmk-config/blob/@TAG@/docs/flashing.md).

## What it does

- Types over USB and Bluetooth, with 4 Bluetooth profiles.
- The pointing stick with its buttons; scrolls with the middle button held.
- The Fn keys as on the keycaps, where a standard key code for them exists. On the E480, Fn+Esc is Fn lock, with its LED.
- The E480's backlight in two steps (Fn+Space).
- Battery level, Bluetooth profile, charging and errors on the Control Board's LEDs.
- The keymap in [ZMK Studio](https://zmk.studio/). [ReThink Studio](https://ziemniaczenka.github.io/rethink-studio/) also has the settings, diagnostics, and export and import.

All keys and what the LEDs mean: [Using the keyboard](https://github.com/Ziemniaczenka/rethink-zmk-config/blob/@TAG@/docs/keyboard.md).

## Good to know

- Battery life isn't tuned yet. The T420's stick alone takes about 24 mA while it is on; Fn+F8 switches it off.
- The mute and mic mute LEDs stay dark.
- On the E480, only the US ANSI keyboard was scanned. The two extra keys of the ISO one are taken from the T480 and untested.
- Bluetooth pairings, settings and a keymap saved in Studio stay through an update.
