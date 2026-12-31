# ReThink ZMK config

ZMK firmware for the [ReThink Keyboard](https://github.com/Ziemniaczenka/ReThink_Keyboard): ThinkPad laptop keyboards turned into standalone USB and Bluetooth keyboards, with Framework's Wireless Touchpad Keyboard Control Board and the ReThink adapter.

<img src="https://raw.githubusercontent.com/Ziemniaczenka/ReThink_Keyboard/main/docs/assets/photos/ReThink-51.jpg" width="100%" alt="ReThink keyboard with an E480 keyboard, its backlight on">

**[Install or update (website)](https://ziemniaczenka.github.io/rethink-zmk-config/)** · **[Using the keyboard](docs/keyboard.md)** · **[Change keys and settings (ReThink Studio)](https://ziemniaczenka.github.io/rethink-studio/)** · **[Releases](https://github.com/Ziemniaczenka/rethink-zmk-config/releases)**

> [!IMPORTANT]
> Most of this repository is vibe-coded and may not follow best practices. I test it on my hardware before pushing commits but use it at your own risk.

## Keyboards

The keyboards named first were tested, the T430 only with a faulty one. The others in a row use the same connector and should work with the same firmware.

| Keyboard | Also for (untested) | Status |
| --- | --- | --- |
| **T420** | T410, T510, T520, W510, W520, X220 | [Released](https://github.com/Ziemniaczenka/rethink-zmk-config/releases) |
| **E480** | E485, E490, E495, L380, L390, L480, L490, T480s, T490, T14 G1-G2, P43, P43s, P14s G1-G2 | [Released](https://github.com/Ziemniaczenka/rethink-zmk-config/releases) |
| **E580** | E585, E590, E595, L580, L590, T590, P52, P53, P53s, P72, P73 | Work in progress |
| **T480** | T470, A475, A485 | Work in progress |
| **L420** | L410, L412, L421, L510, L512, L520, SL300, SL410, SL510 | Work in progress |
| **T60** | T61, T400, R60, R61, R400, R500, W500, W700 | Work in progress |
| **T430** | T530, W530, X230 | Work in progress |

- Firmware for those in progress: [build it](docs/building.md). What works on each one: [Shields](docs/shields.md).
- ISO and ANSI keyboards use the same firmware. On the E480, the two extra ISO keys are untested.
- ZMK Studio works on the T420, E480, E580 and T480.
- Not there yet: battery life isn't tuned, and the mute and mic mute LEDs stay dark.

Connectors, backlight and cases for each model: the [compatibility table](https://github.com/Ziemniaczenka/ReThink_Keyboard#compatibility-table) of the hardware.

## Install

1. Open the [update page](https://ziemniaczenka.github.io/rethink-zmk-config/) in a browser on a computer (not Safari) and choose your keyboard.
2. Hold the pairing button while plugging in USB, until the green LED stays on.
3. Press "Update the keyboard" and pick "Daisy Keyboard".

Bluetooth pairings, settings and your keymap stay through an update. If something goes wrong, or to use the command line: [Flashing](docs/flashing.md).

## Change keys and settings

[ReThink Studio](https://ziemniaczenka.github.io/rethink-studio/) changes the keymap and settings from a browser, without flashing. Put the switch on wired, plug in USB, connect, and unlock the keyboard with Fn+ThinkVantage (T420) or Fn+F12 (the others). The official [zmk.studio](https://zmk.studio/) works too, for the keymap only.

More, also on backups and undoing changes: [ZMK Studio](docs/studio.md).

## Documentation

**For using it**

- [Using the keyboard](docs/keyboard.md): the switch and pairing button, Fn keys, pointing stick, LEDs
- [ZMK Studio](docs/studio.md): changing keys, backups, getting back to stock
- [Settings](docs/settings.md): every setting and its default
- [Diagnostics](docs/diagnostics.md): error numbers on the LEDs, the Diagnostics page, crash records
- [Flashing](docs/flashing.md): updating from the browser or the command line

**For working on it**

- [Building](docs/building.md): building, logging, repository layout, making a release
- [Shields](docs/shields.md): each keyboard and tester, mapping a new keyboard
- [Configuration](docs/configuration.md): adapter jumpers and Kconfig options
- [Pointing stick](docs/pointing-stick.md) and [Power](docs/power.md): how they work, with measurements

## Built on

| Project | What it brings | License |
| --- | --- | --- |
| [ZMK #3387](https://github.com/zmkfirmware/zmk/pull/3387) | ZMK's draft port to Zephyr 4.4 | MIT |
| [Framework's Zephyr #2](https://github.com/FrameworkComputer/zephyr/pull/2) | Zephyr 4.5 with the Control Board | Apache-2.0 |
| [framework-cb](https://github.com/Ziemniaczenka/zmk-config-fw-cb), fork of [Shaedil's](https://github.com/Shaedil/zmk-config-fw-cb) | ZMK on the Control Board: USB, mode switch, charger, fuel gauge, signing | MIT, [some parts differ](#license) |

They are pinned in [config/west.yml](config/west.yml) and downloaded at build time, then patched: by framework-cb (see its README) and by [patches/](patches/) here.

<details>
<summary>What the patches here do</summary>

Each patch file starts with the full explanation.

| Patch to ZMK | What it does |
| --- | --- |
| [0001](patches/zmk/0001-pointing-smooth-scrolling-for-hosts-without-the-multiplier.patch) | Smooth scrolling: no more 16 times too fast on computers that don't support it |
| [0002](patches/zmk/0002-pointing-resolution-multiplier-back-to-1-when-the-host-goes.patch) | The same after a computer disconnects and comes back, for example from sleep |
| [0003](patches/zmk/0003-hog-queue-mouse-reports-without-waiting.patch) | A stalled Bluetooth link no longer blocks the firmware until the watchdog resets it |
| [0004](patches/zmk/0004-studio-fix-answers-that-stop-halfway-over-usb.patch) | ZMK Studio over USB: fixes half-loaded pages, hangs and cut-off messages |
| [0005](patches/zmk/0005-studio-tell-what-a-mod-morph-holds.patch) | Tells Studio what a key does with Shift, Ctrl or Alt held; ReThink Studio shows it |
| [0006](patches/zmk/0006-studio-custom-subsystems.patch) | Lets modules add their own messages to Studio's protocol, used for the settings and diagnostics. By [cormoran](https://github.com/cormoran/zmk/wiki/Available-Custom-Studio-RPC-aware-Branches), unchanged |
| [0007](patches/zmk/0007-studio-layer-names-back-on-discard.patch) | Discard in Studio also restores layer names; no false "unsaved changes" |
| [0008](patches/zmk/0008-keymap-layers-by-position.patch) | Lets a module choose the layers a key looks through, used for Fn lock |

| Patch to ZMK Studio's messages | What it does |
| --- | --- |
| [0001](patches/modules/msgs/zmk-studio-messages/0001-behaviors-field-for-what-a-mod-morph-holds.patch) | The message field for ZMK patch 0005 |
| [0002](patches/modules/msgs/zmk-studio-messages/0002-custom-subsystems.patch) | The messages for ZMK patch 0006, also cormoran's |

</details>

## License

This repository is under the [MIT License](LICENSE). The hardware is in [ReThink_Keyboard](https://github.com/Ziemniaczenka/ReThink_Keyboard) under CC BY-SA 4.0.

Built firmware also contains the projects above and Zephyr modules (`hal_nordic`, `mbedtls`, `cmsis` and others), each under its own license. Two parts of framework-cb differ from its MIT license:

- The nRF Fuel Gauge library and its example battery model: Nordic 5-Clause, for use with Nordic Semiconductor devices only.
- `mcuboot-dev-ed25519.pem`, [MCUboot](https://github.com/mcu-tools/mcuboot)'s public development signing key: Apache-2.0.

## Disclaimers

Framework Control Board was provided pre-release by Framework Computer Inc. through Control Board Developer Program.

ThinkPad and TrackPoint are registered trademarks of Lenovo. ReThink is an independent open-source project and is not affiliated with, endorsed by, or certified by Lenovo Group Limited.
