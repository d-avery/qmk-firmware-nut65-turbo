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

Load [`NUT65.json`](NUT65.json) in VIA's **Design** tab (with V3 definitions enabled). From VIA you can configure:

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

## Firmware Improvements & Bug Fixes

Summary of changes made on top of the stock Weikav / LEKU NUT65 firmware:

### USB Enumeration & Reconnection
* **Fixed 5–20 s USB enumeration stalls (`Fn + T` / wake from sleep):**
  * Raised `WB32_USB_USB1_IRQ_PRIORITY` from `13` (lowest on the chip, below UART3, WS2812 SPI, and QSPI flash) to `6` in `mcuconf.h`.
  * Added `wb32_usb_ep0_kick()` in `nut65.c` to work around a race in the WB32 ChibiOS USB LLD (`hal_usb_lld.c` `usb_serve_ep0_handler()`), where a `SETUP` packet arriving right as an EP0 IN stage finishes could be left stranded in `OUTPKTRDY` until the host's 5 s control-transfer timeout expired.
  * Deferred EEPROM mode-change writes (`eeconfig_confinfo_mark_dirty()`) so switching to USB no longer triggers a synchronous SPI flash write / sector erase during host enumeration.
* **Clean USB reconnect & indicator handling:** Added `usb_transport_reconnect()` (proper D+ pull-up disconnect → bus disconnect → stop → delay → restart → pull-up enable), allowed `Fn + T` while already in USB mode to force a clean reconnect if not enumerated, stopped `T`-key flashing immediately once `USB_ACTIVE`, and avoided restarting connection blinks on already-active USB wakeups.

### Front Light Bar & RGB Matrix
* **Replaced legacy music-reactive light bar with an independent VIA RGB zone (`lightbar.c`/`.h`):** Removed the music controller mode, held the hardware LED mux (`B6`) low, and exposed all 80 front bar LEDs (indices `71`–`150`) to QMK/VIA with independent effect, speed, HSV color, and brightness (`1/255` minimum floor, `128/255` max cap, `R+G+B <= 255` current cap).
* **Fixed `RGB_TOG` / VIA Backlight Off:** Turning key backlight off (`RGB_TOG` or VIA Backlight Effect = `All Off`) now toggles `LED_FLAG_NONE` instead of disabling `rgb_matrix_task`, keeping the independent Front Light Bar and status indicators active.
* **Eliminated indicator flicker & EEPROM wear:** Rendered solid charging/battery LEDs directly (no 50 Hz flicker), debounced VIA slider/color EEPROM writes by 1.5 s, and removed unused `rgb_record` bloat.

### Travel Lock & Low-Power Sleep
* **Fixed dropped keypresses & spurious sleep after mode switching (`wls.c`, `nut65.c`):** Stock `hs_rgb_blink_hook()` kept running in USB mode against stale wireless state and checked `elapsed >= timeout` even when Sleep Timeout was `Never` (`timeout == 0`), repeatedly firing `lpwr_set_timeout_manual(true)` and dropping keypresses after switching between USB and wireless. Added `DEVS_USB` early return, `timeout > 0` guard, and the missing `suspend_wakeup_init()` on `KC_USB`.
* **Fixed VIA Wireless Sleep Timeout capped at 5 minutes (`lowpower.h`, `nut65.c`, `wls.c`):** Wired `lpwr_set_timeout_value()` to the configured VIA Sleep Timeout so `10 / 20 / 30 min` and `Never` are actually honored instead of being overridden by `lowpower.c`'s hardcoded 5-minute `LPWR_TIMEOUT`.
* **Added Travel Lock (`TRV_LCK`, `Fn + Right Shift + Insert` on `default`):** Puts LEDs, USB, wireless radio, and MCU into WB32 STOP LP4 deep sleep with only `Insert` and USB VBUS armed for wake (`Caps Lock + Right Shift + Insert` with anti-mash combo verification, or USB plug-in with 50 ms debounce so unplugging USB does not wake the keyboard). Rejects invalid wakes straight back into STOP with all key input suppressed until cleanly awake and released.
* **Fixed low-battery sleep, USB suspend power, and battery meter (`nut65.c`, `wls.c`):** Hardened 0%-battery `lower_sleep` (disabled row/UART/A12 EXTI, removed dead `wait_ms(200)` / unpumped UART send before `__WFI()`, added 50 ms USB-insert debounce), cut `HS_LED_BOOSTING_PIN` (`A9`) in `suspend_power_down_kb()`, polled battery immediately at boot, and changed `Fn + Space` battery indicator from floor to ceiling rounding (`91–100%` lights all 10 keys).
* **Fixed WB32 STOP mode & EXTI bugs:**
  * Fixed bitshift typo `NVIC->ICPR[i] = (0x01UL < j)` → `<<` in `lpwr_wb32.c` that failed to clear pending NVIC interrupts before `__WFI()`.
  * Fixed an interrupt-masking race in `lowpower.c` / `lpwr_wb32.c`: `lpwr_exti_init()` ran under `chSysLock()`, but `palEnableLineEvent()` unlocked interrupts before `irqInit()`, allowing a pending EXTI to fire `palcallback()` and call `irqDeinit()` before `__WFI()`. Switched to `chSysDisable()` + `palEnableLineEventI()` / `palDisableLineEventI()`.
  * Removed `nvicEnableVector(USBP_WKUP_IRQn, 6)` in `wls.c` (unhandled vector pointing to `_unhandled_exception`).

### Wireless Stack & NKRO
* **Fixed 2.4G / Bluetooth NKRO bugs (`wireless_send_nkro()`):** Fixed out-of-bounds reads/writes on the 6KRO/NKRO buffers, duplicate key slots across 6KRO and NKRO reports, and a bounded 50 ms wait on `smsg_is_busy()` instead of an unbounded spin.
* **Fixed UART message queue bugs (`module.c`):** Fixed `smsg_retry = 0` reset bug that prevented failed wireless module packets from ever timing out and popping, and added bounds checks in `md_receive_msg_task()` to prevent corrupted raw packet lengths from overflowing `md_rev_payload`.
* **Added Linux `hid-bpf` fixup (`hid-bpf/0010-Weikav__NUT65-2g4-nkro.bpf.c`):** Patches the 2.4G dongle's buggy NKRO HID descriptor (`Input (Array)` → `Input (Variable)`) so keys 7+ work over 2.4G on Linux.

### Hardware & Keymap Cleanup
* **Fixed `DEB_TOG` / Low-Latency Mode:** Corrected inverted boot-vs-toggle polarity in `nut65.c` and fixed `quantum/debounce/sym_defer_g.c` checking hardcoded `DEBOUNCE` instead of `hs_deb` (which made low-latency mode a no-op).
* **Removed dead / phantom hardware definitions:** Dropped unused rotary encoder definitions on `B6`/`B7` (conflicted with light bar mux pins), removed the dummy 6th `NO_PIN` matrix row (`6×15` → `5×15`), and stripped unused Mac-specific layers/keycodes (`_MBL`, `_MFL`, `SYS_CUT`).
* **Cleaned up keymaps & VIA definition:** Kept `keymaps/default` aligned with standard 65% stock legends (with light bar & Travel Lock shortcuts), added an alternate `david-mode` keymap, and updated `NUT65.json` to match.
