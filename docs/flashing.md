# Flashing

Updating the keyboard's firmware over USB. Bluetooth pairings, the [settings](settings.md) and a [keymap saved in ZMK Studio](studio.md#after-a-firmware-update) stay.

[Releases](https://github.com/Ziemniaczenka/rethink-zmk-config/releases) have one file per keyboard:

| Keyboard | File |
| --- | --- |
| T420 (ISO or ANSI) | `rethink_t420.signed.bin` |
| E480 | `rethink_e480.signed.bin` |

For the others (L420, T60, T430, T480, E580), [build it](building.md) first; both ways below take that file too.

## Start the bootloader

Hold the pairing button while plugging in USB, until the green LED stays on.

If it doesn't come on, leave USB plugged in and hold the button for 10 s.

## From the browser

1. Open the [update page](https://ziemniaczenka.github.io/rethink-zmk-config/) in a browser on a computer. It needs Web Serial: Chrome, Edge and other Chromium browsers have it, Firefox since version 151, Safari doesn't.
2. Choose your keyboard, for the latest release, or a file of your own. The page can't tell whether a file is for your keyboard.
3. [Start the bootloader](#start-the-bootloader).
4. Press "Update the keyboard" and pick "Daisy Keyboard". The keyboard restarts by itself at the end.

If it is interrupted, the bootloader is still there: start again from step 3. "Leave the bootloader" restarts the keyboard without an update.

## From the command line (Windows)

`flash.ps1` needs `mcumgr`, installed with [Go](https://go.dev/dl/):

```powershell
go install github.com/apache/mynewt-mcumgr-cli/mcumgr@latest
```

[Start the bootloader](#start-the-bootloader), then one of:

```powershell
.\flash.ps1 -File path\to\rethink_t420.signed.bin   # a downloaded file
.\flash.ps1 -Shield rethink_t480                    # your own build, from out\
.\flash.ps1 -Reset                                  # leave the bootloader without flashing
.\flash.ps1                                         # help, and the images in out\
```

Add `-Snippet <snippet>` for a build with one. The port is found by its USB ID; if that fails, the script lists the ports, to pass one with `-Port COM7`.

## About the bootloader

The Control Board comes with Framework's MCUboot, with recovery over USB serial (`USB\VID_32AC&PID_0034`).

- **Leaving it** takes a reset command (`-Reset`, or the button on the update page) or removing all power. The pairing button and the switch do nothing in it.
- **`mcumgr` hangs at 0 %** when called directly on Windows: MCUboot starts reading only once the port's DTR/RTS are set, which `mcumgr` doesn't do. `flash.ps1` does.
- **Speed:** `flash.ps1` sends 1024-byte packets, about 4 KB/s. `-Mtu ''` goes back to mcumgr's default, about 1 KB/s.
- **Signing:** images are signed with MCUboot's public development key, which this bootloader accepts. Anyone can sign images with it.
- **With a battery,** plugging in USB doesn't reset the board, so the firmware has the nPM1300 power-cycle it: the factory MCUboot ignores the button after a software reset. Framework's `daisy` branch has a fix (2026-10-16, `c4a29622f1`), which the boards don't ship with.
