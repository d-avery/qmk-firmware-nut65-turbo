# Weikav / LEKU NUT65

Tri-mode (USB / 2.4G / 3× Bluetooth) 65% wireless mechanical keyboard based on the WB32FQ95 MCU, featuring per-key WS2812 RGB backlight (71 LEDs) and an independent 80-LED front RGB light bar.

* Keyboard Maintainer: [sdk66](https://github.com/sdk66)
* Hardware Supported: Weikav / LEKU NUT65 (`WB32FQ95`)
* VIA Definition: [`NUT65.json`](NUT65.json)

## Building & Flashing

Compile the firmware:

    qmk compile -kb leku/nut65 -km default

Or using `make`:

    make leku/nut65:default

Flashing:

    qmk flash -kb leku/nut65 -km default

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information.

## Entering the Bootloader (DFU Mode)

Put the keyboard into `wb32-dfu` bootloader mode using either method:

* **Keycode (`default` keymap):** Hold `Fn` + hold `Right Shift` + press `Esc` (`QK_BOOT`). *(In `david-mode`: `Caps Lock + Right Shift + Esc`.)*
* **Physical reset switch:** Hold the Reset button on the bottom of the PCB while connecting the USB cable.

## VIA Configuration

Load [`NUT65.json`](NUT65.json) in VIA's **Design** tab (leave **Use V2 definitions** off). From VIA you can configure:

* **Keymap & Macros:** 5 layers (`5×15` matrix) and up to 32 macros.
* **Lighting → Backlight:** Brightness, Effect (44 QMK RGB Matrix animations + All Off), Speed, and Color. Turning Backlight off keeps the Front Light Bar and status indicators active.
* **Lighting → Front Light Bar:** Independent brightness, effect (`Off`, `Solid Color`, `Breathing`, `Color Cycle`, `Rainbow Wave L→R / R→L`, `Rainbow Center-Out`, and `Sync with Backlight` with independent brightness), speed, and HSV color.
* **Lighting → Keyboard Settings:** Wireless Sleep Timeout, Low-Latency Mode (1 ms vs 8 ms debounce), and Charging/Battery Indicator LED toggle.

> **Note on hardware mux:** The front light bar hardware mux (`B6`) is held permanently low so all 80 bar LEDs are driven directly by QMK as a standard RGB zone (the legacy music-reactive IC mode is disabled).

## Default Keymap Highlights (`default`)

A standard 65% ANSI layout matching the stock printed keycaps (with two spare VIA layers and a `Fn + Right Shift` utility layer). An alternate personal layout is also included in [`keymaps/david-mode`](keymaps/david-mode/keymap.c) (`qmk compile -kb leku/nut65 -km david-mode`).

| Shortcut | Action |
| --- | --- |
| `Fn + Q / W / E` | Switch to Bluetooth 1 / 2 / 3 (hold 3 s to pair) |
| `Fn + R` | Switch to 2.4G Wireless (hold 3 s to pair) |
| `Fn + T` | Switch to USB Wired (also forces clean USB reconnect if not enumerated) |
| `Fn + Space` | Show battery level on `1`–`0` row |
| `Fn + Esc` | Clear EEPROM / Reset Settings (hold 3 s) |
| `Fn + 1`–`=` | `F1`–`F12` |
| `Fn + Tab` | `` ` `` (Grave / Tilde) |
| `Fn + H / J / K / L` | `Scroll Lock` / `Pause` / `Home` / `End` |
| `Fn + , / . / /` | Previous / Next / Play-Pause |
| `Fn + Backspace` / `Fn + \` | Toggle Key Backlight (`RGB_TOG`) / Cycle Backlight Effect (`RGB_MOD`) |
| `Fn + Up / Down / Left / Right / Enter` | Backlight Brightness + / - / Speed - / + / Hue |
| `Fn + Ins / Del` | Toggle Front Light Bar (`RL_TOG`) / Cycle Light Bar Effect (`RL_MOD`) |
| `Fn + PgUp / PgDn / '` | Front Light Bar Brightness + / - / Hue |
| `Fn + LCtrl` | Toggle Charging / Battery Indicator LED |
| `Fn + LWin` | Toggle Win Lock (`GU_TOGG`) |
| `Fn + RAlt` | Swap Number / F-Key Row (`KC_FTOG`) |
| `Fn + D` | Toggle Low-Latency Debounce 1 ms / 8 ms (hold 3 s) |
| `Fn + N` | Toggle NKRO |
| `Fn + RShift + Esc` | Enter DFU Bootloader (`QK_BOOT`) |
| `Fn + RShift + Ins` | Enter Travel Lock (`TRV_LCK`; wake with `Caps Lock + RShift + Ins` or USB plug-in) |

## Travel Lock (Backpack Deep Sleep)

Trigger `TRV_LCK` (`Fn + Right Shift + Insert` on `default`, or `Caps Lock + Right Shift + Insert` on `david-mode`) to put the keyboard into Travel Lock without flipping the physical switch under `Tab`. The `Insert` LED flashes red twice, and once you release the keys, the keyboard turns off all LEDs, puts the wireless radio to sleep, and enters WB32 STOP LP4 deep sleep.

* **Hardware isolation:** 14 of 15 matrix columns are unselected (input pull-up), `Insert`'s column is driven low, and EXTI wake interrupts are disabled on all other rows and UART RX, so pressing any of the other 66 keys or wireless UART noise cannot wake the MCU.
* **Wake up:** Press `Caps Lock + Right Shift + Insert` (20 ms debounced, rejects accidental multi-key mashing with >4 keys pressed), or plug in a USB-C cable (50 ms debounced so unplugging USB does not trigger a false wake).

## Linux 2.4G NKRO Fix (`hid-bpf`)

Full NKRO works out of the box in USB wired mode. In 2.4G wireless mode, the dongle exposes a dedicated 120-bit NKRO interface, but its closed-source firmware mistakenly declares the 1-bit key bitmap as `Input (Data, Array)` (`81 00`) instead of `Input (Data, Variable)` (`81 02`). Linux's `hid-input` strictly follows the USB HID spec and drops keys 7+ on that interface.

[`hid-bpf/0010-Weikav__NUT65-2g4-nkro.bpf.c`](hid-bpf/0010-Weikav__NUT65-2g4-nkro.bpf.c) is a Linux HID-BPF fixup (for kernel 6.11+ with [`udev-hid-bpf`](https://gitlab.freedesktop.org/libevdev/udev-hid-bpf)) that patches only that specific 43-byte 2.4G NKRO descriptor on hotplug (`81 00` → `81 02` and Usage Max `0x7C` → `0x77`), leaving the 6KRO, VIA Raw HID, and USB wired interfaces untouched.

### Installing the `hid-bpf` Fixup

1. Clone [`udev-hid-bpf`](https://gitlab.freedesktop.org/libevdev/udev-hid-bpf) (requires `clang`, `bpftool`, `meson`, and `cargo`) and copy the fixup into `src/bpf/testing/`:
   ```sh
   git clone https://gitlab.freedesktop.org/libevdev/udev-hid-bpf.git
   cp keyboards/leku/nut65/hid-bpf/0010-Weikav__NUT65-2g4-nkro.bpf.c udev-hid-bpf/src/bpf/testing/
   ```
2. `udev-hid-bpf` uses explicit file lists (`tracing_sources` for kernel 6.3+ and `sources` for kernel 6.11+ `struct_ops`-only) in `src/bpf/testing/meson.build`. Clear both lists so only this fixup is built (skipping unrelated BPFs such as XPPen that can hit BPF stack-limit errors on newer `clang`):
   ```meson
   tracing_sources = [
       '0010-Weikav__NUT65-2g4-nkro.bpf.c',
   ]

   sources = [
   ]
   ```
3. Configure, compile, and install only the `testing` set, then rebuild the `hwdb` cache and trigger `add` on HID devices:
   ```sh
   cd udev-hid-bpf
   meson setup builddir -Dbpfs=testing
   ninja -C builddir
   sudo ninja -C builddir install
   sudo systemd-hwdb update
   sudo udevadm control --reload-rules
   sudo udevadm trigger --action=add --subsystem-match=hid
   ```
   *(Alternatively, unplug and replug the 2.4G dongle after `sudo systemd-hwdb update`.)*
4. Verify the fixup is loaded on the dongle:
   ```sh
   sudo udev-hid-bpf list-loaded
   ```
   *(If nothing is listed, check that `systemd-hwdb query 'hid-bpf:hid:b0003g0001v0000342Dp0000E51A'` returns the NUT65 entries. Note that line 1 of `/sys/kernel/debug/hid/*/rdesc` always displays the raw pre-fixup USB bytes, while the parsed `Field(0)` section below it reflects the patched `Usage(120)` / `Flags( Variable Absolute )` descriptor.)*
   Full NKRO should now work in 2.4G wireless mode.

## KDE Plasma 6 Widget

[`plasmoid/`](plasmoid/) contains a self-contained KDE Plasma 6 system-tray widget (`org.kde.plasma.nut65`) that controls the NUT65 over USB or the 2.4G wireless dongle via VIA Raw HID (no extra Python dependencies required):

* Live battery percentage & charging status (header + tray tooltip, USB and 2.4G)
* Key Backlight & Front Light Bar brightness sliders, effect dropdowns, effect speed sliders, and native color pickers
* Wireless Sleep Timeout dropdown, Low-Latency Mode (1 ms) toggle, and Charging / Battery LED toggle
* Automatic warning banner on 2.4G if the Linux `hid-bpf` NKRO fixup is not active

Install from the repo directory or a `.plasmoid` release package (use `--upgrade` to update):

```sh
kpackagetool6 --type Plasma/Applet --install keyboards/leku/nut65/plasmoid
# or from a release archive:
kpackagetool6 --type Plasma/Applet --install nut65-plasmoid.plasmoid
```

Then enable **NUT65 Keyboard** in your System Tray settings (or add it to a panel).

### Linux Permissions (`udev`)

Install [`udev/70-nut65.rules`](udev/70-nut65.rules) so VIA (`usevia.app`), the KDE Plasma widget, and `wb32-dfu-updater_cli` / `qmk flash` work without `sudo` *(the `70-` prefix is required so `TAG+="uaccess"` runs before systemd's `71-seat.rules` / `73-seat-late.rules`)*:

```sh
sudo cp keyboards/leku/nut65/udev/70-nut65.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=hidraw
```

Verify with `ls -la /dev/hidraw*` (the keyboard's `hidraw` devices should show a `+` ACL, e.g. `crw-rw----+`).

## Improvements Over Stock Firmware

* **Instant USB switching:** Fixed the 5–20 s delays when switching to USB (`Fn + T`) or waking from sleep; pressing `Fn + T` again in USB mode cleanly reconnects if needed.
* **No dropped keypresses on mode switch:** Fixed a stock sleep-timer bug that dropped keypresses after switching between USB and wireless.
* **Independent Front Light Bar:** Replaced the music-reactive bar with a plain VIA-configurable RGB zone (independent effects, color, speed, and brightness). Turning key backlight off keeps the light bar and status LEDs working.
* **Travel Lock:** Backpack deep sleep (`Fn + Right Shift + Insert`) without touching the physical switch under `Tab`, ignoring key mashing and USB unplugs.
* **Working Low-Latency Mode:** Actually toggles between 1 ms and 8 ms debounce (stock firmware ignored the setting).
* **Working Sleep Timeout & better battery life:** VIA sleep timeouts of 10 / 20 / 30 min and Never now work (stock was capped at 5 min), the 5 V LED rail automatically powers off when both RGB zones and all status indicators are off (greatly extending RGB-off wireless battery life), low-battery sleep is fixed, and `Fn + Space` rounds battery bars properly (`91–100%` lights all 10 keys).
* **Wireless & 2.4G NKRO fixes:** Fixed wireless NKRO and UART stability bugs, plus an optional Linux `hid-bpf` fixup for 2.4G NKRO.
* **General cleanup:** Eliminated indicator LED flicker, reduced EEPROM wear on VIA sliders, and stripped dead hardware/Mac/recording code.

For under-the-hood details (IRQ priorities, USB LLD workarounds, STOP/EXTI fixes, and exact file/function changes), see [`TECHNICAL.md`](TECHNICAL.md).
