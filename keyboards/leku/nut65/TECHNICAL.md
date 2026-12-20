# Technical Changelog (Stock → NUT65 Turbo)

Detailed under-the-hood breakdown of every firmware fix and architectural change made on top of the stock Weikav / LEKU NUT65 vendor firmware (`hangshengkeji/qmk_firmware@1f4b3e6fef`).

## USB Enumeration & Reconnection

* **Fixed 5–20 s USB enumeration stalls (`Fn + T` / wake from sleep):**
  * **USB IRQ priority (`mcuconf.h`):** Raised `WB32_USB_USB1_IRQ_PRIORITY` from `13` (lowest on the chip, below UART3, WS2812 SPI, and QSPI flash) to `6`.
  * **WB32 ChibiOS USB LLD EP0 race (`nut65.c`):** Added `wb32_usb_ep0_kick()` (guarded with `chSysDisable()`/`chSysEnable()`) to recover from a race in `lib/chibios-contrib/.../USBv1/hal_usb_lld.c` (`usb_serve_ep0_handler()`), where a `SETUP` packet arriving right as an EP0 IN stage finishes (`USB_EP0_IN_TX`) can be left stranded in `OUTPKTRDY` after `ep0state` returns to `USB_EP0_STP_WAITING`, stalling enumeration until the host's 5 s `USB_CTRL_GET_TIMEOUT` expires.
  * **Deferred SPI flash writes (`nut65.c`):** Mode switches call `eeconfig_confinfo_mark_dirty()` instead of writing immediately, avoiding synchronous external SPI flash erases/writes during USB host enumeration.
* **Clean USB reconnect & indicator handling (`transport.c`, `nut65.c`):**
  * Added `usb_transport_reconnect()` (proper D+ pull-up disconnect → `usbDisconnectBus` → `usbStop` → 100 ms delay → `restart_usb_driver` → D+ pull-up enable).
  * Pressing `Fn + T` while already in `DEVS_USB` forces a clean reconnect if `USB_DRIVER.state != USB_ACTIVE`.
  * Cleared `T`-key flashing immediately once `USB_DRIVER.state == USB_ACTIVE`, and avoided restarting connection blinks on already-active USB wakeups in `suspend_wakeup_init_kb()`.

## Front Light Bar & RGB Matrix

* **Independent VIA RGB zone (`lightbar.c`, `lightbar.h`, `wls.c`, `NUT65.json`):**
  * Removed the legacy music-reactive light bar mode and held the hardware LED mux (`B6`) permanently low so all 80 front bar LEDs (indices `71`–`150`) are driven directly by QMK.
  * Exposed independent VIA controls for effect (`Off`, `Solid Color`, `Breathing`, `Color Cycle`, `Rainbow Wave L→R / R→L`, `Rainbow Center-Out`, and `Sync with Backlight` with independent brightness via an unscaled per-LED shadow cache so incremental RGB animations like `Raindrops` and `Digital Rain` are not compounded across frames), speed, HSV color, and brightness (`1/255` minimum floor, `128/255` max cap, `R+G+B <= 255` per-LED current cap).
  * Rendered all 80 light bar LEDs once per frame in `rgb_matrix_indicators_kb()` (after all effect chunks finish, right before `FLUSHING`) so animations that write random LEDs outside `[led_min, led_max)` (`Jellybean Raindrops`, `Raindrops`, `Pixel Rain`) cannot bleed onto the light bar.
* **Fixed `RGB_TOG` / VIA Backlight Off (`nut65.c`, `wls.c`):**
  * Turning key backlight off (`RGB_TOG` or VIA Backlight Effect = `0`) toggles `LED_FLAG_NONE` while keeping `rgb_matrix_task` enabled so the Front Light Bar, status indicators, and battery monitor keep working.
* **Indicator flicker, EEPROM wear & bloat (`nut65.c`):**
  * Rendered solid charging/full/low-battery LEDs directly in `rgb_matrix_indicators_advanced_kb()` instead of re-arming 10 ms blinks (eliminating 50 Hz flicker).
  * Debounced VIA slider/color EEPROM writes by 1.5 s (`CONFINFO_SAVE_DEBOUNCE_MS`).
  * Removed unused `rgb_record` feature and storage bloat.

## Travel Lock, Sleep & Battery Management

* **Fixed dropped keypresses & spurious sleep after mode switching (`wls.c`, `nut65.c`):**
  * Stock `hs_rgb_blink_hook()` still ran in `DEVS_USB` against stale wireless module state and evaluated `timer_elapsed32(...) >= timeout` even when Sleep Timeout was `Never` (`timeout == 0`), repeatedly firing `lpwr_set_timeout_manual(true)`. Added `DEVS_USB` early return, `timeout > 0` guard, and the missing `suspend_wakeup_init()` on `KC_USB`.
* **Fixed VIA Wireless Sleep Timeout & auto-sleep wake race (`lowpower.c`, `lowpower.h`, `nut65.c`, `wls.c`):**
  * Stock `lowpower.c` hardcoded `LPWR_TIMEOUT = 300000` (5 min) and never exported or called `lpwr_set_timeout_value()`. Exported `lpwr_set_timeout_value()` and synced it to `hs_sleep_timeout_to_ms()` on boot, reset, and VIA changes so `10 / 20 / 30 min` and `Never` actually work.
  * Eliminated the stock dual-timer sleep race between `lowpower.c` (`last_input_activity_elapsed()`) and `wls.c` (`hs_rgb_blink_hook()`) that could set a stale `manual_timeout` across sleep/wake and bounce the board back into sleep while leaving a wake key repeating: guarded `hs_rgb_blink_hook()` to `LPWR_NORMAL`, removed its redundant connected idle-sleep trigger, added `clear_keyboard()` in `lpwr_presleep_cb()`, cleared `manual_timeout` in `lpwr_wakeup_cb()`, and reset `last_matrix_activity_trigger()` on VIA commands.
  * Fixed waking with held modifier combos (e.g. `Ctrl + C` sending bare `c`): set `LPWR_WAKEUP_DELAY = 0`, switched `lpwr_wakeup_cb()` from `suspend_wakeup_init()` (which ran `clear_mods()`/`clear_keys()` 200 ms into wake) to `suspend_wakeup_init_quantum()`, and skipped redundant `wireless_devs_change()` when 2.4G/BT is already `MD_STATE_CONNECTED`.
* **Added Travel Lock (`TRV_LCK`, `nut65.c`, `wls.c`, `lowpower.c`):**
  * Powers down LEDs (`A8`, `A9`), USB, and wireless radio (`MD_SND_CMD_DEVCTRL_USB` queued before `LPWR_PRESLEEP`), then enters WB32 STOP LP4 deep sleep.
  * Unselects 14/15 matrix columns (`setPinInputHigh`), drives `Insert`'s column low, disables EXTI on all other rows, `UART_RX_PIN`, and `A12` so only `Insert` and `HS_BAT_CABLE_PIN` (`A7`) can wake STOP.
  * Verifies `Caps Lock + Right Shift + Insert` over 2 consecutive 10 ms scans (rejecting >4-key bag mashing) or 50 ms steady-HIGH on `HS_BAT_CABLE_PIN` (ignoring USB-unplug contact bounce).
  * Loops rejected wakes directly back into `lpwr_enter_stop()` via `lpwr_should_reenter_stop_hook()`, blocks all key events in `pre_process_record_kb()` while locked, low-battery sleeping, or waiting for wake-combo release, and cleanly aborts normal auto-sleep if a key arrives during `LPWR_PRESLEEP`/`LPWR_STOP`.
* **Dynamic LED-rail power gating (`nut65.c`, `wls.c`):**
  * Automatically powers down `LED_POWER_EN_PIN` (`A8`) and `HS_LED_BOOSTING_PIN` (`A9`) after 500 ms (`LED_RAIL_IDLE_OFF_MS`) whenever both Key Backlight and Front Light Bar are off (or at 0 brightness) and no status indicator, blink, battery query, or charging/low-battery LED is active — eliminating idle WS2812 + 5 V boost quiescent draw (~70–100 mA) while awake without stopping `rgb_matrix_indicators_advanced_kb()` or battery monitoring.
  * Powers the rail back on immediately whenever any zone or indicator becomes active, with a non-blocking 15 ms post-wake `ws2812_setleds()` re-flush (`LED_RAIL_REFLASH_MS`) once the 5 V boost rail settles.
* **Hardened low-battery sleep, USB suspend & battery display (`nut65.c`, `wls.c`):**
  * Hardened 0%-battery `lower_sleep` with full row/UART/`A12` EXTI isolation, 50 ms USB-insert debounce, immediate STOP re-entry, and removal of the unpumped `md_send_devctrl` + `wait_ms(200)` stall before `__WFI()`.
  * Cut `HS_LED_BOOSTING_PIN` (`A9`) alongside `LED_POWER_EN_PIN` (`A8`) in `suspend_power_down_kb()`.
  * Added immediate `md_inquire_bat()` at boot (`wireless_post_task()`), changed `bat_query_render()` to ceiling rounding `(bat + 9) / 10` clamped to `1..10` (`91–100%` lights all 10 keys), and exposed read-only `id_battery_status` (`0x08` on custom channel `0`: `[percent, charging, full]`) for USB & 2.4G battery reporting in the KDE Plasmoid.
* **Fixed WB32 STOP mode & EXTI bugs (`lpwr_wb32.c`, `lowpower.c`, `wls.c`):**
  * Fixed bitshift typo `NVIC->ICPR[i] = (0x01UL < j)` → `<<` in `wb32_stop_mode()` that failed to clear pending NVIC interrupts before `__WFI()`.
  * Fixed an interrupt-masking race where `lpwr_exti_init()` ran under `chSysLock()` while `palEnableLineEvent()` re-enabled interrupts before `irqInit()`, allowing a pending EXTI to call `irqDeinit()` before `__WFI()`. Switched to `chSysDisable()` + `palEnableLineEventI()` / `palDisableLineEventI()`.
  * Removed `nvicEnableVector(USBP_WKUP_IRQn, 6)` in `wls.c` (unhandled vector pointing to `_unhandled_exception`).

## Wireless Stack & NKRO

* **Fixed 2.4G / Bluetooth NKRO & mouse bugs (`wireless.c`):**
  * Fixed out-of-bounds reads/writes on the 6KRO/NKRO buffers in `wireless_send_nkro()`, eliminated duplicate key slots across 6KRO and NKRO reports, bounded the `smsg_is_busy()` wait to 50 ms (pumping `md_main_task()` directly instead of re-entering `wireless_task()`), and fixed swapped vertical/horizontal wireless mouse scroll axes (`z`/`h`).
* **Fixed UART message queue & pairing overflow bugs (`module.c`, `smsg.c`, `smsg.h`):**
  * Fixed a 7-byte BSS buffer overflow during 2.4G pairing (`Fn + R` hold 3 s) where `md_send_product()` pushed a 43-byte Unicode product packet into `smsg` and `smsg_peek()` copied it into the 36-byte `md_pkt_payload`: raised `MD_SEND_PKT_PAYLOAD_MAX` to `SMSG_PAYLOAD_LEN` (`50`) and added a `max_size` bound to `smsg_peek()`.
  * Fixed the `smsg_retry = 0` reset bug in `md_send_pkt_task()` that prevented failed wireless packets from timing out and popping.
  * Added bounds checks (`data > MD_RAW_SIZE`, `data_count >= sizeof(md_rev_payload)`), an inter-byte 50 ms framing timeout, and `MD_REV_CMD_RAW_OUT` validation in `md_receive_msg_task()`.
* **Fixed long-press wireless/debounce holds & `KC_FTOG` (`nut65.c`, `wls.c`):**
  * Fixed `process_record_wls()` unconditionally overwriting `keycode_shadow` on every key event (which silently broke 3 s holds on `Fn + Q/W/E/R` or `Fn + D` if `Fn` was released first or another key was touched).
  * Fixed `hs_process_f_layer()` (`KC_FTOG`) so it truly swaps `1–=` ↔ `F1–F12` (instead of mapping `Fn + 1–=` to media keys and breaking digit entry), calls `clear_keys()` on toggle, and bypasses cleanly when disabled.
  * Avoided double EEPROM reset in `via_command_kb()` on `id_eeprom_reset`.
* **Linux 2.4G NKRO HID-BPF fixup (`hid-bpf/0010-Weikav__NUT65-2g4-nkro.bpf.c`):**
  * Patches the 2.4G dongle's 43-byte NKRO HID report descriptor on hotplug (`81 00` `Input (Data, Array)` → `81 02` `Input (Data, Variable)` and Usage Max `0x7C` → `0x77`) so Linux `hid-input` accepts keys 7+ over 2.4G.

## Debounce & Hardware Cleanup

* **Fixed Low-Latency Mode (`nut65.c`, `quantum/debounce/sym_defer_g.c`):**
  * Fixed inverted boot-vs-toggle polarity in `nut65.c` and fixed `sym_defer_g.c` checking hardcoded `DEBOUNCE` instead of `hs_deb` (which made low-latency mode a complete no-op on stock firmware).
* **Removed dead / phantom hardware definitions (`config.h`, `keyboard.json`, `nut65.c`, `NUT65.json`):**
  * Dropped nonexistent rotary encoder definitions on `B6`/`B7` (conflicted with light bar mux pins), removed the dummy 6th `NO_PIN` matrix row (`6×15` → `5×15`), and stripped unused Mac-specific layers/keycodes (`_MBL`, `_MFL`, `SYS_CUT`).
* **Keymaps (`keymaps/default`, `keymaps/david-mode`):**
  * Kept `default` aligned with stock 65% ANSI legends (adding Front Light Bar and Travel Lock shortcuts) and included an alternate personal layout in `david-mode`.
