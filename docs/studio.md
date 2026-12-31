# ZMK Studio

Changing the keymap and settings from a browser, without building or flashing, on the T420, T480, E480 and E580. There are two versions:

| | [ReThink Studio](https://ziemniaczenka.github.io/rethink-studio/) | [zmk.studio](https://zmk.studio/), the official one |
| --- | --- | --- |
| Keymap | yes | yes |
| [Settings](settings.md), [diagnostics](diagnostics.md#in-rethink-studio), [export and import](#export-and-import) | yes | no |
| Browsers, on a computer | any with Web Serial: Chrome, Edge, Firefox 151 or later, but not Safari | the same, but in Firefox its keys can't be clicked |
| App, also over Bluetooth | no | [yes](https://zmk.studio/download) |

## Connecting

1. Put the switch on wired and plug in USB.
2. Open Studio, press USB and pick the keyboard.
3. Unlock the keyboard when Studio asks: Fn+ThinkVantage on the T420, Fn+F12 (the star) on the others. It locks again after 10 minutes unused, or when it disconnects.

Over Bluetooth, put the switch on Bluetooth and use the official app (on Linux the browser works too). Studio talks over whichever of the two the keyboard types on.

Builds with the `rethink-usb-log` or `rethink-usb-shell` snippet don't have Studio, as they use its USB serial port.

## Changing something

- **Keymap:** click a key, then choose below what it does. The layers are on the left: the base, Fn and, on the T420, the embedded keypad.
- **Settings** (ReThink Studio): the pointing stick, the backlight, the LEDs, when things switch off and [more](settings.md#the-settings).

A change is in effect at once. **Save** keeps it, **Discard** takes back everything since the last save.

To undo everything, use "Restore Stock Settings" in the menu under the keyboard's name, or [the pairing button](#locked-out).

## What it can change

- What every key does on each layer, Fn and the embedded keypad included; the layers' names and order; two spare layers.
- Besides ZMK's own behaviors, it offers "Pointing Stick" (on/off, recalibrate, press-to-select, what the middle button does, report rate) and "Status LEDs" (battery level). Fn+F8 with its modifiers is "Stick Key", followed by what each does.

The picture shows ISO and ANSI at once, as one firmware runs both: the ISO keyboard's `\` and `#` take a part of the ANSI keyboard's left Shift and Enter. Keys your keyboard lacks do nothing.

## ReThink Studio

[ReThink Studio](https://ziemniaczenka.github.io/rethink-studio/) is a [fork](https://github.com/Ziemniaczenka/rethink-studio) of ZMK Studio. Connecting and remapping work the same; it adds:

- A Settings page: the pointing stick, the backlight, the LEDs, when things switch off when unused, and the keys' debounce ([all of them](settings.md#the-settings)).
- A Diagnostics page: battery, Bluetooth, pointing stick, backlight, the last restart's cause, and a few tests ([what it shows](diagnostics.md#in-rethink-studio)).
- [Export and import](#export-and-import) of the keymap and the settings.
- What a key does with Ctrl, Alt or Shift held, one per line below the keyboard, for keys the keymap gives several actions (Fn+F8). To see only: they are set in the keymap file.
- Names on all keys, also the layer, stick and media ones.
- Keys that can be clicked in Firefox and Zen, too.

To run it from a checkout, with [Node.js](https://nodejs.org/): `npm ci` once, then `npm run dev`, and open <http://localhost:5173>.

## Export and import

Only in [ReThink Studio](#rethink-studio), in the menu under the keyboard's name.

- **Export…** downloads one file with the keymap and the settings, as they are now, saved or not: a backup, or for another keyboard of the same model.
- **Import…** shows first what a file would change and what this keyboard can't take over; tick the keymap, the settings or both. It is in effect at once; Save keeps it, one Undo takes it all back.

A keymap needs a keyboard with as many keys; the settings also go to other models, as far as those have them. Settings that were at their default in the file's keyboard go back to it. Not in the file: Bluetooth pairings, and what is only in the firmware, such as what Fn+F8 does with Ctrl, Alt or Shift.

## Locked out

A keymap without the unlock key can't be changed back in Studio. Hold the Control Board's pairing button and Esc together for 7 s: the stock keymap is back when all LEDs blink three times. The pairing button and Delete do the same for the settings. Both go by the keys' places, whatever the keymap has there, and leave the Bluetooth pairings alone.

## After a firmware update

The keys changed in Studio live in the keyboard's flash and stay through updates; the others follow the new firmware. "Restore Stock Settings" in Studio (which also resets the settings) or the pairing button with Esc puts all of them back to the firmware's.
