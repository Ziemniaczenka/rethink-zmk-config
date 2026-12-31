# Building

For changing the firmware, or for a keyboard without a [release](https://github.com/Ziemniaczenka/rethink-zmk-config/releases). On Windows it takes [Docker Desktop](https://www.docker.com/products/docker-desktop/) and nothing else: no Zephyr SDK, no west.

```powershell
.\build.ps1 -Shield rethink_t480          # writes out\rethink_t480.signed.bin
.\build.ps1 -Shield rethink_t480 -Flash   # the same, then flashes it
```

The first build downloads about 4 GB. Flash the file with the [update page](https://ziemniaczenka.github.io/rethink-zmk-config/) or `flash.ps1`: [Flashing](flashing.md). All shields: [Shields](shields.md).

## Options

| Option | Does |
| --- | --- |
| `-Shield <shield>` | What to build; `rethink_bare_tester` without it |
| `-Snippet <a>[,<b>]` | Adds [logging, a shell or profiling](#logging) |
| `-Flash` | Flashes the image after building; `-Port COM7` if the port isn't found |
| `-Pristine` | Starts from a clean build directory |
| `-CmakeArgs "-DCONFIG_ZMK_SLEEP=y"` | Extra CMake arguments |
| `-Menuconfig` | Menuconfig of the last build |
| `-Shell` | Bash inside the build container |
| `-Update` | `west update`, after editing `config/west.yml` |
| `-RebuildImage` | Rebuilds the Docker image |
| `-FrameworkCb <path>` | Builds with a [local framework-cb](#changing-framework-cb) |

Images are named `out\<shield>[-<snippet>].signed.bin`. The `.elf` is beside each one, and the last 10 of each are kept in `out\elf\`, for looking up the addresses in a [crash record](diagnostics.md#in-the-shell).

## Logging

| Snippet | Adds |
| --- | --- |
| `rethink-usb-log` | The log on a second USB serial port |
| `rethink-usb-shell` | The same port as a Zephyr shell with the log, for the `tp`, `ble`, `leds`, `power`, `pmic` and `backlight` commands, the [`adapter` bring-up commands](shields.md#adapter-bring-up-shell), and Zephyr's `i2c`, `gpio` and `regulator` |
| `framework-cb-uart-log` | The log on the header UART: TX P2.02, RX P2.00, 115200 baud. Uses more battery |
| `rethink-profiling` | For [measuring power](#power-profiling) from a bench supply; no log of its own |

- The two USB ones take ZMK Studio's serial port, so Studio is off in those builds. Messages from before the port is opened may be lost.
- The log is at ZMK's debug level. In the shell, `log enable inf zmk` hides the debug lines and `log enable dbg zmk` brings them back; `log disable <module>` silences one module, and `log status` lists them.

### Power profiling

`rethink-profiling` switches charging off, so that USB can stay plugged in for the shell without charging into the supply. It also lowers the low-battery cut-off from 3.3 V to 3.0 V, as the EFM32 kit supplies only 3.24-3.27 V. Use it with the shell: `-Snippet rethink-usb-shell,rethink-profiling`.

With a pointing stick, put a reservoir capacitor across the battery input at the board: 1000 µF for the T420 on the EFM32 kit ([why](power.md#pointing-stick-switch-on-surge)).

## How it works

- `build.ps1` builds the image from [docker/Dockerfile](../docker/Dockerfile) if needed, and runs [scripts/build.sh](../scripts/build.sh) in it. The image is ZMK's `zmk-build-arm:4.4-branch` with Zephyr SDK 1.0.1, plus Zephyr 4.5's Python requirements and `imgtool`.
- `scripts/build.sh` runs `west update` when `config/west.yml` has changed, applies the [patches](../README.md#built-on), and calls `west build`.
- ZMK, Zephyr, the modules and the build directories live in the Docker volume `rethink-zmk-ws`. To remove it: `docker volume rm rethink-zmk-ws`.

**Browsing the ZMK and Zephyr sources:** with Docker Desktop's WSL 2 backend, the volume is at the path below. Read only: the build resets the checkouts whenever it applies the patches again.

```text
\\wsl.localhost\docker-desktop\mnt\docker-desktop-disk\data\docker\volumes\rethink-zmk-ws\_data
```

**Dev container:** in VS Code, *Dev Containers: Reopen in Container* opens the repository in the same image, with the same volume at `/zmk-ws`.

```bash
SHIELD=rethink_t480 scripts/build.sh              # also SNIPPET, BOARD, CMAKE_ARGS
SNIPPET=rethink-usb-log scripts/build.sh --pristine
```

**GitHub Actions:** [build.yml](../.github/workflows/build.yml) builds every entry in [build.yaml](../build.yaml) the same way and uploads the signed images as artifacts.

## Repository layout

| Path | Contents |
| --- | --- |
| `boards/shields/` | One folder per keyboard and tester; `rethink_common/` has what they share |
| `config/` | `west.yml`: pinned versions. `rethink.conf`: [hardware options](configuration.md#hardware-options) |
| `src/`, `include/` | Drivers and features; `src/studio/` connects them to ZMK Studio |
| `Kconfig`, `dts/bindings/` | Their options and devicetree bindings |
| `proto/` | Messages for the settings and diagnostics in ReThink Studio |
| `patches/` | [Patches](../README.md#built-on) applied at build time |
| `snippets/` | [Logging, shell and profiling](#logging) |
| `scripts/` | Build steps, [matrix mapping](shields.md#rethink_scanner), update page |
| `docs/flash/` | The [update page](#the-update-page) |

The matrix scripts need Python 3 with pyserial: `python -m pip install pyserial`.

## Changing framework-cb

To try changes to [framework-cb](https://github.com/Ziemniaczenka/zmk-config-fw-cb) before pushing them, build with a local checkout in place of the pinned one:

```powershell
.\build.ps1 -Shield rethink_t480 -FrameworkCb ..\zmk-config-fw-cb
```

`west update` is refused meanwhile, since it would reset the checkout. Once the change is pushed, update the revision in `config/west.yml`.

## Updating pinned versions

1. Change the revision in `config/west.yml`. For Zephyr, also change `ZEPHYR_REV` in `docker/Dockerfile`.
2. Run `.\build.ps1 -Pristine`. If a patch no longer applies, the build stops with an error.

## The update page

The page in [docs/flash/](flash/index.html) is published by the Pages workflow, together with the latest release's images. From a checkout it takes only files:

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory docs/flash   # then http://localhost:8000
```

`node scripts/test_flash_page.mjs [image]` tests its protocol code against a stand-in for the bootloader.

## Making a release

1. Rewrite `.github/release-notes.md`; `@TAG@` in it becomes the tag. A keyboard joins the release by its shield's name in `RELEASED` in `.github/workflows/build.yml`.
2. Push `main` and wait for its Build to pass.
3. Push a tag: `git tag v0.1.0`, `git push origin v0.1.0`. The Build workflow builds every shield and drafts a release with those keyboards' images.
4. Try the draft's images on the keyboards, then publish it on GitHub.

The update page then offers its images after a minute or two; drafts and pre-releases don't show there.
