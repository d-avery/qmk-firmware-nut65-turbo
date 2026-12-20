// Copyright 2024 sdk66 (@sdk66)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wls.h"
#include "usb_main.h"
#include "lightbar.h"
#ifndef LPWR_UART_WAKEUP_DISABLE
#    include "uart.h"
#endif

extern void matrix_init_pins(void);

static ioline_t col_pins[MATRIX_COLS] = MATRIX_COL_PINS;
static ioline_t row_pins[MATRIX_ROWS] = MATRIX_ROW_PINS;

bool hs_modeio_detection(bool update, uint8_t *mode, uint8_t last_btdev) {
    static uint32_t scan_timer = 0x00;

    if (!update && (timer_elapsed32(scan_timer) <= HS_MODEIO_DETECTION_TIME)) {
        return false;
    }
    scan_timer = timer_read32();

#if defined(HS_BT_DEF_PIN) && defined(HS_2G4_DEF_PIN)
    uint8_t        now_mode  = 0x00;
    uint8_t        hs_mode   = 0x00;
    static uint8_t last_mode = 0x00;
    bool           sw_mode   = false;

    now_mode  = (HS_GET_MODE_PIN(HS_USB_PIN_STATE) ? 3 : (HS_GET_MODE_PIN(HS_BT_PIN_STATE) ? 1 : (HS_GET_MODE_PIN(HS_2G4_PIN_STATE) ? 2 : 0)));
    hs_mode   = (*mode >= DEVS_BT1 && *mode <= DEVS_BT5) ? 1 : ((*mode == DEVS_2G4) ? 2 : ((*mode == DEVS_USB) ? 3 : 0));
    sw_mode   = ((update || (last_mode == now_mode)) && (hs_mode != now_mode));
    last_mode = now_mode;

    switch (now_mode) {
        case 1:
            *mode = hs_bt;
            if (sw_mode) {
                wireless_devs_change(wireless_get_current_devs(), last_btdev, false);
            }
            break;
        case 2:
            *mode = hs_2g4;
            if (sw_mode) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_2G4, false);
            }
            break;
        case 3:
            *mode = hs_usb;
            if (sw_mode) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_USB, false);
            }
            break;
        default:
            break;
    }

    if (sw_mode) {
        hs_rgb_blink_set_timer(timer_read32());
        suspend_wakeup_init();
        return true;
    }
#else
    (void)last_btdev;
    *mode = hs_none;
#endif

    return false;
}

static uint32_t hs_linker_rgb_timer = 0x00;

bool hs_mode_scan(bool update, uint8_t mode, uint8_t last_btdev) {
    if (hs_modeio_detection(update, &mode, last_btdev)) {
        return true;
    }
    hs_rgb_blink_hook();
    return false;
}

void hs_rgb_blink_set_timer(uint32_t time) {
    hs_linker_rgb_timer = time;
}

uint32_t hs_rgb_blink_get_timer(void) {
    return hs_linker_rgb_timer;
}

extern bool state;

uint32_t hs_sleep_timeout_to_ms(uint8_t setting) {
    switch (setting) {
        case hs_sleep_timeout_none:
            return 0;
        case hs_sleep_timeout_1min:
            return 1 * 60000;
        case hs_sleep_timeout_3min:
            return 3 * 60000;
        case hs_sleep_timeout_5min:
            return 5 * 60000;
        case hs_sleep_timeout_10min:
            return 10 * 60000;
        case hs_sleep_timeout_20min:
            return 20 * 60000;
        case hs_sleep_timeout_30min:
            return 30 * 60000;
        case hs_sleep_timeout_vendor:
        default:
            return HS_SLEEP_TIMEOUT;
    }
}

bool hs_rgb_blink_hook(void) {
    if (wireless_get_current_devs() == DEVS_USB || lpwr_get_state() != LPWR_NORMAL) {
        return false;
    }

    static uint8_t last_status;
    static bool    hs_connect = false;

    if (last_status != *md_getp_state()) {
        last_status = *md_getp_state();
        hs_rgb_blink_set_timer(0x00);
    }

    switch (*md_getp_state()) {
        case MD_STATE_NONE:
            hs_rgb_blink_set_timer(0x00);
            break;

        case MD_STATE_DISCONNECTED:
            if (hs_rgb_blink_get_timer() == 0x00) {
                hs_rgb_blink_set_timer(timer_read32());
                if (hs_connect) {
                    hs_connect = false;
                    extern void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);
                    wireless_devs_change_kb(wireless_get_current_devs(), wireless_get_current_devs(), false);
                }
            } else {
                uint32_t limit = state ? HS_PAIR_TIMEOUT : HS_LBACK_TIMEOUT;
                if (timer_elapsed32(hs_rgb_blink_get_timer()) >= limit) {
                    hs_rgb_blink_set_timer(timer_read32());
                    md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
                    wait_ms(200);
                    lpwr_set_timeout_manual(true);
                }
            }
            break;

        case MD_STATE_CONNECTED:
            hs_connect = true;
            /* Connected idle sleep is handled solely by lowpower.c (last_input_activity_elapsed)
             * to avoid dual-timer races setting a stale manual_timeout across sleep/wake. */
            hs_rgb_blink_set_timer(0x00);
            break;

        case MD_STATE_PAIRING:
            if (hs_rgb_blink_get_timer() == 0x00) {
                hs_rgb_blink_set_timer(timer_read32());
            } else {
                uint32_t hs_pair_timer = (wireless_get_current_devs() == DEVS_2G4) ? HS_PAIR_TIMEOUT1 : HS_PAIR_TIMEOUT;
                if (timer_elapsed32(hs_rgb_blink_get_timer()) >= hs_pair_timer) {
                    hs_rgb_blink_set_timer(timer_read32());
                    md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
                    wait_ms(200);
                    lpwr_set_timeout_manual(true);
                }
            }
            break;

        default:
            break;
    }

    return true;
}

void lpwr_exti_init_hook(void) {
#ifdef HS_BT_DEF_PIN
    setPinInputHigh(HS_BT_DEF_PIN);
    waitInputPinDelay();
    palEnableLineEventI(HS_BT_DEF_PIN, PAL_EVENT_MODE_BOTH_EDGES);
#endif

#ifdef HS_2G4_DEF_PIN
    setPinInputHigh(HS_2G4_DEF_PIN);
    waitInputPinDelay();
    palEnableLineEventI(HS_2G4_DEF_PIN, PAL_EVENT_MODE_BOTH_EDGES);
#endif

    if (lower_sleep) {
#if DIODE_DIRECTION == ROW2COL
        /* Low-battery shutdown: disarm all keys and UART RX so only USB cable insertion can wake STOP. */
        for (uint8_t i = 0; i < ARRAY_SIZE(col_pins); i++) {
            if (col_pins[i] != NO_PIN) {
                setPinInputHigh(col_pins[i]);
            }
        }
        for (uint8_t i = 0; i < ARRAY_SIZE(row_pins); i++) {
            if (row_pins[i] != NO_PIN) {
                palDisableLineEventI(row_pins[i]);
            }
        }
#    ifndef LPWR_UART_WAKEUP_DISABLE
        palDisableLineEventI(UART_RX_PIN);
#    endif
        waitInputPinDelay();
#endif
    } else if (travel_lock) {
#if DIODE_DIRECTION == ROW2COL
        /* Only arm Insert (row 0, col 14) for EXTI wake: unselect all other columns
         * (input pull-up, matching matrix.c), drive col 14 LOW, and disable EXTI on
         * all other rows + UART RX so 66/67 keys and UART traffic cannot wake STOP. */
        for (uint8_t i = 0; i < ARRAY_SIZE(col_pins); i++) {
            if (col_pins[i] != NO_PIN && i != TRAVEL_LOCK_WAKE_COL) {
                setPinInputHigh(col_pins[i]);
            }
        }
        setPinOutput(col_pins[TRAVEL_LOCK_WAKE_COL]);
        writePinLow(col_pins[TRAVEL_LOCK_WAKE_COL]);
        for (uint8_t i = 0; i < ARRAY_SIZE(row_pins); i++) {
            if (row_pins[i] != NO_PIN && i != TRAVEL_LOCK_WAKE_ROW) {
                palDisableLineEventI(row_pins[i]);
            }
        }
#    ifndef LPWR_UART_WAKEUP_DISABLE
        palDisableLineEventI(UART_RX_PIN);
#    endif
        waitInputPinDelay();
#endif
    }

    setPinInput(HS_BAT_CABLE_PIN);
    waitInputPinDelay();
    palEnableLineEventI(HS_BAT_CABLE_PIN, PAL_EVENT_MODE_RISING_EDGE);
    if (!travel_lock && !lower_sleep) {
        palEnableLineEventI(A12, PAL_EVENT_MODE_RISING_EDGE);
    }
}

void palcallback_cb(uint8_t line) {
    switch (line) {
        case 18:
            lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_USB);
            break;
        case PAL_PAD(HS_BAT_CABLE_PIN):
            lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_CABLE);
            break;
#ifdef HS_2G4_DEF_PIN
        case PAL_PAD(HS_2G4_DEF_PIN):
            lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_SWITCH);
            break;
#endif
#ifdef HS_BT_DEF_PIN
        case PAL_PAD(HS_BT_DEF_PIN):
            lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_SWITCH);
            break;
#endif
        default:
            break;
    }
}

void lpwr_stop_hook_pre(void) {
    led_rail_set_power(false);
    lightbar_mux_sleep();

    state = false;
    if (lower_sleep || travel_lock) {
        if (USB_DRIVER.state != USB_STOP) {
            usb_power_disconnect();
            usbDisconnectBus(&USBD1);
            usbStop(&USBD1);
        }
        lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_UART);
    }
}

static bool lpwr_check_usb_inserted(void) {
    /* Unplugging USB-C can generate a rising-edge contact bounce on HS_BAT_CABLE_PIN
     * as VBUS drops. Require the pin to stay steadily HIGH for 50ms before waking. */
    for (uint8_t i = 0; i < 5; i++) {
        wait_ms(10);
        if (!readPin(HS_BAT_CABLE_PIN)) {
            return false;
        }
    }
    return true;
}

static bool travel_lock_check_wake_combo(void) {
    /* Scan for up to 500ms while Insert is held to verify Caps Lock + Right Shift + Insert
     * are held together for 2 consecutive scans (20ms debounced), rejecting bag-smash
     * multi-key presses (>4 keys) and tolerating initial switch bounce on Insert. */
    matrix_init_pins();

    uint8_t match_streak   = 0;
    uint8_t missing_streak = 0;
    uint8_t mash_streak    = 0;

    for (uint8_t attempt = 0; attempt < 50; attempt++) {
        wait_ms(10);

        uint8_t total_pressed = 0;
        bool    caps_down     = false;
        bool    rshift_down   = false;
        bool    ins_down      = false;

        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            if (col_pins[c] == NO_PIN) {
                continue;
            }
            gpio_set_pin_output(col_pins[c]);
            gpio_write_pin_low(col_pins[c]);
            wait_us(30);
            for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
                if (row_pins[r] != NO_PIN && gpio_read_pin(row_pins[r]) == 0) {
                    total_pressed++;
                    if (r == TRAVEL_LOCK_CAPS_ROW && c == TRAVEL_LOCK_CAPS_COL) {
                        caps_down = true;
                    }
                    if (r == TRAVEL_LOCK_RSHIFT_ROW && c == TRAVEL_LOCK_RSHIFT_COL) {
                        rshift_down = true;
                    }
                    if (r == TRAVEL_LOCK_WAKE_ROW && c == TRAVEL_LOCK_WAKE_COL) {
                        ins_down = true;
                    }
                }
            }
            gpio_set_pin_input_high(col_pins[c]);
            wait_us(30);
        }

        if (caps_down && rshift_down && ins_down && total_pressed <= 4) {
            if (++match_streak >= 2) {
                return true;
            }
        } else {
            match_streak = 0;
        }

        if (!ins_down) {
            if (++missing_streak >= 3) {
                return false;
            }
        } else {
            missing_streak = 0;
        }

        if (total_pressed > 4) {
            if (++mash_streak >= 5) {
                return false;
            }
        } else {
            mash_streak = 0;
        }
    }

    return false;
}

bool lpwr_should_reenter_stop_hook(void) {
    return travel_lock || lower_sleep;
}

void lpwr_stop_hook_post(void) {
    if (lower_sleep) {
        switch (lpwr_get_sleep_wakeupcd()) {
            case LPWR_WAKEUP_USB:
            case LPWR_WAKEUP_CABLE:
                if (lpwr_check_usb_inserted()) {
                    lower_sleep = false;
                    lpwr_set_state(LPWR_WAKEUP);
                } else {
                    lpwr_set_state(LPWR_STOP);
                }
                break;
            default:
                lpwr_set_state(LPWR_STOP);
                break;
        }
    } else if (travel_lock) {
        switch (lpwr_get_sleep_wakeupcd()) {
            case LPWR_WAKEUP_USB:
            case LPWR_WAKEUP_CABLE:
                if (lpwr_check_usb_inserted()) {
                    travel_lock              = false;
                    travel_lock_wait_release = false;
                    travel_lock_wake_time    = timer_read32();
                    lpwr_set_state(LPWR_WAKEUP);
                } else {
                    lpwr_set_state(LPWR_STOP);
                }
                break;
            case LPWR_WAKEUP_MATRIX:
                if (travel_lock_check_wake_combo()) {
                    travel_lock              = false;
                    travel_lock_wait_release = true;
                    travel_lock_wake_time    = timer_read32();
                    lpwr_set_state(LPWR_WAKEUP);
                } else {
                    lpwr_set_state(LPWR_STOP);
                }
                break;
            default:
                lpwr_set_state(LPWR_STOP);
                break;
        }
    }
}

void via_custom_value_command_kb(uint8_t *data, uint8_t length);
extern void last_matrix_activity_trigger(void);

/* Override via_custom_value_command() so that setting Backlight Effect = 0 ("All Off")
 * in VIA turns off only the key LEDs via LED_FLAG_NONE instead of disabling rgb_matrix_task,
 * keeping the independent Front Light Bar and status indicators functional. */
void via_custom_value_command(uint8_t *data, uint8_t length) {
    uint8_t *command_id = &(data[0]);
    uint8_t *channel_id = &(data[1]);
    uint8_t *value_id   = &(data[2]);
    uint8_t *value_data = &(data[3]);

    hs_rgb_blink_set_timer(timer_read32());
    last_matrix_activity_trigger();

#if defined(RGB_MATRIX_ENABLE)
    if (*channel_id == id_qmk_rgb_matrix_channel) {
        if (*value_id == id_qmk_rgb_matrix_effect) {
            if (*command_id == id_custom_get_value) {
                value_data[0] = (rgb_matrix_is_enabled() && rgb_matrix_get_flags() != LED_FLAG_NONE) ? rgb_matrix_get_mode() : 0;
                return;
            } else if (*command_id == id_custom_set_value) {
                if (value_data[0] == 0) {
                    rgb_matrix_enable_noeeprom();
                    rgb_matrix_set_flags_noeeprom(LED_FLAG_NONE);
                } else {
                    rgb_matrix_enable_noeeprom();
                    rgb_matrix_set_flags_noeeprom(LED_FLAG_ALL);
                    rgb_matrix_mode_noeeprom(value_data[0]);
                }
                return;
            }
        }
        via_qmk_rgb_matrix_command(data, length);
        return;
    }
#endif

    via_custom_value_command_kb(data, length);
}

void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    // data = [ command_id, channel_id, value_id, value_data ]
    uint8_t *command_id = &(data[0]);
    uint8_t *channel_id = &(data[1]);
    uint8_t *value_id   = &(data[2]);
    uint8_t *value_data = &(data[3]);

    if (*channel_id != id_custom_channel) {
        *command_id = id_unhandled;
        return;
    }

    switch (*command_id) {
        case id_custom_get_value: {
            switch (*value_id) {
                case id_sleep_timeout:
                    value_data[0] = hs_get_sleep_timeout();
                    break;
                case id_lightbar_brightness:
                    value_data[0] = lightbar_get_val();
                    break;
                case id_lightbar_effect:
                    value_data[0] = lightbar_get_mode();
                    break;
                case id_lightbar_effect_speed:
                    value_data[0] = lightbar_get_speed();
                    break;
                case id_lightbar_color:
                    value_data[0] = lightbar_get_hue();
                    value_data[1] = lightbar_get_sat();
                    break;
                case id_low_latency:
                    value_data[0] = hs_get_low_latency() ? 1 : 0;
                    break;
                case id_indicator_leds:
                    value_data[0] = hs_get_indicator_leds() ? 1 : 0;
                    break;
                case id_battery_status: {
                    uint8_t bat   = *md_getp_bat();
                    value_data[0] = (bat > 100) ? 100 : bat;
                    value_data[1] = charging_state ? 1 : 0;
                    value_data[2] = bat_full_flag ? 1 : 0;
                } break;
                default:
                    *command_id = id_unhandled;
                    break;
            }
        } break;

        case id_custom_set_value: {
            bool updated = true;
            switch (*value_id) {
                case id_sleep_timeout:
                    if (value_data[0] <= hs_sleep_timeout_vendor) {
                        hs_set_sleep_timeout(value_data[0]);
                    }
                    break;
                case id_lightbar_brightness:
                    lightbar_set_val(value_data[0]);
                    break;
                case id_lightbar_effect:
                    lightbar_set_mode(value_data[0]);
                    break;
                case id_lightbar_effect_speed:
                    lightbar_set_speed(value_data[0]);
                    break;
                case id_lightbar_color:
                    lightbar_set_hs(value_data[0], value_data[1]);
                    break;
                case id_low_latency:
                    hs_set_low_latency(value_data[0] != 0);
                    break;
                case id_indicator_leds:
                    hs_set_indicator_leds(value_data[0] != 0);
                    break;
                default:
                    *command_id = id_unhandled;
                    updated     = false;
                    break;
            }
            if (updated) {
                eeconfig_confinfo_mark_dirty();
            }
        } break;

        case id_custom_save: {
            eeconfig_confinfo_update();
        } break;

        default: {
            *command_id = id_unhandled;
        } break;
    }
}

bool via_command_kb(uint8_t *data, uint8_t length) {
    hs_rgb_blink_set_timer(timer_read32());
    last_matrix_activity_trigger();

    if (data[0] == id_eeprom_reset) {
        extern void replaced_hid_send(uint8_t *data, uint8_t length);
        hs_reset_settings();
        replaced_hid_send(data, length);
        return true;
    }
    return false;
}
