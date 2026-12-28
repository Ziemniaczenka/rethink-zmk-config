# Using the keyboard

What the shields come with. Everything on the keys can be changed in [ZMK Studio](../README.md#zmk-studio), on the keyboards that have it.

## Switch and pairing button

Both are on the Control Board.

| Do this | What happens |
| --- | --- |
| Switch on Bluetooth | Types over Bluetooth; over USB while no Bluetooth host is connected and USB is plugged in |
| Switch on wired | Types over USB, Bluetooth is off. Without USB the keyboard switches itself off after 3 s: this is the off switch |
| Tap the pairing button | Next of the 4 Bluetooth profiles, one per white LED. A profile that blinks is ready to be paired |
| Hold it 3 s, then let go | Forgets the active profile's computer, to pair another one. Remove the keyboard on the old computer too |
| Hold it with **Esc** for 7 s | The stock keymap, also when the key that unlocks Studio is gone. All LEDs blink three times |
| Hold it with **Delete** for 7 s | The stock settings. All LEDs blink three times |
| Hold it while plugging in USB | The bootloader, for [flashing](../README.md#flashing): let go once the green LED lights |
| Hold it 10 s with USB plugged in | The same |

Tapping and the 3 s hold need the switch on Bluetooth. Esc and Delete go by their place on the keyboard, whatever the keymap has there, and leave the Bluetooth pairings alone. A hold over 10 s without USB does nothing, as it may be a bag pressing the button.

On battery, the keyboard sleeps after 30 minutes unused; any key wakes it, but isn't typed.

## Fn keys

Fn is the bottom-left key. It does what the keycaps show, where a standard key code for it exists. F1-F12 are F1-F12 without Fn.

**Fn lock** (T480, E480, E580): Fn+Esc swaps the two for F1-F11, so they do what the keycaps show without Fn, and are F1-F11 with it. The LED on Esc lights meanwhile. F12 isn't swapped: with Fn it unlocks ZMK Studio. In the [settings](settings.md#the-settings): what they do after switching on, when the LED lights and for how long.

| Function | T420, T60 | L420 | T430 | T480, E480, E580 |
| --- | --- | --- | --- | --- |
| Pointing stick on, off | Fn+F8 | Fn+F8 | Fn+F5 | Fn+F8 |
| Recalibrate it, hands off the stick | Ctrl+Fn+F8 | Ctrl+Fn+F8 | Ctrl+Fn+F5 | Ctrl+Fn+F8 |
| Middle button scrolls, or is a plain one | Shift+Fn+F8 | Shift+Fn+F8 | Shift+Fn+F5 | Shift+Fn+F8 |
| Press-to-select: pressing the stick clicks | Alt+Fn+F8 | Alt+Fn+F8 | Alt+Fn+F5 | (the stick lacks it) |
| Battery level on the white LEDs | ThinkVantage | Fn+C | ThinkVantage | Fn+C |
| Unlock ZMK Studio | Fn+ThinkVantage (T420) | | | Fn+F12 (star) |
| Fn lock | | | | Fn+Esc |
| Embedded keypad on, off | Fn+ScrLk | Fn+F10 | | |
| Keyboard backlight: low, high, off | | | Fn+Space | Fn+Space |
| Screen brightness down, up | Fn+End, Fn+Home | Fn+Delete, Fn+Home | Fn+F8, Fn+F9 | Fn+F5, Fn+F6 |
| Mute, volume down, volume up | own keys | | own keys | Fn+F1, F2, F3 |
| Mic mute (F20) | own key (T420) | | own key | Fn+F4 |
| Previous, play/pause, next | Fn+Left, Down, Right | Fn+Left, Down, Right | Fn+F10, F11, F12 | |
| Stop | Fn+Up | Fn+Up | | |
| Lock (Win+L) | Fn+F2 | Fn+F2 | Fn+F3 | |
| Sleep, the computer | Fn+F4 | Fn+F4 | Fn+F4 | Fn+4 |
| Displays (Win+P) | Fn+F7 | Fn+F7 | Fn+F7 | Fn+F7 |
| Settings (Win+I) | | | | Fn+F9 |
| Snipping tool (Win+Shift+S) | | | | Fn+PrtSc |
| Browser back, forward | keys beside Up | Fn+PgUp, Fn+PgDn | | |
| PrtSc | own key | Fn+Insert | own key | own key |
| SysRq (Alt+PrtSc) | Fn+PrtSc | Fn+F1 | Fn+S | Fn+S |
| Pause | own key | Fn+F11 | Fn+P | Fn+P |
| Break (Ctrl+Pause) | Fn+Pause | Fn+Esc | Fn+B | Fn+B |
| ScrLk | own key | Fn+F9 | Fn+K | Fn+K |

On the E580's numpad, Fn+`=` opens the calculator and Fn+Backspace sleeps. More on each keyboard: [Shields](shields.md).

## Pointing stick

Hold the middle button and push the stick to scroll; a click of it without a push is a middle click. With Fn held it does the opposite for that press: drags where it would scroll. After 10 minutes unused the stick switches off, and the next key starts it again. More: [Pointing stick](pointing-stick.md).

## LEDs

| The LEDs show | Meaning |
| --- | --- |
| One white pulses | Connecting to that profile's computer |
| One white blinks fast | That profile is free: pair it on the computer |
| One white and blue for 3 s | Connected |
| White as a bar | The battery level, a quarter each: after switching on, plugging in USB and with the battery key |
| Amber, breathing | Charging |
| Green, breathing slowly | Charged |
| Green, steady | The bootloader |
| Red flash every 5 s | Low battery |
| Red with white ones, blinking | An [error number](diagnostics.md#errors-on-the-leds) |

The short ones after a key are in [Feedback to keys](diagnostics.md#feedback-to-keys). Each can be switched off in the [settings](settings.md#the-settings).
