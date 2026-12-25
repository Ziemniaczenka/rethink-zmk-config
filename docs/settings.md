# Settings

Settings that change while the keyboard runs, on the Settings page of [ReThink's Studio](studio.md#rethinks-studio). So far the pointing stick's; Kconfig still gives every default ([configuration](configuration.md)).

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
[MY_SETTING] = {.key = "sleep_min", .name = "Sleep after", .unit = "min",
                .help = "Unused on battery this long, the keyboard switches off.",
                .def = CONFIG_RETHINK_IDLE_SLEEP_MIN, .max = 1440},
```

A driver's first setting also needs `select RETHINK_SETTINGS` and `RETHINK_SETTINGS_GROUP_DEFINE(id, "key", "Name", table, changed)`; `changed` (or `NULL`) is called when a value changes. The keys are the names in flash (`rethink/<group>/<setting>`): don't rename them once released. `.advanced` folds a setting away.

Not for: hardware options (`config/rethink.conf`; a wrong one can drive a pin against a jumper), and limits that protect the cell or the board.

## Towards ZMK

Nothing on this path is agreed with ZMK's maintainers. The parts are separate so that each can be proposed by itself:

1. `patches/zmk/0004`, the fixes to Studio over USB: useful to everyone now.
2. Custom subsystems: cormoran's work and theirs to propose. Taken unchanged, so modules and clients made for them also work with this firmware.
3. The settings: if ZMK wants its own subsystem, the messages have nothing of ReThink's in them but the package name. In Studio only `src/settings/settings-rpc.ts` knows the transport. ZMK's plan for one save and discard for everything ([zmk-studio-messages#2](https://github.com/zmkfirmware/zmk-studio-messages/pull/2)) would then replace ours.
