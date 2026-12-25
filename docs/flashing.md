# Flashing a release

Updating the keyboard's firmware without building it. The images are on the [releases page](https://github.com/Ziemniaczenka/rethink-zmk-config/releases), one `.signed.bin` per keyboard:

| Keyboard | File |
| --- | --- |
| T420 (ISO or ANSI) | `rethink_t420.signed.bin` |
| E480 | `rethink_e480.signed.bin` |
| Others | `rethink_l420`, `_t60`, `_t430`, `_t480`, `_e580` |

## From the browser

[docs/flash/](flash/index.html) is a page that sends the file to the keyboard over USB, in Chrome or Edge on a computer (Web Serial). Where GitHub Pages serves this repository's `docs` folder, it is at `<pages address>/flash/`. From a checkout:

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory docs/flash   # then http://localhost:8000
```

1. Pick the file.
2. Start the bootloader: hold the pairing button while plugging in USB, until the green LED stays on. If it doesn't come on, leave USB plugged in and hold the button for 10 s.
3. Press "Update the keyboard" and pick "Daisy Keyboard". The keyboard restarts by itself at the end.

If it is interrupted, the bootloader is still there: start again from step 2. "Leave the bootloader" restarts the keyboard without an update.

The page checks that the file is a complete, signed image that fits, not that it is for your keyboard. `node scripts/test_flash_page.mjs [image]` tests its protocol code against a stand-in for the bootloader.

## From the command line (Windows)

With [mcumgr](../README.md#requirements-windows) installed, no Docker needed:

```powershell
.\flash.ps1 -File path\to\rethink_t420.signed.bin
```

## What stays

Bluetooth pairings, the [settings](settings.md) and a keymap saved in [ZMK Studio](studio.md#after-a-firmware-update).

## Making a release

Push a tag: `git tag v0.1.0`, `git push origin v0.1.0`. The Build workflow builds every shield and drafts a release with the keyboards' images; publish it on GitHub.
