# ZMK Studio

[ZMK Studio](https://zmk.dev/docs/features/studio) changes the keymap from a browser or its app, without building or flashing. On `rethink_t420`, `rethink_e480`, `rethink_t480` and `rethink_e580`; not in builds with the `rethink-usb-log` or `rethink-usb-shell` snippet, which use its USB serial port.

## Connecting

1. **Over USB:** the mode switch on wired, then [zmk.studio](https://zmk.studio/) in Chrome or Edge ([not Firefox or Zen](#rethinks-studio)), or the [app](https://zmk.studio/download). Pick the keyboard's serial port.
   **Over Bluetooth:** the mode switch on Bluetooth, connected to the computer; the app only (on Linux the browser too).
   Studio talks over whichever of the two the keyboard types on.
2. Unlock the keyboard when Studio asks:

   | Keyboard | Unlock |
   | --- | --- |
   | T420 | Fn+ThinkVantage |
   | E480, T480, E580 | Fn+F12 (the star) |

   It locks again after 10 minutes unused, or when it disconnects.

## What it can change

- What every key does on each layer, Fn and the embedded keypad included; the layers' names and order; two spare layers.
- Besides ZMK's own behaviors, it offers "Pointing Stick" (on/off, recalibrate, press-to-select, what the middle button does, report rate) and "Status LEDs" (battery level). Fn+F8 with its modifiers is "Stick Key", followed by what each does.
- Settings, such as the stick's speed or the LEDs: only in [ReThink's Studio](#rethinks-studio).

The picture shows ISO and ANSI at once, as one firmware runs both: the ISO keyboard's `\` and `#` take a part of the ANSI keyboard's left Shift and Enter. Keys your keyboard lacks do nothing.

## ReThink's Studio

[ReThink Studio](https://ziemniaczenka.github.io/rethink-studio/) is a [fork](https://github.com/Ziemniaczenka/rethink-studio) of ZMK Studio. Connecting and remapping work the same; it adds:

- A Settings page: the pointing stick, the backlight, the LEDs, when things switch off when unused, and the keys' debounce ([all of them](settings.md#the-settings)). In effect at once, kept with Save, like the keymap. Needs firmware from 2026-12-25 or later.
- A Diagnostics page: battery, Bluetooth, pointing stick, backlight, the last restart's cause, and a few tests ([what it shows](diagnostics.md#in-rethinks-studio)). Needs firmware from 2026-12-28 or later.
- [Export and import](#export-and-import) of the keymap and the settings.
- What a key does with Ctrl, Alt or Shift held, one per line below the keyboard, for keys the keymap gives several actions (Fn+F8). To see only: they are set in the keymap file. Needs firmware from 2026-12-25 or later.
- Names on all keys, also the layer, stick and media ones.
- Firefox and Zen: zmk.studio's keys have no width there, so only their letters show and can't be clicked.

To run it from a checkout, with [Node.js](https://nodejs.org/): `npm ci` once, then `npm run dev`, and open <http://localhost:5173>.

## Export and import

Only in [ReThink's Studio](#rethinks-studio), in the menu under the keyboard's name.

- **Export…** downloads one file with the keymap and the settings, as they are now, saved or not: a backup, or for another keyboard of the same model.
- **Import…** shows first what a file would change and what this keyboard can't take over; tick the keymap, the settings or both. It is in effect at once; Save keeps it, one Undo takes it all back.

A keymap needs a keyboard with as many keys; the settings also go to other models, as far as those have them. Settings that were at their default in the file's keyboard go back to it. Not in the file: Bluetooth pairings, and what is only in the firmware, such as what Fn+F8 does with Ctrl, Alt or Shift.

## Locked out

A keymap without the unlock key can't be changed back in Studio. Hold the Control Board's pairing button and Esc together for 7 s: the stock keymap is back when all LEDs blink three times. The pairing button and Delete do the same for the settings. Both go by the keys' places, whatever the keymap has there, and leave the Bluetooth pairings alone.

## After a firmware update

The keys changed in Studio live in the keyboard's flash and stay through updates; the others follow the new firmware. "Restore Stock Settings" in Studio (which also resets the settings) or the pairing button with Esc puts all of them back to the firmware's.
