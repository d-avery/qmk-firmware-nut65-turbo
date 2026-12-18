## note from the """author""": I found the NUT65 firmware on github a bunch of time ago, I told Gemini 4 Neon about my woes, it fixed them. no real human effort was put into this, but I am currently using this firmware and it is vastly superior to the stock one.
## (mostly because USB doesn't take a billion years to connect anymore, Travel Lock and 1ms debounce + wireless NKRO actually working)
## everything after this is no longer written by me (slopped out! but it's alright)

# QMK Firmware — Weikav / LEKU NUT65 Turbo

Custom, trimmed QMK/VIA firmware fork focused solely on the **Weikav / LEKU NUT65** (`WB32FQ95`, tri-mode USB / 2.4G / 3× Bluetooth).

Every other keyboard has been stripped out (leaving only QMK core, [`keyboards/leku/nut65`](keyboards/leku/nut65/), and the shared [`keyboards/linker/wireless`](keyboards/linker/wireless/) stack it depends on) to keep the repository small and focused.

## Improvements Over Stock Firmware

* **Instant USB switching:** Fixed the 5–20 s connection stalls when switching to USB (`Fn + T`) or waking from sleep.
* **No more dropped keypresses:** Fixed a stock bug that triggered random sleep/dropped keys after switching between USB and wireless.
* **Independent Front Light Bar in VIA:** Replaced the music-reactive mode with a standard configurable RGB zone (independent effects, color, speed, and brightness). Turning key backlight off no longer kills the light bar or status LEDs.
* **Travel Lock (backpack deep sleep):** Lock the keyboard (`Fn + Right Shift + Insert`) without flipping the switch under `Tab`. Ignores accidental key mashing and wakes only on `Caps Lock + Right Shift + Insert` or plugging in USB-C.
* **Working Low-Latency Mode:** Actually switches between 1 ms and 8 ms debounce instead of being a no-op.
* **Working Sleep Timeout & better battery life:** VIA Sleep Timeout options above 5 minutes (10 / 20 / 30 min and Never) now work, the 5 V LED rail powers down automatically when RGB and indicators are off, low-battery shutdown is fixed, and `Fn + Space` rounds battery bars cleanly (`91–100%` = all 10 keys).
* **Wireless & 2.4G NKRO fixes:** Fixed wireless NKRO bugs and included a Linux `hid-bpf` fixup so 2.4G NKRO works on Linux too.
* **General cleanup:** Removed indicator LED flicker, phantom hardware definitions, unused Mac layers, and `rgb_record` bloat.

See [`keyboards/leku/nut65/readme.md`](keyboards/leku/nut65/readme.md) for usage, keymap shortcuts, VIA setup, and `hid-bpf` installation — or [`keyboards/leku/nut65/TECHNICAL.md`](keyboards/leku/nut65/TECHNICAL.md) for the full technical breakdown.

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

Load [`keyboards/leku/nut65/NUT65.json`](keyboards/leku/nut65/NUT65.json) in VIA's **Design** tab (leave **Use V2 definitions** off) to configure keymaps, macros, backlight, front light bar, and keyboard settings.

## Upstream & License

Based on [QMK Firmware](https://github.com/qmk/qmk_firmware) and the Weikav / LEKU vendor fork (`hangshengkeji/qmk_firmware`). Licensed under **GPL-2.0-or-later** (see [`LICENSE`](LICENSE)).
