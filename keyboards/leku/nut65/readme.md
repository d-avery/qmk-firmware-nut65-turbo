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

* **Keycode (default keymap):** Hold `Caps Lock` + hold `Right Shift` + press `Esc` (`QK_BOOT`).
* **Physical reset switch:** Hold the Reset button on the bottom of the PCB while connecting the USB cable.

## VIA Configuration

Load [`NUT65.json`](NUT65.json) in VIA's **Design** tab (with V3 definitions enabled). From VIA you can configure:

* **Keymap & Macros:** 5 layers (`5×15` matrix) and up to 32 macros.
* **Lighting → Backlight:** Brightness, Effect (44 QMK RGB Matrix animations + All Off), Speed, and Color. Turning Backlight off keeps the Front Light Bar and status indicators active.
* **Lighting → Front Light Bar:** Independent brightness, effect (`Off`, `Solid Color`, `Breathing`, `Color Cycle`, `Rainbow Wave L→R / R→L`, `Rainbow Center-Out`, and `Sync with Backlight` with independent brightness), speed, and HSV color.
* **Lighting → Keyboard Settings:** Wireless Sleep Timeout, Low-Latency Mode (1 ms vs 8 ms debounce), and Charging/Battery Indicator LED toggle.

> **Note on hardware mux:** The front light bar hardware mux (`B6`) is held permanently low so all 80 bar LEDs are driven directly by QMK as a standard RGB zone (the legacy music-reactive IC mode is disabled).

## Default Keymap Highlights

| Shortcut | Action |
| --- | --- |
| `Fn + Q / W / E` | Switch to Bluetooth 1 / 2 / 3 (hold 3 s to pair) |
| `Fn + R` | Switch to 2.4G Wireless (hold 3 s to pair) |
| `Fn + T` | Switch to USB Wired (also forces clean USB reconnect if not enumerated) |
| `Fn + Space` | Show battery level on `1`–`0` row |
| `Fn + 1`–`=` | `F1`–`F12` |
| `Fn + Ins / Del` | `Home` / `End` |
| `Fn + , / . / /` | Previous / Next / Play-Pause |
| `Fn + Up / Down / Left` | Backlight Brightness + / - / Hue |
| `Fn + PgUp / PgDn / Right` | Front Light Bar Brightness + / - / Hue |
| `Fn + LCtrl` | Toggle Charging / Battery Indicator LED |
| `Caps Lock` (hold) | Layer 2 (`Esc` = `` ` ``, `1`–`=` = `F1`–`F12`, `Ins` = `PrtSc`, `Q`/`W` = `Macro 0`/`1`) |
| `Caps Lock + RShift + Esc` | Enter DFU Bootloader (`QK_BOOT`) |
| `Caps Lock + RShift + 1` | Clear EEPROM / Reset Settings (hold 3 s) |
| `Caps Lock + RShift + Ins` | Enter / Wake from Travel Lock (USB plug-in also wakes) |
| `Caps Lock + RShift + D` | Toggle Low-Latency Debounce (hold 3 s) |
| `Caps Lock + RShift + N` | Toggle NKRO |

## Travel Lock (Backpack Deep Sleep)

Press `Caps Lock + Right Shift + Insert` (`TRV_LCK`) to put the keyboard into Travel Lock without flipping the physical switch under `Tab`. The `Insert` LED flashes red twice, and once you release the keys, the keyboard turns off all LEDs, puts the wireless radio to sleep, and enters WB32 STOP LP4 deep sleep.

* **Hardware isolation:** 14 of 15 matrix columns are driven high and EXTI wake interrupts are disabled on all rows except `Insert`, so pressing any of the other 66 keys cannot wake the MCU.
* **Wake up:** Press `Caps Lock + Right Shift + Insert` (rejects accidental multi-key mashing with >4 keys pressed), or plug in a USB-C cable.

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
3. Configure, compile, and install only the `testing` set:
   ```sh
   cd udev-hid-bpf
   meson setup builddir -Dbpfs=testing
   ninja -C builddir
   sudo ninja -C builddir install
   sudo udevadm control --reload-rules
   ```
4. Unplug and replug the 2.4G dongle. You can verify the fixup is attached via:
   ```sh
   sudo udev-hid-bpf list-bpf-programs
   ```
   *(Note: line 1 of `/sys/kernel/debug/hid/*/rdesc` displays the raw pre-fixup USB bytes, while the parsed `Field(0)` section below it reflects the patched `Usage(120)` / `Flags( Variable Absolute )` descriptor.)*
   Full NKRO should now work in 2.4G wireless mode.
