## note from the """author""": I found the NUT65 firmware on github a bunch of time ago, I told Gemini 4 Neon about my woes, it fixed them. no real human effort was put into this, but I am currently using this firmware and it is vastly superior to the stock one.
## (mostly because USB doesn't take a billion years to connect anymore, Travel Lock and 1ms debounce + wireless NKRO actually working)
## everything after this is no longer written by me (slopped out! but it's alright)

# QMK Firmware — Weikav / LEKU NUT65 Turbo

Custom, trimmed QMK/VIA firmware fork focused solely on the **Weikav / LEKU NUT65** (`WB32FQ95`, tri-mode USB / 2.4G / 3× Bluetooth).

Every other keyboard has been stripped out (leaving only QMK core, [`keyboards/leku/nut65`](keyboards/leku/nut65/), and the shared [`keyboards/linker/wireless`](keyboards/linker/wireless/) stack it depends on) to keep the repository small and focused.

## What's Improved Over Stock Firmware

* **Fixed 5–20 s USB enumeration stalls:** Raised `WB32_USB_USB1_IRQ_PRIORITY`, worked around the WB32 ChibiOS USB LLD EP0 `IN_TX` → `OUTPKTRDY` race, deferred EEPROM writes on mode switch, and added clean USB reconnect handling (`Fn + T`).
* **Independent VIA-configurable Front Light Bar:** Replaced the legacy music-reactive controller mode with a plain QMK/VIA RGB zone (`lightbar.c`) with independent effect, speed, color, and brightness (and working `RGB_TOG` / VIA Backlight Off without killing the light bar).
* **Travel Lock (backpack deep sleep):** `TRV_LCK` (`Fn + Right Shift + Insert` on `default`) enters WB32 STOP LP4 deep sleep with LEDs and wireless radio powered down, only `Insert` + USB VBUS armed for wake (`Caps Lock + Right Shift + Insert` or USB-C plug-in), anti-mash combo verification, and 50 ms USB-insert debounce (unplugging USB does not wake it).
* **Working Low-Latency Mode (1 ms vs 8 ms):** Fixed both the inverted boot/toggle polarity in `nut65.c` and the stock bug in `quantum/debounce/sym_defer_g.c` that ignored `hs_deb`.
* **Wireless & 2.4G NKRO fixes:** Fixed `wireless_send_nkro()` buffer/slot bugs, UART retry hangs in `module.c`, STOP-mode EXTI/NVIC bugs in `lpwr_wb32.c`, and included a Linux `hid-bpf` fixup ([`keyboards/leku/nut65/hid-bpf/`](keyboards/leku/nut65/hid-bpf/)) for the 2.4G dongle's broken NKRO descriptor.
* **Cleanups:** Removed unused Mac layers/keycodes, phantom rotary encoder definitions, fake 6th matrix row, `rgb_record` bloat, and indicator LED flicker.

See [`keyboards/leku/nut65/readme.md`](keyboards/leku/nut65/readme.md) for full documentation, keymap shortcuts, VIA instructions, Travel Lock usage, `hid-bpf` installation, and the complete changelog.

## Quick Start

Clone with submodules (required for ChibiOS / WB32 HAL):

```sh
git clone --recursive https://github.com/d-avery/qmk-firmware-nut65-turbo.git
cd qmk-firmware-nut65-turbo
```

Build and flash:

```sh
qmk compile -kb leku/nut65 -km default
qmk flash -kb leku/nut65 -km default
```

Load [`keyboards/leku/nut65/NUT65.json`](keyboards/leku/nut65/NUT65.json) in VIA's **Design** tab (V3 definitions enabled) to configure keymaps, macros, backlight, front light bar, and keyboard settings.

## Upstream & License

Based on [QMK Firmware](https://github.com/qmk/qmk_firmware) and the Weikav / LEKU vendor fork (`hangshengkeji/qmk_firmware`). Licensed under **GPL-2.0-or-later** (see [`LICENSE`](LICENSE)).
