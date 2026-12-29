# Flashing a release

Updating the keyboard's firmware without building it. The images are on the [releases page](https://github.com/Ziemniaczenka/rethink-zmk-config/releases), one `.signed.bin` per keyboard, for those with a case:

| Keyboard | File |
| --- | --- |
| T420 (ISO or ANSI) | `rethink_t420.signed.bin` |
| E480 | `rethink_e480.signed.bin` |

For the others (L420, T60, T430, T480, E580) [build](../README.md#building) it; both ways below take that file too.

## From the browser

The [update page](https://ziemniaczenka.github.io/rethink-zmk-config/) sends the firmware to the keyboard over USB, in Chrome or Edge on a computer (Web Serial).

1. Choose your keyboard, for the latest release, or a file of your own.
2. Start the bootloader: hold the pairing button while plugging in USB, until the green LED stays on. If it doesn't come on, leave USB plugged in and hold the button for 10 s.
3. Press "Update the keyboard" and pick "Daisy Keyboard". The keyboard restarts by itself at the end.

If it is interrupted, the bootloader is still there: start again from step 2. "Leave the bootloader" restarts the keyboard without an update.

The page checks that the image is complete, signed and fits, not that it is for your keyboard.

It is [docs/flash/](flash/index.html), published by the Pages workflow together with the latest release's images. From a checkout it takes only files:

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory docs/flash   # then http://localhost:8000
```

`node scripts/test_flash_page.mjs [image]` tests its protocol code against a stand-in for the bootloader.

## From the command line (Windows)

With [mcumgr](../README.md#requirements-windows) installed, no Docker needed:

```powershell
.\flash.ps1 -File path\to\rethink_t420.signed.bin
```

## What stays

Bluetooth pairings, the [settings](settings.md) and a keymap saved in [ZMK Studio](studio.md#after-a-firmware-update).

## Making a release

1. Rewrite `.github/release-notes.md`; `@TAG@` in it becomes the tag. A keyboard joins the release by its shield's name in `RELEASED` in `.github/workflows/build.yml`.
2. Push `main` and wait for its Build to pass.
3. Push a tag: `git tag v0.1.0`, `git push origin v0.1.0`. The Build workflow builds every shield and drafts a release with those keyboards' images.
4. Try the draft's images on the keyboards, then publish it on GitHub.

The update page then offers its images after a minute or two; drafts and pre-releases don't show there.
