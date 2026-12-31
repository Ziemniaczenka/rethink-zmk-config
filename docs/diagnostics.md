# Diagnostics

What the keyboard says about itself: on its [LEDs](#errors-on-the-leds), in [ReThink Studio](#in-rethink-studio), and in more detail [in the shell](#in-the-shell).

## Errors on the LEDs

The RGB LED blinks red and the four white LEDs show the error's number in binary, from the right: LED 1 counts 1, LED 2 counts 2, LED 3 counts 4, LED 4 counts 8. In the table, ⬜ is lit and ⬛ dark, left to right as on the board (LED 4 to 1). Several errors follow each other, each for 1 s with 1 s of dark. They show for 15 s after an error occurs (a [setting](settings.md#the-settings)) and again after plugging in USB. In the [shell](#in-the-shell), `leds stat` lists the standing ones by name, `leds error <1-15> [0|1]` sets or clears one to try the display.

| Number | White LEDs | Meaning | Goes away |
| --- | --- | --- | --- |
| 1 | ⬛⬛⬛⬜ | Adapter board not found at boot: its I2C expander didn't answer | At a boot with the adapter |
| 2 | ⬛⬛⬜⬛ | Adapter board stopped answering: 5 I2C transfers failed in a row | When it answers again |
| 3 | ⬛⬛⬜⬜ | Pointing stick doesn't answer: cable, supply jumpers, or no stick | When it starts: Fn+F8 tries again |
| 4 | ⬛⬜⬛⬛ | Pointing stick failed its self-test | As 3 |
| 5 | ⬛⬜⬛⬜ | Pointing stick left off: its last switch-on reset the board (weak battery) | With USB power, or Fn+F8 |
| 6 | ⬛⬜⬜⬛ | A matrix row stays low after its column is released: shorted | When a pressed key's row comes back up |
| 7 | ⬛⬜⬜⬜ | Restarted after a crash or a hang (the Diagnostics page or `ble log` has the record) | Once shown with USB in, or at the next boot |
| 8 | ⬜⬛⬛⬛ | The keyboard had switched itself off after resets in a row on battery | Once shown with USB in, or at the next boot |
| 9 | ⬜⬛⬛⬜ | Charger error (the nPM1300's error register, `leds stat`) | When the charger clears it |

## Feedback to keys

On the white LEDs, a second or less: the two middle ones for the pointing stick, the outer two for the embedded keypad; also for switching on and off and plugging in USB. The [settings](settings.md#the-settings) switch them off one by one. `leds anim <n>` and `leds bar <from> <to>` show them from the shell.

| Key | LEDs |
| --- | --- |
| Stick on | Middle two rise while it starts, then blink once; an error number if it doesn't start |
| Stick off | Middle two blink, then dim |
| Recalibrate | Middle two pulse, then green with them; two red blinks if it failed |
| Middle button scrolls | 2, 3, 2, 3 in turn |
| Middle button plain | 2, 3, then both for a moment |
| Press-to-select | Middle two flash: twice for on, once for off |
| Backlight | A bar moves from the old level to the new one; nothing if the backlight is locked |
| Embedded keypad on / off | Outer two rise, then blink once / blink, then dim |
| Switched on, or woken | A sweep from LED 1 to 4 (right to left), the battery level for 1 s, then the profile |
| Switched off (wired mode without USB, low battery) | A sweep from LED 4 to 1, as soon as the switch moves or USB is unplugged; the power goes 3 s later. None for the sleep after 30 minutes unused |
| Back to stock (pairing button with Esc or Delete) | All four and green blink three times, the last one fading |
| USB plugged in | All four fill up from LED 1, then drop to the battery level for 2 s |

The fuel gauge has its first level about 3 s after a start. Until then the LEDs show the last one, which the firmware saves whenever it has changed by 5 %.

## In ReThink Studio

The Diagnostics tab ([ReThink Studio](studio.md#rethink-studio), keyboard unlocked) asks the keyboard every 2 s while it is open. Left alone for 3 minutes, or in the background, it pauses, so that the keyboard can lock itself again.

| Group | Shows | Buttons |
| --- | --- | --- |
| Keyboard | Firmware (release or commit), time since the start, why it started, a crash recorded before that with its details, the adapter board, errors shown on the LEDs | Try the LEDs |
| Power | Battery level and voltage, current in or out of it, charging, what the USB source offers | |
| Bluetooth | What the keyboard types over, the selected profile, each connection's report interval, latency and timeout | |
| Pointing stick | On or off and why, report rate and how often it changed, whether the stick says that it sends movement, how long its start took, movements lost or sent again, bytes with errors, commands without an answer | Recalibrate, Restart |
| Backlight | Whether a backlit keyboard was detected (without one it stays locked), the duty cycle now | Run the self-test, Stop |

A triangle marks what isn't as it should be.

## Backlight self-test

Finds how high the backlight's duty cycle may go on a keyboard, and what each step takes from the battery: the button on the Diagnostics page, or `backlight test` in the shell. Charge the battery first (it needs 3.6 V), then leave the keyboard alone for up to 30 s; a key ends it.

- The duty cycle goes up in steps of 2 %, a second each. The test ends when BUCK1 reaches an estimated 150 of its 200 mA, when the battery's voltage drops by 0.2 V or under 3.5 V, or at 40 %.
- The battery's current should rise evenly with the duty cycle and flattens once the supply can't keep up. The reading may also flatten by itself: on an E580 it stayed at about 50 mA from 12 to 14 %, and showed 75 mA at 20 %, where a meter had shown 93-100. So a flat reading ends the test only at or over the *Highest duty cycle* now set, and the page then asks you to look: if the backlight gets no brighter over the step it names, that step is the highest.
- The mA are the backlight's alone, without the keyboard's own (*Dark*). They are a guide: the nPM1300 measures for its fuel gauge, not as a meter, shows nothing under about 10 mA, and read a fifth too low on the E580 (above). Three runs on an E480 differed by up to 7 mA; the hours are for a full 1200 mAh battery with the backlight always lit.
- The suggestion is the duty cycle at which BUCK1 reaches those 150 mA, or 80 % of the last step if something else ended the test. It changes nothing by itself: set it under Settings, Backlight, Advanced, *Highest duty cycle*.
- USB can stay plugged in: the nPM1300 cuts its USB input for the test (its suspend mode), so the board runs from the battery and charging pauses, while the USB connection stays up. A restart ends that mode too. Should the switch-over not work, the page asks you to unplug USB: the test runs then, also in wired mode. The keyboard keeps the result and stays on for 2 minutes, for you to plug it in again and reconnect (`backlight test last` in the shell).
- The Control Board's white LEDs show how it goes: the middle two are lit while it measures, all four pulse when it is time to unplug USB or to plug it in.

## In the shell

Bluetooth connections and the cause of the last reset, from the shell (`-Snippet rethink-usb-shell`, see [Logging](building.md#logging)).

`ble conn` shows each Bluetooth connection's interval (how often the host lets the keyboard send: a report waits at most one interval), peripheral latency and timeout; `ble conn <min> [max [latency]]` asks the host for another interval, in 1.25 ms units (6 = 7.5 ms, the shortest). (latency + 1) × interval × 2 must stay under the 4 s supervision timeout, so intervals over 40 ms need a lower latency, e.g. `ble conn 400 400 0`. The host decides; Zephyr asks for 7.5-15 ms, latency 30, 5 s after connecting (`CONFIG_BT_PERIPHERAL_PREF_*`). A browser's polling-rate test counts reports a second, which is the stick's report rate as long as the interval is shorter. Measured: the hosts chose 15 ms (66 a second), so the stick's 80 reports a second (12.5 ms apart) sometimes share an interval; `ble conn 6` got 7.5 ms from a host.

`ble log` lists what happened to the connections since boot, with times: each connection (address, profile, interval), disconnection with its reason (0x08 supervision timeout: radio contact lost; 0x13 ended by the host; 0x15 host powering off or sleeping; 0x3e failed to be established), encryption (security level, or the error), new connection parameters, and USB unplugged, powered or connected. It starts with the uptime and the cause of the last reset (watchdog, software, power-on or brown-out, USB or a key waking it from System OFF, ...), so a keyboard that rebooted shows it, and what was recorded just before (`CONFIG_RETHINK_RESET_DIAG`, kept in the last 256 bytes of RAM, which the linker leaves unused and a reset keeps):

- **Fatal error** (fault, assert, stack overflow): the reason, the thread (or an interrupt), its pc and lr, the fault status (CFSR) and the address at fault, sp and r4-r11, and the code addresses on its stack. The board then reboots at once (`software`); Zephyr would otherwise halt until the watchdog reset it 8 s later.
- **Stall:** the system work queue, which feeds the watchdog, ran nothing for 4 s. A timer interrupt records the work queue's state and the object it waits on, its code addresses, and the thread running instead with its pc, lr and code addresses; the watchdog resets the board a few seconds later. A watchdog reset with nothing recorded means the timer interrupt didn't run: the system timer stopped, or interrupts took all the time.

Look the addresses up with the `.elf` of the build that wrote the record: the record carries that build's end of code, and `ble log` names the file, `out\elf\<artifact>-<that address>.elf`. E.g. in the build container (`.\build.ps1 -Shell`): `/opt/zephyr-sdk-*/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-addr2line -f -p -e out/elf/rethink_t420-rethink-usb-shell-0007a2c4.elf 0x0002a1b3`. Builds with ZMK Studio instead of the shell record fatal errors too, not stalls; the Diagnostics page shows them. Builds with neither keep no record, but a fatal error reboots them at once (`CONFIG_RESET_ON_FATAL_ERROR`, set in `rethink_common/Kconfig.defconfig`) instead of halting until the watchdog. `diag crash` and `diag stall` test both records. `kernel thread stacks` shows how much of each thread's stack was ever used. `ble log clear` empties the event list. The same events appear in the log as `rethink_ble`.
