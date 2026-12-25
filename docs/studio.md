# ZMK Studio

[ZMK Studio](https://zmk.dev/docs/features/studio) changes the keymap from a browser or its app, without building or flashing. On `rethink_t420`, `rethink_e480`, `rethink_t480` and `rethink_e580`; not in builds with the `rethink-usb-log` or `rethink-usb-shell` snippet, which use its USB serial port.

## Connecting

1. **Over USB:** the mode switch on wired, then [zmk.studio](https://zmk.studio/) in Chrome or Edge, or the [app](https://zmk.studio/download). Pick the keyboard's serial port.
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
- Besides ZMK's own behaviors, it offers "Pointing Stick" (on/off, recalibrate, press-to-select, what the middle button does, report rate) and "Status LEDs" (battery level). The stick's modifiers on Fn+F8 are "Stick Key (Fn+F8)".
- Not settings such as the stick's speed, timeouts or LED brightness: those are `tp set` in the shell or [Kconfig options](configuration.md).

The picture shows ISO and ANSI at once, as one firmware runs both: the ISO keyboard's `\` and `#` take a part of the ANSI keyboard's left Shift and Enter. Keys your keyboard lacks do nothing.

## After a firmware update

Once saved in Studio, the keymap lives in the keyboard's flash and stays through updates, so a new firmware's keymap doesn't show until "Restore Stock Settings" in Studio.
