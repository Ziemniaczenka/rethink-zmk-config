# ReThink ZMK config

ZMK firmware for the [ReThink Keyboard](https://github.com/Ziemniaczenka/ReThink_Keyboard): ThinkPad keyboard modules driven by the Framework Wireless Touchpad Keyboard Control Board (nRF54LM20A + nPM1300) through the ReThink adapter.

> Work in progress. Shields so far: the testers `rethink_bare_tester` and `rethink_hw_tester`, the matrix scanner `rethink_scanner`, and the keyboards `rethink_l420`, `rethink_t60`, `rethink_t420`, `rethink_t430`, `rethink_t480`, `rethink_e480` and `rethink_e580`.

> [!IMPORTANT]
> Most of this repository is vibe-coded and may not follow best practices. I test it on my hardware before pushing commits but use it at your own risk.

## Using the keyboard

What the shields come with. Everything on the keys can be changed in [ZMK Studio](#zmk-studio), on the keyboards that have it.

### Switch and pairing button

Both are on the Control Board.

| Do this | What happens |
| --- | --- |
| Switch on Bluetooth | Types over Bluetooth; over USB while no Bluetooth host is connected and USB is plugged in |
| Switch on wired | Types over USB, Bluetooth is off. Without USB the keyboard switches itself off after 3 s: this is the off switch |
| Tap the pairing button | Next of the 4 Bluetooth profiles, one per white LED. A profile that blinks is ready to be paired |
| Hold it 3 s, then let go | Forgets the active profile's computer, to pair another one. Remove the keyboard on the old computer too |
| Hold it with **Esc** for 7 s | The stock keymap, also when the key that unlocks Studio is gone. All LEDs blink three times |
| Hold it with **Delete** for 7 s | The stock settings. All LEDs blink three times |
| Hold it while plugging in USB | The bootloader, for [flashing](#flashing): let go once the green LED lights |
| Hold it 10 s with USB plugged in | The same |

Tapping and the 3 s hold need the switch on Bluetooth. Esc and Delete go by their place on the keyboard, whatever the keymap has there, and leave the Bluetooth pairings alone. A hold over 10 s without USB does nothing, as it may be a bag pressing the button.

On battery, the keyboard sleeps after 30 minutes unused; any key wakes it, but isn't typed.

### Fn keys

Fn is the bottom-left key. It does what the keycaps show, where a standard key code for it exists. F1-F12 are F1-F12 without Fn.

| Function | T420, T60 | L420 | T430 | T480, E480, E580 |
| --- | --- | --- | --- | --- |
| Pointing stick on, off | Fn+F8 | Fn+F8 | Fn+F5 | Fn+F8 |
| Recalibrate it, hands off the stick | Ctrl+Fn+F8 | Ctrl+Fn+F8 | Ctrl+Fn+F5 | Ctrl+Fn+F8 |
| Middle button scrolls, or is a plain one | Shift+Fn+F8 | Shift+Fn+F8 | Shift+Fn+F5 | Shift+Fn+F8 |
| Press-to-select: pressing the stick clicks | Alt+Fn+F8 | Alt+Fn+F8 | Alt+Fn+F5 | (the stick lacks it) |
| Battery level on the white LEDs | ThinkVantage | Fn+C | ThinkVantage | Fn+C |
| Unlock ZMK Studio | Fn+ThinkVantage (T420) | | | Fn+F12 (star) |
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

On the E580's numpad, Fn+`=` opens the calculator and Fn+Backspace sleeps. More on each keyboard: [Shields](docs/shields.md).

### Pointing stick

Hold the middle button and push the stick to scroll; a click of it without a push is a middle click. With Fn held it does the opposite for that press: drags where it would scroll. After 10 minutes unused the stick switches off, and the next key starts it again. More: [Pointing stick](docs/pointing-stick.md).

### LEDs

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
| Red with white ones, blinking | An [error number](docs/diagnostics.md#errors-on-the-leds) |

The short ones after a key are in [Feedback to keys](docs/diagnostics.md#feedback-to-keys). Each can be switched off in the settings below.

## ZMK Studio

The keymap and the settings from a browser, without building or flashing: on the T420, T480, E480 and E580. More: [ZMK Studio](docs/studio.md).

1. Put the switch on wired and plug in USB.
2. Open Studio in Chrome or Edge, press USB and pick the keyboard:
   - [zmk.studio](https://zmk.studio/), the official one, changes the keymap.
   - ReThink's own also has the settings, and works in Firefox. It isn't online yet: [how to run it](docs/studio.md#rethinks-studio).
3. Unlock the keyboard when Studio asks: Fn+ThinkVantage on the T420, Fn+F12 on the others.
4. **Keymap:** click a key, then choose below what it does. The layers are on the left: the base, Fn and, on the T420, the embedded keypad.
   **Settings:** the pointing stick, how long until things switch off, the backlight, the LEDs and more ([all of them](docs/settings.md#the-settings)).
5. A change is in effect at once. **Save** keeps it, **Discard** takes back everything since the last save.

To undo everything: "Restore Stock Settings" in the menu under the keyboard's name, or the pairing button with Esc (keymap) or Delete (settings). A keymap saved in Studio stays through firmware updates, so a new firmware's keymap shows only after that.

## Documentation

| Document | Contents |
| --- | --- |
| [Shields](docs/shields.md) | The testers, the matrix scanner and the keyboards: matrix, keymap, LEDs, buttons; the adapter bring-up shell; mapping a keyboard |
| [ZMK Studio](docs/studio.md) | Changing the keymap and settings from a browser: connecting, unlocking, what it can change |
| [Settings](docs/settings.md) | Every setting, how they are built, adding one |
| [Flashing a release](docs/flashing.md) | Updating the firmware from the browser or with `flash.ps1`, without building; making a release |
| [Pointing stick](docs/pointing-stick.md) | Power, the PS/2 link, pointing, scrolling, report rate, settings, keys, `tp` commands, the stick's own settings |
| [Power](docs/power.md) | Power off (wired mode, low battery, unused, resets in a row), the nPM1300 on the Control Board, the stick's switch-on surge |
| [Configuration](docs/configuration.md) | Hardware options (`config/rethink.conf`: jumpers, fitted parts) and Kconfig options |
| [Diagnostics](docs/diagnostics.md) | Error numbers and feedback on the LEDs, `ble conn`, `ble log`, fatal error and stall records, `diag` |
| [Roadmap](docs/roadmap.md) | Status, measurements and what comes next |

## Software stack

All pinned by commit in [config/west.yml](config/west.yml):

| Project | Source | Why |
| --- | --- | --- |
| ZMK | [zmkfirmware/zmk#3387](https://github.com/zmkfirmware/zmk/pull/3387) (`petejohanson/zmk`) | Draft port of ZMK to Zephyr 4.4; matrix scanning uses Zephyr's input API |
| Zephyr | [FrameworkComputer/zephyr#2](https://github.com/FrameworkComputer/zephyr/pull/2) | Zephyr 4.5 with the `framework_wireless_tp_kb` board |
| framework-cb | [Ziemniaczenka/zmk-config-fw-cb](https://github.com/Ziemniaczenka/zmk-config-fw-cb), fork of [Shaedil/zmk-config-fw-cb](https://github.com/Shaedil/zmk-config-fw-cb) | ZMK board variant `framework_wireless_tp_kb/nrf54lm20a/cpuapp/zmk`: USB HID on Zephyr's `device_next` stack, USB/Bluetooth mode switch, charger, fuel gauge, watchdog, MCUboot signing, and the patches that let ZMK #3387 build on Zephyr 4.5 |

The patches from framework-cb (its README says what each one does) and from `patches/` here are applied to the ZMK, Zephyr and ZMK Studio message checkouts at build time. Nothing is edited by hand. The patches here:

| Patch | What it does |
| --- | --- |
| `zmk/0001-pointing-smooth-scrolling-for-hosts-without-the-multiplier.patch` | Smooth scrolling (`CONFIG_ZMK_POINTING_SMOOTH_SCROLLING`): the input listener divides the wheel's sixteenths by what the host's Resolution Multiplier leaves to do, but reported the undivided value; it now reports the divided one. And the multiplier now starts at 1, not 16, until the host sets it, so a host without Resolution Multiplier support (which never sets it) gets whole steps instead of 16 times the scrolling |
| `zmk/0002-pointing-resolution-multiplier-back-to-1-when-the-host-goes.patch` | The multiplier a host set stayed for its Bluetooth profile or USB after it disconnected; a host back from sleep that didn't set it again then scrolled 16 times too far until a reboot. Now reset to 1 when the Bluetooth connection drops or USB is unplugged; a host with Resolution Multiplier support sets it again when it connects |
| `zmk/0003-hog-queue-mouse-reports-without-waiting.patch` | ZMK's pointing input listener sends a mouse report per input event from the system work queue, and each waited up to 100 ms for room in the Bluetooth report queue. While the link stalls, the queue stays full and the work queue ran nothing else until the link dropped, long enough for the watchdog to reset the board. Now queued without waiting, the oldest report dropped when the queue is full |
| `zmk/0004-studio-fix-answers-that-stop-halfway-over-usb.patch` | ZMK Studio over USB: with Zephyr's `device_next` stack its serial port called back without end after the first answer, which left almost no time to prepare the next ones, so Studio showed parts of its interface or none; unlocking or changing something during an answer could hang the keyboard until the watchdog reset it; an answer could lose its last byte, and requests over 30 bytes their end. Fixes all four, with larger buffers |
| `zmk/0005-studio-tell-what-a-mod-morph-holds.patch` | A key that does something else with Shift, Ctrl or Alt held (a mod-morph, such as Fn+F8) told ZMK Studio only its name; it now also tells its modifiers and what it does with and without them. [ReThink's Studio](docs/studio.md#rethinks-studio) shows them, the official one skips them |
| `zmk/0006-studio-custom-subsystems.patch` | Lets a module add messages of its own to ZMK Studio's protocol. cormoran's [custom Studio protocol](https://github.com/cormoran/zmk/wiki/Available-Custom-Studio-RPC-aware-Branches), unchanged; ReThink's [settings](docs/settings.md) use it, the official Studio ignores it |
| `modules/msgs/zmk-studio-messages/0001-behaviors-field-for-what-a-mod-morph-holds.patch` | The field for that in ZMK Studio's message definitions |
| `modules/msgs/zmk-studio-messages/0002-custom-subsystems.patch` | The messages for `zmk/0006`, also cormoran's |

## Requirements (Windows)

- Docker Desktop
- For flashing over USB: `mcumgr`, installed with [Go](https://go.dev/dl/):
  ```powershell
  go install github.com/apache/mynewt-mcumgr-cli/mcumgr@latest
  ```
- For the matrix scripts only: Python 3 with pyserial (`python -m pip install pyserial`)

No Zephyr SDK or west on the host. Builds run in the image from [docker/Dockerfile](docker/Dockerfile) (ZMK's `zmk-build-arm:4.4-branch` with Zephyr SDK 1.0.1, plus Zephyr 4.5's Python requirements and `imgtool`).

## Building

```powershell
.\build.ps1                                   # default shield: rethink_bare_tester
.\build.ps1 -Snippet rethink-usb-log          # with logs on a USB serial port
.\build.ps1 -Snippet framework-cb-uart-log    # with logs on the header UART
.\build.ps1 -Shield <shield> -Pristine        # clean build directory
.\build.ps1 -Update                           # west update after editing config/west.yml
.\build.ps1 -Menuconfig                       # menuconfig of the last build
.\build.ps1 -Shell                            # bash inside the build container
.\build.ps1 -RebuildImage                     # rebuild the Docker image
.\build.ps1 -FrameworkCb ..\zmk-config-fw-cb  # build with a local framework-cb checkout
.\build.ps1 -CmakeArgs "-DCONFIG_ZMK_SLEEP=y" # extra CMake arguments
.\build.ps1 -Snippet rethink-usb-log -Flash   # build, then flash (see Flashing)
```

The output is `out\<shield>[-<snippet>].signed.bin`, signed for Framework's MCUboot, and its `.elf` beside it, also kept as `out\elf\<artifact>-<end of code>.elf` (the last 10 per artifact) for looking up the addresses of a reset record.

How it works:

- `build.ps1` builds the Docker image if needed (it is tagged by a hash of `docker/`) and runs [scripts/build.sh](scripts/build.sh) in it.
- The west workspace (ZMK, Zephyr, modules, build directories, about 4 GB) lives in the Docker volume `rethink-zmk-ws`. The first build fills it. This repository is mounted at `/repo`.
- `scripts/build.sh` runs `west update` whenever `config/west.yml` has changed, applies the patches, and calls `west build`.

To remove the workspace: `docker volume rm rethink-zmk-ws`.

To browse the ZMK and Zephyr sources from Windows (for reading: `scripts/build.sh` resets the ZMK and Zephyr checkouts whenever it re-applies the patches), open the volume through Docker Desktop's WSL share, e.g. with *File > Add Folder to Workspace* in VS Code:

```text
\\wsl.localhost\docker-desktop\mnt\docker-desktop-disk\data\docker\volumes\rethink-zmk-ws\_data
```

It contains `zmk/`, `zephyr/`, `modules/` (framework-cb, HALs) and `build/<artifact>/` (generated `zephyr.dts`, `.config`, `compile_commands.json`). The path is the one used by current Docker Desktop releases with the WSL 2 backend. The dev container below shows the same files at `/zmk-ws`.

### Dev container

[.devcontainer/devcontainer.json](.devcontainer/devcontainer.json) opens this repository in the same image, with the same `rethink-zmk-ws` volume at `/zmk-ws`. In VS Code: *Dev Containers: Reopen in Container*, then:

```bash
scripts/build.sh                                  # SHIELD, SNIPPET, BOARD, CMAKE_ARGS from env
SNIPPET=rethink-usb-log scripts/build.sh --pristine
```

ZMK and Zephyr sources are under `/zmk-ws` inside the container.

### GitHub Actions

[.github/workflows/build.yml](.github/workflows/build.yml) builds the same Docker image and runs the same `scripts/build.sh` for each entry in [build.yaml](build.yaml). The signed images are uploaded as artifacts.

## Flashing

The board ships with MCUboot with USB serial recovery:

1. Hold the pairing button while plugging in USB, and keep holding it until the green LED lights and a USB serial port appears (`USB\VID_32AC&PID_0034`). With USB plugged in already, holding it for 10 s does the same; firmware from before 2026-12-25 with a battery connected knows only that. With a battery, plugging in does not reset the board, so the firmware does: it has the nPM1300 power-cycle it, because the factory MCUboot ignores the button after a software reset (fixed in Framework's `daisy` branch on 2026-10-16, commit `c4a29622f1`, but not in the bootloader shipped on the boards).
2. Flash:

```powershell
.\flash.ps1                                                     # usage and the images in out\
.\flash.ps1 -Shield rethink_bare_tester                         # out\rethink_bare_tester.signed.bin
.\flash.ps1 -Shield rethink_bare_tester -Snippet rethink-usb-log
.\flash.ps1 -File path\to\image.signed.bin
.\flash.ps1 -Shield rethink_bare_tester -Port COM7              # explicit port
.\build.ps1 -Snippet rethink-usb-log -Flash                     # build, then flash that image
.\flash.ps1 -Reset                                              # leave the bootloader without flashing
```

The factory MCUboot can only be left by a reset command over the port (`-Reset`) or by removing power: the pairing button and the mode switch do nothing in recovery. Framework's `daisy` branch can leave recovery when a switch moves (`BOOT_SERIAL_EXIT_GPIO`, 2026-10-16), but the keyboard board doesn't enable it yet.

`flash.ps1` sends 1024-byte SMP packets (`-Mtu 1024`, about 4 KB/s). mcumgr's default packet size gives about 1 KB/s; use `-Mtu ''` to fall back to it.

The port is found automatically by its USB ID. If no board is in recovery mode, or more than one is, the script lists the serial ports and exits; pass `-Port` in that case.

MCUboot only starts reading from the port after the host sets DTR/RTS, which `mcumgr` doesn't do on Windows. `flash.ps1` opens the port once with DTR/RTS set before uploading. If you call `mcumgr` directly and it hangs at 0%, this is the cause.

Images are signed with MCUboot's public development key (`root-ed25519.pem`), which Framework's bootloader accepts. Anyone can sign images with it.

## Logging

| Snippet | Output | Notes |
| --- | --- | --- |
| `rethink-usb-log` | Second USB serial port next to the keyboard | Disables ZMK Studio (same CDC ACM port). Messages from before the port is opened may be lost. |
| `rethink-usb-shell` | Same port, as a Zephyr shell with the log | As `rethink-usb-log`, plus the `adapter` bring-up commands, the `log` commands (filters, see below) and the `i2c`, `gpio` and `regulator` shells. See [Adapter bring-up shell](docs/shields.md#adapter-bring-up-shell). |
| `framework-cb-uart-log` | Header UART: TX P2.02, RX P2.00, 115200 baud | Keeps the UART receiver on (battery drain). |
| `rethink-profiling` | (no log of its own) | For power profiling from a bench supply into the battery input: charging off, so USB plugged in for the shell doesn't charge into the supply; low-battery cut-off at 3.0 V instead of 3.3 V, under the EFM32 kit's 3.24-3.27 V (less under a running stick) and still there to try ship mode on a bench supply. With the shell: `-Snippet rethink-usb-shell,rethink-profiling` (several snippets separated by commas). With a pointing stick, put a reservoir capacitor across the battery input at the board, 1000 µF for the T420 on the EFM32 kit ([switch-on surge](docs/power.md#pointing-stick-switch-on-surge)). |

All of them log at ZMK debug level. The USB driver logs only warnings (at info level it logged every receive buffer). In the shell, `log enable inf zmk` hides ZMK's debug lines (keys, HID reports, the connection details) and keeps the rest, such as `rethink_ble`'s connection events (`ble log`); `log enable dbg zmk` brings them back, `log disable <module>` silences one (`rethink_trackpoint`, `fuel_gauge`, ...) and `log status` lists them.

## Repository layout

```text
.
├── build.ps1 / flash.ps1        Host scripts (Windows)
├── scripts/build.sh             Build steps, shared by build.ps1, dev container and CI
├── scripts/matrix_scan.py       Maps a keyboard's matrix (rethink_scanner)
├── scripts/matrix_view.py       Shows the matrix live: stuck keys, chatter, keys not pressed yet
├── scripts/test_flash_page.mjs  Tests the browser flashing page's protocol code (Node)
├── docker/                      Build image
├── .devcontainer/               VS Code dev container
├── .github/workflows/build.yml  CI, matrix in build.yaml
├── config/west.yml              West manifest (pinned)
├── config/rethink.conf          Hardware options (jumpers, fitted parts)
├── zephyr/module.yml            This repository as a Zephyr module
├── CMakeLists.txt, Kconfig      Module sources and options (CONFIG_RETHINK_*)
├── src/                         Pairing button, Control Board LEDs, adapter control, expander
│                                registers, matrix, bring-up commands, backlight,
│                                idle timers (backlight, lock LEDs), pointing stick and
│                                its key behavior, power off (wired, low battery, unused),
│                                ble and reset diagnostics shells, settings (src/studio/: over
│                                ZMK Studio)
├── include/rethink/             Public API (adapter.h, expander.h, backlight.h, trackpoint.h,
│                                settings.h, reset_diag.h)
├── include/dt-bindings/rethink/ Keymap constants (trackpoint.h: TP_OFF, TP_ON, TP_TOG, TP_RECAL,
│                                TP_RATE_UP, TP_RATE_DN, TP_PTS_TOG, TP_SCROLL_TOG)
├── proto/rethink/               The settings' messages for ZMK Studio
├── dts/bindings/                rethink,adapter-ctrl, rethink,pcal6416a, rethink,matrix,
│                                rethink,backlight, rethink,trackpoint, rethink,reset-keys and
│                                rethink,behavior-trackpoint
├── boards/shields/              Shields; rethink_common/ holds the shared dtsi files
│                                (Control Board, adapter, its matrix and full layout, pointing stick,
│                                backlight, header matrix) and the shields' Kconfig defaults
├── docs/                        Documentation (see Documentation above); docs/flash/ is the
│                                browser flashing page
├── patches/zmk/                 Patches to ZMK, applied at build time (see Software stack)
└── snippets/                    rethink-usb-log (USB CDC ACM logging),
                                 rethink-usb-shell (shell and log on the same port),
                                 rethink-profiling (charging off, low-battery cut-off at 3.0 V)
```

## Changing framework-cb

framework-cb is pinned to a commit of [the fork](https://github.com/Ziemniaczenka/zmk-config-fw-cb). To try changes before pushing them, build with a local checkout mounted over the pinned one:

```powershell
.\build.ps1 -Shield rethink_hw_tester -Snippet rethink-usb-log -FrameworkCb ..\zmk-config-fw-cb
```

`west update` is refused while it is mounted, since it would reset the checkout. Once the change is pushed to the fork, update its revision in `config/west.yml`.

## Updating pinned revisions

1. Change the revision in `config/west.yml`. When changing the Zephyr revision, also update `ZEPHYR_REV` in `docker/Dockerfile`.
2. Run `.\build.ps1 -Pristine`. The workspace updates automatically. If a patch no longer applies, the build stops with an error.

## License

ReThink ZMK config by Ziemniaczenka is licensed under the [MIT License](LICENSE). The ReThink hardware (adapter PCB, case, documentation) is in the [ReThink_Keyboard](https://github.com/Ziemniaczenka/ReThink_Keyboard) repository under CC BY-SA 4.0.

Firmware built from this repository also includes code that is not covered by the above license. These projects are not stored here; west downloads them at build time:

| Component | License |
| --- | --- |
| [ZMK](https://github.com/zmkfirmware/zmk) | MIT |
| [Zephyr](https://github.com/FrameworkComputer/zephyr), including the `framework_wireless_tp_kb` board by Framework Computer Inc | Apache-2.0 |
| [framework-cb](https://github.com/Ziemniaczenka/zmk-config-fw-cb) (by Shaedil) and the patches it applies to ZMK and Zephyr | MIT |
| `mcuboot-dev-ed25519.pem` in framework-cb, MCUboot's public development signing key from [mcu-tools/mcuboot](https://github.com/mcu-tools/mcuboot) | Apache-2.0 |
| nRF Fuel Gauge library and example battery model in framework-cb (`third_party/nrf_fuel_gauge/`) | Nordic 5-Clause; may only be used with Nordic Semiconductor devices |
| Zephyr modules such as `hal_nordic`, `mbedtls`, `cmsis` | See each module |

## Disclaimers

> Framework Control Board was provided pre-release by Framework Computer Inc. through Control Board Developer Program.

> ThinkPad and TrackPoint are registered trademarks of Lenovo. ReThink is an independent open-source project and is not affiliated with, endorsed by, or certified by Lenovo Group Limited.
