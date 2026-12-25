# Diagnostics

Bluetooth connections and the cause of the last reset, from the shell (`-Snippet rethink-usb-shell`, see [Logging](../README.md#logging)).

`ble conn` shows each Bluetooth connection's interval (how often the host lets the keyboard send: a report waits at most one interval), peripheral latency and timeout; `ble conn <min> [max [latency]]` asks the host for another interval, in 1.25 ms units (6 = 7.5 ms, the shortest). (latency + 1) × interval × 2 must stay under the 4 s supervision timeout, so intervals over 40 ms need a lower latency, e.g. `ble conn 400 400 0`. The host decides; Zephyr asks for 7.5-15 ms, latency 30, 5 s after connecting (`CONFIG_BT_PERIPHERAL_PREF_*`). A browser's polling-rate test counts reports a second, which is the stick's report rate as long as the interval is shorter. Measured: the hosts chose 15 ms (66 a second), so the stick's 80 reports a second (12.5 ms apart) sometimes share an interval; `ble conn 6` got 7.5 ms from a host.

`ble log` lists what happened to the connections since boot, with times: each connection (address, profile, interval), disconnection with its reason (0x08 supervision timeout: radio contact lost; 0x13 ended by the host; 0x15 host powering off or sleeping; 0x3e failed to be established), encryption (security level, or the error), new connection parameters, and USB unplugged, powered or connected. It starts with the uptime and the cause of the last reset (watchdog, software, power-on or brown-out, USB or a key waking it from System OFF, ...), so a keyboard that rebooted shows it, and what was recorded just before (`CONFIG_RETHINK_RESET_DIAG`, kept in the last 256 bytes of RAM, which the linker leaves unused and a reset keeps):

- **Fatal error** (fault, assert, stack overflow): the reason, the thread (or an interrupt), its pc and lr and the code addresses on its stack. The board then reboots at once (`software`); Zephyr would otherwise halt until the watchdog reset it 8 s later.
- **Stall:** the system work queue, which feeds the watchdog, ran nothing for 4 s. A timer interrupt records the work queue's state and the object it waits on, its code addresses, and the thread running instead with its pc, lr and code addresses; the watchdog resets the board a few seconds later. A watchdog reset with nothing recorded means the timer interrupt didn't run: the system timer stopped, or interrupts took all the time.

Look the addresses up with the `.elf` of the build that wrote the record: the record carries that build's end of code, and `ble log` names the file, `out\elf\<artifact>-<that address>.elf`. E.g. in the build container (`.\build.ps1 -Shell`): `/opt/zephyr-sdk-*/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-addr2line -f -p -e out/elf/rethink_t420-rethink-usb-shell-0007a2c4.elf 0x0002a1b3`. Builds without the shell keep no record, but a fatal error reboots them at once (`CONFIG_RESET_ON_FATAL_ERROR`, set in `rethink_common/Kconfig.defconfig`) instead of halting until the watchdog. `diag crash` and `diag stall` test both records. `kernel thread stacks` shows how much of each thread's stack was ever used. `ble log clear` empties the event list. The same events appear in the log as `rethink_ble`.

## Errors on the LEDs

The RGB LED blinks red and the four white LEDs show the error's number in binary: LED 1 counts 1, LED 2 counts 2, LED 3 counts 4, LED 4 counts 8. Several errors follow each other, each for 1 s with 1 s of dark. They show for 15 s after an error occurs (a [setting](settings.md#the-settings)) and again after plugging in USB. `leds stat` lists the standing ones by name, `leds error <1-15> [0|1]` sets or clears one to try the display.

| Number | White LEDs | Meaning | Goes away |
| --- | --- | --- | --- |
| 1 | 1 | Adapter board not found at boot: its I2C expander didn't answer | At a boot with the adapter |
| 2 | 2 | Adapter board stopped answering: 5 I2C transfers failed in a row | When it answers again |
| 3 | 1, 2 | Pointing stick doesn't answer: cable, supply jumpers, or no stick | When it starts: Fn+F8 tries again |
| 4 | 3 | Pointing stick failed its self-test | As 3 |
| 5 | 1, 3 | Pointing stick left off: its last switch-on reset the board (weak battery) | With USB power, or Fn+F8 |
| 6 | 2, 3 | A matrix row stays low after its column is released: shorted | When a pressed key's row comes back up |
| 7 | 1, 2, 3 | Restarted after a crash or a hang (`ble log` has the record) | Once shown with USB in, or at the next boot |
| 8 | 4 | The keyboard had switched itself off after resets in a row on battery | Once shown with USB in, or at the next boot |
| 9 | 1, 4 | Charger error (the nPM1300's error register, `leds stat`) | When the charger clears it |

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
