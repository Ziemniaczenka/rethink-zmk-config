# Pointing stick

`rethink_trackpoint.dtsi` adds the TP1 stick (Mezzanine 37-40, FFC1 J5) to a keyboard shield; `rethink_l420`, `rethink_t60`, `rethink_t420` and `rethink_t430` include it. The driver (`rethink,trackpoint`, `src/trackpoint.c`) starts the stick after boot and reports it to ZMK as a mouse (`CONFIG_ZMK_POINTING`, on for shields with the stick), over USB and Bluetooth. Without an answer from a stick (none connected) it powers it off again. Wired power-off switches it off before System OFF.

- **Power:** TP_3V3 (P3.12), then 1 ms later the charge pump for a 5 V stick (`CONFIG_RETHINK_TP1_SUPPLY_5V`, JP6 1-2), all with the reset held. The reset (TP1_RST, active high, R14 pull-up to the stick's supply) is released 20 ms later (`tp set reset_ms`, DT `reset-ms`). The TrackPoint specification gives 600 ms as its power-on reset time, but the stick only needs its supply up: the T420 stick's self-test result follows 255 ms after the reset either way. `tp stat` shows the last start's times.
- **PS/2 link:** FW_CLK (P1.16) and FW_DAT (P1.15), through the PCA9306 for a 5 V stick. The stick clocks every bit (a T420 stick at about 14.7 kHz); an interrupt on each falling clock edge reads DATA or sets the next bit. The interrupt (GPIOTE20) runs at priority 0, beside the Bluetooth controller's lower layer, since at priority 1 the controller's upper layer delayed it by more than a clock period. A packet with a broken byte (framing, parity, or unfinished 1.2 ms after its start) is dropped, and the thread asks the stick to send it again (`fe`) before its next packet; so is a command's reply that doesn't come in time.
- **Start:** self-test result `aa 00`, TrackPoint ID (`e1`, logged), the stick's settings (see Settings), the report rate (`f3`), streaming on (`f4`). Then, as after each change of rate or settings, the stick is asked whether it streams (`e9`, bit 5 of the first byte): one that doesn't would look like one nobody touches. If not, `f4` again, up to 3 times. `tp stat` counts it.
- **Pointing:** 3-byte packets every 10 ms while the stick moves, assembled in the interrupt. A pause, or a byte lost to an error, starts the next packet afresh. Movement goes out as relative X/Y, the packet's left, right and middle buttons as mouse buttons 1-3 (the middle one: see Scrolling). The buttons are wired to the stick: the T420's under the space bar, the L420's through J5. Press-to-select (clicking by pressing the stick) is off on the T420 stick.
- **Scrolling** (`CONFIG_RETHINK_TRACKPOINT_SCROLL`): while the middle button is held, movement turns into the wheel; Shift+Fn+F8 or `tp set middle_scroll 0` makes it a plain middle button again, also while held (for programs that pan with it), and back. Holding Fn while pressing the middle button does the opposite of the setting for that press (drag where it scrolls, scroll where it drags); each shield's keymap names its Fn layer (`fn-layer` on `&trackpoint`). Each report's stronger axis scrolls: vertically, or sideways only past a dead zone (`CONFIG_RETHINK_TRACKPOINT_SCROLL_H_DEAD_ZONE`, 2 counts per report, and only the excess), so a push up that leans a little doesn't scroll sideways. 20 stick counts make one wheel step (`CONFIG_RETHINK_TRACKPOINT_SCROLL_DIVISOR`; usually three lines), sent in sixteenths (smooth scrolling, `CONFIG_ZMK_POINTING_SMOOTH_SCROLLING`, on with scrolling) to a host that sets the HID Resolution Multiplier to 16, and in whole steps to others. Letting the middle button go clicks it only if the stick moved no more than 4 counts meanwhile, so the click comes on release. Middle-button drags are gone with it.
- **Report rate:** 80/s on battery (`CONFIG_RETHINK_TRACKPOINT_SAMPLE_RATE`), the cheapest measured ([Current](#current)), and 100/s while USB powers the keyboard (`CONFIG_RETHINK_TRACKPOINT_SAMPLE_RATE_USB`), which points more smoothly; the rate changes as USB power comes and goes. The stick measures its force 80 times a second at 10-40 and 80/s, 120 at 60/s, 100 at 100 and 200/s (TrackPoint specification 2.4.6); at 200/s the T420 stick's packets still came 10 ms apart. Experimental (`tp set slow_idle`, off): after 2 s without movement the stick reports at 80/s until its next movement packet, which brings the set rate back: streaming off, `f3`, streaming on, about 10 ms without packets; for 60, 100 and 200/s. `tp stat` counts the changes.
- **Settings** (`tp set`, or the Settings page of [ReThink Studio](studio.md#rethink-studio)): the report rates (battery, USB power), the stick's sensitivity, negative inertia, upper plateau speed, drift time and press-to-select (see the table below), the reset hold after power-on, middle-button scrolling on or off and its numbers, the time unused until it goes off. Kconfig gives the defaults (`CONFIG_RETHINK_TRACKPOINT_*`); a changed setting is saved to flash 3 s after the last change and kept over resets and new firmware; one set back to its default is deleted from flash, so a new Kconfig default applies. The stick's own live in its RAM, which a power cycle clears: each start writes them, after a power-on only those that differ from the stick's power-on values (as Linux does). While pointing a change is written at once, with streaming off around it. Sticks other than IBM's (ID 01, the T420's) take only sensitivity and press-to-select.
- **Keys:** `&tp TP_TOG` switches the stick on and off (`TP_ON`, `TP_OFF`), `&tp TP_RECAL` recalibrates it, `&tp TP_RATE_UP` and `TP_RATE_DN` step the report rate in effect (battery or USB power) through 10, 20, 40, 60, 80, 100 and 200/s, kept like `tp set rate`, `&tp TP_PTS_TOG` switches press-to-select, kept like `tp set press_to_select`, `&tp TP_SCROLL_TOG` middle-button scrolling, kept like `tp set middle_scroll` (`dt-bindings/rethink/trackpoint.h`). Both keyboards have on/off, recalibrate, press-to-select and middle-button scrolling on Fn+F8, Ctrl+Fn+F8, Alt+Fn+F8 and Shift+Fn+F8 (Alt alone reaches the host: on Windows it may open a menu bar); the rate keys aren't bound. The stick's thread carries them out: starting takes about a second, recalibrating about 350 ms. The buttons go off with the stick.
- **Unused:** after 10 minutes (`tp set idle_off_min`, default `CONFIG_RETHINK_TRACKPOINT_IDLE_OFF_MIN`) with neither the stick nor a key used, the stick is powered off; the next key press starts it again (`tp stat`: the last start's time). A stick switched off with Fn+F8 stays off until Fn+F8.
- **Left off at boot:** in wired mode without USB, where the board powers off within 3 s, until USB power comes or the switch goes to Bluetooth; and after a switch-on that reset the board (`CONFIG_RETHINK_TRACKPOINT_GUARD`), until USB power or Fn+F8. Both because switching the stick on draws a surge that a weak source can't deliver: [Pointing stick switch-on surge](power.md#pointing-stick-switch-on-surge). `tp stat` shows why the stick is off.
- **Calibration** is the stick's own (TrackPoint specification, section 2.2.3): the self-test sets the zero point, so the stick must not be touched in the second after power-on. Drift correction then resets it whenever the force stays within ±0.8 g for about half a second (hands off; `e2 81 5f` sets the time in 107 ms steps, default 5). A wrong zero, from a finger on the stick at power-on, so corrects itself once the stick is let go. `e2 51` (Ctrl+Fn+F8) sets the zero point to the present forces at once. The specification has the stick acknowledge only after the recalibration (about 310 ms); the T420 stick acknowledged after 2 ms, so the driver waits 350 ms either way before the next command.
- **Bluetooth:** the keyboard now also describes a mouse. If the pointer doesn't move over Bluetooth, remove the keyboard on the computer and pair it again.

Build a keyboard with the shell, e.g. `.\build.ps1 -Shield rethink_t420 -Snippet rethink-usb-shell`:

| Command | Does |
| --- | --- |
| `tp on` | Powers the stick (or resets it with `ff`, or power cycles it if that gets no answer, as after `e2 44`) and starts pointing |
| `tp off` | Powers it off |
| `tp send <hex> [hex...]` | Sends bytes, showing each acknowledge (`fa`), then the reply. Pauses pointing and turns streaming off first (`f5`) |
| `tp read [s]` | Shows what the stick sends, one line per packet with its time in ms (default 5 s). While pointing: the packets instead of reporting them, then pointing again |
| `tp set [name [value]]` | Lists the settings with their defaults and ranges (`*`: changed, in flash), shows one, or sets one; a name may be shortened while unique, values may be hex (`0x80`). `tp set defaults` puts all back and deletes them from flash |
| `tp stat [clear]` | Bytes and errors both ways, packets reported, sent again and lost, the report rate now and as set (battery, USB power) and its changes, the last start's times (reset held, self-test), the wheel resolution multiplier the present host has set (16: smooth scrolling, 1: whole steps), the stick's clock period |

Bluetooth connection and reset diagnostics (`ble conn`, `ble log`, `diag`): [Diagnostics](diagnostics.md).

Bytes to try: `e1` asks for the TrackPoint ID (`fa`, then the maker: 01 IBM/Lenovo, 02 ALPS, 03 Elan, 04 NXP, and its firmware), `f2` the PS/2 device ID (`fa 00`), `ff` resets (`fa aa 00`), `f4` starts streaming (3-byte packets while the stick moves, see `tp read`), `f5` stops it.

The stick's own settings, from the [TrackPoint System Version 4.0 Engineering Specification](https://web.mit.edu/bbaren/Public/ykt3eext.pdf) (YKT3E; a T420 stick answers `e1` with 01 0e, the ID of that version). `e2 80 XX` reads a RAM location, `e2 81 XX YY` writes YY to it, `e2 47 XX MM` flips the bits MM of flag byte XX. The values survive `ff` but not a power cycle, so the driver writes them after each start (Settings above: `tp set` names in the table).

| Setting (`tp set` name) | Command | Default (hex) | Effect |
| --- | --- | --- | --- |
| Sensitivity (`sensitivity`) | `e2 81 4a XX` | 80 (×1.0) | Force scale before the transfer function, ×0 to ×1.99 |
| Negative inertia (`inertia`) | `e2 81 4d XX` | 06 | Boosts changes of force, damps the start of a movement; 0 off |
| Upper plateau speed (`speed`) | `e2 81 60 XX` | 61 | Speed under a firm push, about 22 + 4.3 × XX counts/s (439 at the default) |
| Sample rate (`rate`, `rate_usb`) | `f3 XX` | 64 (100/s) | Reports per second: 0a, 14, 28, 3c, 50, 64, c8 (10-200); force measured 80/s at 10-40 and 80, 120/s at 60, 100/s at 100 and 200. See Report rate above |
| Drift time (`drift_time`) | `e2 81 5f XX` | 05 | Hands-off time before drift correction, in 107 ms steps |
| Drift correction off | `e2 47 23 80` | on | |
| Press-to-select (`press_to_select`) | `e2 47 2c 01` | off | Clicks by pressing the stick; thresholds and timing at `5c`, `5a`, `5e`, `5d`, `57`, `58`, `59` |
| Middle button blocked | `e2 47 23 01` | no | |
| Axes | `e2 81 2c XX` | 00 | Bits 3-6: invert X, Y, Z, swap X and Y |
| Sampling off | `e2 47 20 10` | on | No force conversions, no movement; the buttons still report. 5 mA less from the battery than 80/s on the T420 |
| Recalibrate | `e2 51` | | Zero point to the present forces; acknowledged after about 310 ms (the T420 stick: 2 ms) |
| Power down | `e2 44` | | Until a hardware reset |
| Others | `e2 46`, `e2 25`, `e2 7f` | | ROM version, self-test result bits, power-on reset |

Measured on a T420 stick (ID 01, firmware 0e), pointing in the shell build: over USB 2505 bytes without an error, over Bluetooth 107 errors in 913 bytes (46 framing, 3 parity, 58 broken off). So the Bluetooth controller delayed the interrupt. At priority 0: 12 errors in 2673 bytes over Bluetooth, none in 13466 over USB. With packets asked for again: 12 errors in 3729 bytes, 11 packets sent again, none lost. The stick costs about 17.5 mA while on at 80/s ([Current](#current)).

## Current

Battery current of a T420 on Bluetooth with the stick still (FRU 45N2161, shell build, USB unplugged):

| Stick | Battery current | Of it the stick |
| --- | --- | --- |
| Off (Fn+F8 or `tp off`) | 1.56 mA | |
| On, 80 reports/s | 19.1 mA | 17.5 mA |
| On, 100 reports/s | 20.6 mA | 19 mA |
| Sampling off (`e2 47 20 10`) | 13.8 mA | 12.2 mA |
| Powered down (`e2 44`) | 5.8 mA | 4.2 mA |

- 10 and 20 reports/s took 20.3 mA, 40/s 19.1, 60/s 21.7 and 200/s 20.5, so nothing is cheaper than 80/s.
- Sticks differ: another T420 keyboard took 25.5 mA with its stick on. The 3.3 V sticks take far less, 4.5 mA on a T480 and 2.1 mA on an E580, keyboard included. By keyboard: [Keyboard power](https://github.com/Ziemniaczenka/ReThink_Keyboard/blob/main/docs/keyboard_power.md) in the hardware repository.
