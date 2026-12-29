# Settings

Settings that change while the keyboard runs, on the Settings page of [ReThink's Studio](studio.md#rethinks-studio).

## The settings

A keyboard shows those of its own parts. The defaults come from Kconfig ([configuration](configuration.md)) or the driver's table. *Advanced* ones are folded away; a click on a group's name folds the group.

| Group | Setting | Default | Range |
| --- | --- | --- | --- |
| Pointing stick | Report rate on battery, with USB power | 80, 100 /s | 10-200 |
| | Sensitivity | 192 | 0-255, 128 is the stick's own |
| | Top speed (IBM sticks) | 150 | 0-255 |
| | Press to select | off | |
| | Middle button scrolls | on | |
| | Scrolling slowness | 20 | 1-255 |
| | Off when unused | 10 min | 0 (never) to 240 |
| | *Negative inertia, drift correction (IBM sticks), reset after power-on, sideways dead zone, slower while still* | | |
| Keys | Debounce, pressing and letting go: longer for a worn key that types twice | 5 ms | 1-50 |
| Fn lock (T480, E480, E580) | F1-F11 without Fn: F1-F11, or the keycap symbols. Fn+Esc switches it | F1-F11 | |
| | After switching on: as it was left, F1-F11, or the symbols | as left | |
| | LED lights: with the symbols, with F1-F11 (as on newer ThinkPads), or never | with the symbols | |
| | LED off when unused, on battery | 180 s | 0 (never) to 1800 |
| Backlight | Brightness of the first step and of the second, in percent of the highest duty cycle | 50, 100 %, E480 40, 80 %, E580 33, 66 % | 10-100 |
| | Off when unused, on battery | 30 s | 0 (never) to 600 |
| | Off when unused, with USB power | never | 0 (never) to 600 |
| | Remember after switching off | off | |
| | *Fading* | 250 ms | 0-2000 |
| | *Highest duty cycle*: what 100 % brightness is. Too high, the supply doesn't keep up: flicker, or a restart. The [self-test](diagnostics.md#backlight-self-test) finds how high a keyboard may go. After a start that was cut short, the backlight stays dark whatever "Remember" says | 10 %, E480 20 %, E580 30 % | 1-50 |
| Status LEDs | Brightness of the white ones, of the RGB one | 80 % | 0-100 |
| | On or off: switching on, switching off, plugging in USB, stick keys, embedded keypad, backlight level, charging, charged, low battery, connected | on | |
| | Connecting, at most | 10 s | 0 (off) to 60 |
| | Profile, once connected | 3 s | 0 (off) to 30 |
| | Battery level key | 3 s | 1-30 |
| | *Error numbers* | 15 s | 0 (off) to 120 |
| | *Low battery under* | 3500 mV | 3300-4000 |
| Keyboard LEDs | Lock LEDs | on | |
| | Off when unused, on battery | 180 s | 0 (never) to 1800 |
| Power | Sleep when unused, on battery | 30 min | 0 (never) to 240 |

A change of a status LED shows itself once: the new brightness, or the animation switched on. The blinking after a [reset with the pairing button](keyboard.md#switch-and-pairing-button) can't be switched off.

## How it is built

| Layer | Where | Knows about |
| --- | --- | --- |
| Drivers | a table each, e.g. `infos[]` in `src/trackpoint.c` | what their settings mean |
| Registry | `include/rethink/settings.h`, `src/settings.c` | values, limits, flash |
| Messages | `proto/rethink/settings.proto`, `src/studio/settings_subsystem.c` | how a setting is described and changed over ZMK Studio's RPC |
| Transport | `patches/zmk/0006`: cormoran's [custom subsystems](https://github.com/cormoran/zmk/wiki/Available-Custom-Studio-RPC-aware-Branches) | bytes to and from a module |
| Page | `rethink-studio`, `src/settings/` | how to draw a number, a switch and a choice |

- **The firmware describes, the page draws.** Name, help, unit, range, choices and default come from the keyboard, so a new setting needs no change in Studio, and any firmware with the subsystem `rethink__settings` gets the page, not only ReThink's.
- **Same life cycle as the keymap.** A change is in effect at once and in flash after Save; Discard goes back to what is in flash. "Restore Stock Settings" resets both. A change made by a key or in the shell (`tp set`) is saved by itself after 3 s, and shows on an open page.
- **Defaults aren't saved.** A setting at its default is deleted from flash, so a new firmware's default reaches whoever didn't change it.
- **Locked as the keymap is.** Reading and changing need the keyboard unlocked.
- **The official Studio** doesn't ask for the subsystem and works as before; ReThink's shows no Settings tab for firmware without it.

## Adding a setting

One entry in the driver's table, and read it with `rethink_setting_get()` where it is used:

```c
[SET_SLEEP_MIN] = {.key = "sleep_min", .name = "Sleep when unused", .unit = "min",
                   .help = "On battery. Any key wakes the keyboard, but isn't typed.",
                   .def = CONFIG_RETHINK_IDLE_SLEEP_MIN, .max = 240,
                   RETHINK_SETTING_ZERO_IS("Never")},
```

A driver's first setting also needs `select RETHINK_SETTINGS` and `RETHINK_SETTINGS_GROUP_DEFINE(id, "key", "Name", table, changed)`; `changed` (or `NULL`) is called when a value changes, but not for those loaded at a start: a timer started before that needs a look at them then (`src/idle_timer.c`). The page shows the groups in the order of their `id`, hence its number. The keys are the names in flash (`rethink/<group>/<setting>`): don't rename them once released. `.advanced` folds a setting away, `.warning` is a line the page shows so that it is seen.

Not for: hardware options (`config/rethink.conf`; a wrong one can drive a pin against a jumper), and limits that protect the cell or the board (the voltages at which the backlight and the keyboard switch off), nor the pairing button's times, the way out of a wrong setting.

## Towards ZMK

Nothing on this path is agreed with ZMK's maintainers. The parts are separate so that each can be proposed by itself:

1. `patches/zmk/0004`, the fixes to Studio over USB: useful to everyone now.
2. Custom subsystems: cormoran's work and theirs to propose. Taken unchanged, so modules and clients made for them also work with this firmware.
3. The settings: if ZMK wants its own subsystem, the messages have nothing of ReThink's in them but the package name. In Studio only `src/settings/settings-rpc.ts` knows the transport. ZMK's plan for one save and discard for everything ([zmk-studio-messages#2](https://github.com/zmkfirmware/zmk-studio-messages/pull/2)) would then replace ours.
