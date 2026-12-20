// Copyright 2024 sdk66 (@sdk66)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "wls/wls.h"
#include "lightbar.h"
#include "ws2812.h"

#ifdef WIRELESS_ENABLE
#    include "wireless.h"
#    include "usb_main.h"
#    include "lowpower.h"
#    include "rgb_matrix_blink.h"
#endif

enum layers {
    _BASE = 0,
    _FN,
    _CAPS,
    _EXTRA,
    _UTIL,
};

#define CONFINFO_MAGIC 0xA5
#define CONFINFO_SAVE_DEBOUNCE_MS 1500
#define LED_RAIL_IDLE_OFF_MS 500
#define LED_RAIL_REFLASH_MS 15

typedef struct PACKED {
    uint8_t magic;
    uint8_t devs : 3;
    uint8_t last_btdevs : 3;
    uint8_t indicator_en : 1;
    uint8_t low_latency : 1;
    uint8_t sleep_timeout : 3;
    uint8_t f_layer_swap : 1;
    uint8_t lb_enable : 1;
    uint8_t _reserved : 3;
    uint8_t lb_mode;
    uint8_t lb_hue;
    uint8_t lb_sat;
    uint8_t lb_val;
    uint8_t lb_speed;
} confinfo_t;

_Static_assert(sizeof(confinfo_t) <= EECONFIG_KB_DATA_SIZE, "confinfo_t exceeds EECONFIG_KB_DATA_SIZE");

static confinfo_t confinfo;
static bool       confinfo_dirty       = false;
static uint32_t   confinfo_dirty_timer = 0;

uint32_t        post_init_timer       = 0x00;
bool            charging_state        = false;
bool            bat_full_flag         = false;
static uint32_t ee_clr_timer          = 0;
bool            test_white_light_flag = false;
uint8_t         test_color_cnt        = 0;
bool            lower_sleep               = false;
bool            travel_lock               = false;
bool            travel_lock_wait_release  = false;
uint32_t        travel_lock_wake_time     = 0;
static bool     travel_lock_pending       = false;
static uint32_t travel_lock_pending_timer = 0;
bool            bat_query_flag            = false;
uint16_t        hs_deb                = DEBOUNCE;
bool            start_paoma_flag      = true;

static bool     linker_ok            = false;
static uint32_t linker_time          = 0;
bool            linker_blink         = false;
static bool     led_rail_powered     = true;
static uint32_t led_rail_idle_timer  = 0;
static uint32_t led_rail_reflash_tmr = 0;

void hs_reset_settings(void);
void hs_color_test(void);
void hs_rgb_blink_hook_user(void);
void bat_indicators_hook(uint8_t index);
void nkr_indicators_hook(uint8_t index);
void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);
static bool led_rail_needed(void);

static bool bat_low_blink_on = false;

blink_rgb_t blink_rgbs[RGB_MATRIX_BLINK_COUNT] = {
    {.index = HS_RGB_BLINK_INDEX_VAI, .interval = 250, .times = 1, .color = {.r = 0xFF, .g = 0xFF, .b = 0xFF}, .blink_cb = NULL},
    {.index = HS_RGB_BLINK_INDEX_VAD, .interval = 250, .times = 1, .color = {.r = 0xFF, .g = 0xFF, .b = 0xFF}, .blink_cb = NULL},
    {.index = HS_RGB_BLINK_INDEX_SPI, .interval = 250, .times = 1, .color = {.r = 0xFF, .g = 0xFF, .b = 0xFF}, .blink_cb = NULL},
    {.index = HS_RGB_BLINK_INDEX_SPD, .interval = 250, .times = 1, .color = {.r = 0xFF, .g = 0xFF, .b = 0xFF}, .blink_cb = NULL},
    {.index = HS_RGB_BLINK_INDEX_DEB, .interval = 250, .times = 1, .color = {.r = 0xFF, .g = 0xFF, .b = 0xFF}, .blink_cb = NULL},
    {.index = HS_RGB_BLINK_INDEX_TRAVEL, .interval = 120, .times = 2, .color = {.r = 0xFF, .g = 0x00, .b = 0x00}, .blink_cb = NULL},
    {.index = RGB_MATRIX_BLINK_INDEX_BAT, .interval = 500, .times = 0xFF, .color = {.r = 0x00, .g = 0x00, .b = 0x00}, .blink_cb = bat_indicators_hook},
    {.index = RGB_MATRIX_BLINK_INDEX_ALL, .interval = 250, .times = 3, .color = {.r = WIITE_B, .g = 0x00, .b = 0x00}, .blink_cb = nkr_indicators_hook},
};

void nkr_indicators_hook(uint8_t index) {
    if (index == RGB_MATRIX_BLINK_INDEX_ALL) {
        blink_rgb_t *entry = &blink_rgbs[RGB_MATRIX_BLINK_COUNT - 1];
        if (entry->color.r == WIITE_B && entry->color.g == 0x00 && entry->color.b == 0x00) {
            rgb_matrix_blink_set_color(index, 0x00, 0x00, WIITE_B);
            rgb_matrix_blink_set_times(index, 1);
            rgb_matrix_blink_set(index);
        } else if (entry->color.r == 0x00 && entry->color.g == 0x00 && entry->color.b == WIITE_B) {
            rgb_matrix_blink_set_color(index, 0x00, WIITE_B, 0x00);
            rgb_matrix_blink_set_times(index, 1);
            rgb_matrix_blink_set(index);
        }
    }
}

void bat_indicators_hook(uint8_t index) {
    static uint32_t battery_process_time = 0;

    if (!charging_state && (*md_getp_bat() <= BATTERY_CAPACITY_LOW)) {
        bat_low_blink_on = !bat_low_blink_on;

        if (*md_getp_bat() <= BATTERY_CAPACITY_STOP) {
            if (!battery_process_time) {
                battery_process_time = timer_read32();
            }

            if (timer_elapsed32(battery_process_time) > 25000) {
                clear_keyboard();
                if (timer_elapsed32(battery_process_time) > 26000) {
                    clear_keyboard();
                    layer_clear();
                    battery_process_time = 0;
                    lower_sleep          = true;
                    *md_getp_state()     = MD_STATE_DISCONNECTED;
                    md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
                    lpwr_set_timeout_manual(true);
                }
            }
        } else {
            battery_process_time = 0;
        }
    } else {
        battery_process_time = 0;
        bat_low_blink_on     = false;
    }

    rgb_matrix_blink_set_interval_times(index, 500, 0xFF);
    rgb_matrix_blink_set(index);
}

bool rgb_matrix_blink_user(blink_rgb_t *blink_rgb) {
    switch (blink_rgb->index) {
        case RGB_MATRIX_BLINK_INDEX_BAT:
            /* Battery/charging LED is rendered directly in rgb_matrix_indicators_advanced_kb
             * so charging/full stays solid (no 50Hz flicker) and low-battery blinks cleanly. */
            return false;

        default:
            if (test_white_light_flag) {
                return false;
            }
            break;
    }

    return true;
}

static void sync_lightbar_to_confinfo(void) {
    lightbar_config_t lb;
    lightbar_get_config(&lb);
    confinfo.lb_enable = lb.enable ? 1 : 0;
    confinfo.lb_mode   = lb.mode;
    confinfo.lb_hue    = lb.hue;
    confinfo.lb_sat    = lb.sat;
    confinfo.lb_val    = lb.val;
    confinfo.lb_speed  = lb.speed;
}

void eeconfig_confinfo_update(void) {
    sync_lightbar_to_confinfo();
    eeconfig_update_kb_datablock(&confinfo);
    confinfo_dirty = false;
}

void eeconfig_confinfo_mark_dirty(void) {
    confinfo_dirty       = true;
    confinfo_dirty_timer = timer_read32();
}

uint8_t hs_get_sleep_timeout(void) {
    return confinfo.sleep_timeout;
}

void hs_set_sleep_timeout(uint8_t sleep_timeout) {
    confinfo.sleep_timeout = sleep_timeout;
    lpwr_set_timeout_value(hs_sleep_timeout_to_ms(confinfo.sleep_timeout));
}

bool hs_get_low_latency(void) {
    return confinfo.low_latency != 0;
}

void hs_set_low_latency(bool enable) {
    confinfo.low_latency = enable ? 1 : 0;
    hs_deb               = enable ? 1 : DEBOUNCE;
}

bool hs_get_indicator_leds(void) {
    return confinfo.indicator_en != 0;
}

void hs_set_indicator_leds(bool enable) {
    confinfo.indicator_en = enable ? 1 : 0;
}

void eeconfig_confinfo_default(void) {
    memset(&confinfo, 0, sizeof(confinfo));
    confinfo.magic         = CONFINFO_MAGIC;
    confinfo.devs          = wireless_get_current_devs();
    confinfo.last_btdevs   = 1;
    confinfo.indicator_en  = 1;
    confinfo.low_latency   = 0;
    confinfo.sleep_timeout = hs_sleep_timeout_vendor;
    confinfo.f_layer_swap  = 0;
    confinfo.lb_enable     = 1;
    confinfo.lb_mode       = LB_MODE_RAINBOW_LR;
    confinfo.lb_hue        = 0;
    confinfo.lb_sat        = 255;
    confinfo.lb_val        = 96;
    confinfo.lb_speed      = 128;

    lightbar_config_t lb = {
        .enable = true,
        .mode   = confinfo.lb_mode,
        .hue    = confinfo.lb_hue,
        .sat    = confinfo.lb_sat,
        .val    = confinfo.lb_val,
        .speed  = confinfo.lb_speed,
    };
    lightbar_init(&lb);
    hs_deb = DEBOUNCE;
    lpwr_set_timeout_value(hs_sleep_timeout_to_ms(confinfo.sleep_timeout));

    eeconfig_confinfo_update();

    set_single_persistent_default_layer(_BASE);
    layer_move(0);

#if defined(NKRO_ENABLE) && defined(FORCE_NKRO)
    keymap_config.nkro = 1;
    eeconfig_update_keymap(keymap_config.raw);
#endif
}

void eeconfig_confinfo_init(void) {
    eeconfig_read_kb_datablock(&confinfo);
    if (confinfo.magic != CONFINFO_MAGIC) {
        eeconfig_confinfo_default();
        return;
    }

    lightbar_config_t lb = {
        .enable = confinfo.lb_enable != 0,
        .mode   = confinfo.lb_mode,
        .hue    = confinfo.lb_hue,
        .sat    = confinfo.lb_sat,
        .val    = confinfo.lb_val,
        .speed  = confinfo.lb_speed,
    };
    lightbar_init(&lb);
    hs_deb = confinfo.low_latency ? 1 : DEBOUNCE;
    lpwr_set_timeout_value(hs_sleep_timeout_to_ms(confinfo.sleep_timeout));
}

void keyboard_post_init_kb(void) {
#ifdef CONSOLE_ENABLE
    debug_enable = true;
#endif

    eeconfig_confinfo_init();

#ifdef LED_POWER_EN_PIN
    gpio_set_pin_output(LED_POWER_EN_PIN);
    gpio_write_pin_high(LED_POWER_EN_PIN);
#endif

#ifdef MM_BT_DEF_PIN
    setPinInputHigh(MM_BT_DEF_PIN);
#endif

#ifdef MM_2G4_DEF_PIN
    setPinInputHigh(MM_2G4_DEF_PIN);
#endif

#ifdef USB_POWER_EN_PIN
    gpio_write_pin_low(USB_POWER_EN_PIN);
    gpio_set_pin_output(USB_POWER_EN_PIN);
#endif

#ifdef HS_BAT_CABLE_PIN
    setPinInput(HS_BAT_CABLE_PIN);
#endif

#ifdef BAT_FULL_PIN
    setPinInputHigh(BAT_FULL_PIN);
#endif

#ifdef HS_LED_BOOSTING_PIN
    gpio_set_pin_output(HS_LED_BOOSTING_PIN);
#endif

    led_rail_powered = false;
    led_rail_set_power(true);

    /* Keep rgb_matrix enabled while awake so independent Front Light Bar and
     * status indicators keep rendering even when key backlight is toggled off
     * via LED_FLAG_NONE. */
    if (!rgb_matrix_is_enabled()) {
        rgb_matrix_enable_noeeprom();
        rgb_matrix_set_flags_noeeprom(LED_FLAG_NONE);
    }

#ifdef WIRELESS_ENABLE
    wireless_init();
#    if !(defined(MM_BT_DEF_PIN) && defined(MM_2G4_DEF_PIN))
    wireless_devs_change(!DEVS_USB, confinfo.devs, false);
#    endif
    post_init_timer = timer_read32();
#endif

#ifdef RGB_MATRIX_BLINK_INDEX_BAT
    rgb_matrix_blink_set_interval_times(RGB_MATRIX_BLINK_INDEX_BAT, 500, 0xFF);
    rgb_matrix_blink_set(RGB_MATRIX_BLINK_INDEX_BAT);
#endif

    keyboard_post_init_user();
}

#ifdef WIRELESS_ENABLE

void usb_power_connect(void) {
#    ifdef USB_POWER_EN_PIN
    gpio_write_pin_low(USB_POWER_EN_PIN);
#    endif
}

void usb_power_disconnect(void) {
#    ifdef USB_POWER_EN_PIN
    gpio_write_pin_high(USB_POWER_EN_PIN);
#    endif
}

void suspend_power_down_kb(void) {
    led_rail_set_power(false);

    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    led_rail_idle_timer = 0;
    if (led_rail_needed()) {
        led_rail_set_power(true);
    } else {
        lightbar_mux_init();
    }

    /* Avoid re-initializing USB or an already-connected wireless link on wake. */
    bool already_active =
        (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE) ||
        (wireless_get_current_devs() != DEVS_USB && *md_getp_state() == MD_STATE_CONNECTED);
    if (!already_active) {
        wireless_devs_change(wireless_get_current_devs(), wireless_get_current_devs(), false);
    }
    suspend_wakeup_init_user();
    hs_rgb_blink_set_timer(timer_read32());
}

bool lpwr_is_allow_timeout_hook(void) {
    return true;
}

void wireless_post_task(void) {
    // Post-init module setup
    if (post_init_timer && timer_elapsed32(post_init_timer) >= 100) {
        md_send_devctrl(MD_SND_CMD_DEVCTRL_FW_VERSION);   // get module fw version
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_BT_EN);  // timeout 30min to sleep in bt mode
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_2G4_EN); // timeout 30min to sleep in 2.4g mode
        if (confinfo.devs != DEVS_USB) {
            wireless_devs_change(!confinfo.devs, confinfo.devs, false);
        } else {
            md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
        }
        md_inquire_bat();
        post_init_timer = 0x00;
    }

    hs_mode_scan(false, confinfo.devs, confinfo.last_btdevs);
}

bool state = false;

static uint16_t       wls_long_press_keycode = 0x00;
static deferred_token wls_long_press_token   = INVALID_DEFERRED_TOKEN;

uint32_t wls_process_long_press(uint32_t trigger_time, void *cb_arg) {
    uint16_t keycode     = *((uint16_t *)cb_arg);
    wls_long_press_token = INVALID_DEFERRED_TOKEN;

    switch (keycode) {
        case KC_BT1: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT1, true);
                state = true;
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case KC_BT2: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT2, true);
                state = true;
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case KC_BT3: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT3, true);
                state = true;
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case KC_2G4: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_2g4) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_2G4, true);
                state = true;
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case DEB_TOG: {
            hs_set_low_latency(!hs_get_low_latency());
            if (hs_get_low_latency()) {
                rgb_matrix_blink_set_color(HS_RGB_BLINK_INDEX_DEB, 0xFF, 0x00, 0x00);
            } else {
                rgb_matrix_blink_set_color(HS_RGB_BLINK_INDEX_DEB, 0xFF, 0xFF, 0xFF);
            }
            rgb_matrix_blink_set_remain_time(HS_RGB_BLINK_INDEX_DEB, 0);
            rgb_matrix_blink_set_interval_times(HS_RGB_BLINK_INDEX_DEB, 250, 3);
            rgb_matrix_blink_set(HS_RGB_BLINK_INDEX_DEB);
            eeconfig_confinfo_update();
        } break;
        default:
            break;
    }

    return 0;
}

bool process_record_wls(uint16_t keycode, keyrecord_t *record) {
#    ifndef WLS_KEYCODE_PAIR_TIME
#        define WLS_KEYCODE_PAIR_TIME 3000
#    endif

#    define WLS_KEYCODE_EXEC(wls_dev)                                                                                       \
        do {                                                                                                                \
            if (record->event.pressed) {                                                                                    \
                if (wireless_get_current_devs() != (wls_dev))                                                               \
                    wireless_devs_change(wireless_get_current_devs(), (wls_dev), false);                                    \
                if (wls_long_press_token != INVALID_DEFERRED_TOKEN) {                                                       \
                    cancel_deferred_exec(wls_long_press_token);                                                             \
                }                                                                                                           \
                wls_long_press_keycode = keycode;                                                                           \
                wls_long_press_token   = defer_exec(WLS_KEYCODE_PAIR_TIME, wls_process_long_press, &wls_long_press_keycode); \
            } else if (keycode == wls_long_press_keycode) {                                                                 \
                cancel_deferred_exec(wls_long_press_token);                                                                 \
                wls_long_press_token   = INVALID_DEFERRED_TOKEN;                                                            \
                wls_long_press_keycode = 0x00;                                                                              \
            }                                                                                                               \
        } while (false)

    switch (keycode) {
        case DEB_TOG: {
            WLS_KEYCODE_EXEC(wireless_get_current_devs());
        } break;

        case KC_BT1: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT1);
                if (record->event.pressed) {
                    suspend_wakeup_init();
                    state = false;
                    hs_rgb_blink_set_timer(timer_read32());
                }
            }
            linker_ok = false;
        } break;

        case KC_BT2: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT2);
                if (record->event.pressed) {
                    suspend_wakeup_init();
                    state = false;
                    hs_rgb_blink_set_timer(timer_read32());
                }
            }
            linker_ok = false;
        } break;

        case KC_BT3: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT3);
                if (record->event.pressed) {
                    suspend_wakeup_init();
                    state = false;
                    hs_rgb_blink_set_timer(timer_read32());
                }
            }
            linker_ok = false;
        } break;

        case KC_2G4: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_2g4) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_2G4);
                if (record->event.pressed) {
                    suspend_wakeup_init();
                    state = false;
                    hs_rgb_blink_set_timer(timer_read32());
                }
            }
            linker_ok = false;
        } break;

        case KC_USB: {
            if (record->event.pressed) {
                uint8_t mode = confinfo.devs;
                hs_modeio_detection(true, &mode, confinfo.last_btdevs);
                if ((mode == hs_usb) || (mode == hs_wireless) || (mode == hs_none)) {
                    state     = false;
                    linker_ok = false;
                    hs_rgb_blink_set_timer(timer_read32());
                    if (wireless_get_current_devs() != DEVS_USB) {
                        wireless_devs_change(wireless_get_current_devs(), DEVS_USB, false);
                    } else if (USB_DRIVER.state != USB_ACTIVE) {
                        /* Already in DEVS_USB but host didn't enumerate: force clean reconnect. */
                        usb_transport_reconnect();
                        wireless_devs_change_kb(DEVS_USB, DEVS_USB, false);
                    }
                }
            }
        } break;

        default:
            return true;
    }

    return false;
}
#endif

static void send_swapped_key(uint16_t target_code, keyrecord_t *record) {
    if (record->event.pressed) {
        register_code(target_code);
    } else {
        unregister_code(target_code);
    }
}

static bool hs_process_f_layer(uint16_t keycode, keyrecord_t *record) {
    if (!confinfo.f_layer_swap) {
        return true;
    }

    switch (keycode) {
        case KC_1:    send_swapped_key(KC_F1,   record); return false;
        case KC_2:    send_swapped_key(KC_F2,   record); return false;
        case KC_3:    send_swapped_key(KC_F3,   record); return false;
        case KC_4:    send_swapped_key(KC_F4,   record); return false;
        case KC_5:    send_swapped_key(KC_F5,   record); return false;
        case KC_6:    send_swapped_key(KC_F6,   record); return false;
        case KC_7:    send_swapped_key(KC_F7,   record); return false;
        case KC_8:    send_swapped_key(KC_F8,   record); return false;
        case KC_9:    send_swapped_key(KC_F9,   record); return false;
        case KC_0:    send_swapped_key(KC_F10,  record); return false;
        case KC_MINS: send_swapped_key(KC_F11,  record); return false;
        case KC_EQL:  send_swapped_key(KC_F12,  record); return false;

        case KC_F1:   send_swapped_key(KC_1,    record); return false;
        case KC_F2:   send_swapped_key(KC_2,    record); return false;
        case KC_F3:   send_swapped_key(KC_3,    record); return false;
        case KC_F4:   send_swapped_key(KC_4,    record); return false;
        case KC_F5:   send_swapped_key(KC_5,    record); return false;
        case KC_F6:   send_swapped_key(KC_6,    record); return false;
        case KC_F7:   send_swapped_key(KC_7,    record); return false;
        case KC_F8:   send_swapped_key(KC_8,    record); return false;
        case KC_F9:   send_swapped_key(KC_9,    record); return false;
        case KC_F10:  send_swapped_key(KC_0,    record); return false;
        case KC_F11:  send_swapped_key(KC_MINS, record); return false;
        case KC_F12:  send_swapped_key(KC_EQL,  record); return false;
    }
    return true;
}

bool pre_process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (travel_lock || travel_lock_wait_release || lower_sleep) {
        return false;
    }
    /* Abort normal auto-sleep cleanly if a key is pressed during the presleep/stop window. */
    lpwr_state_t st = lpwr_get_state();
    if (st == LPWR_PRESLEEP) {
        lpwr_set_state(LPWR_NORMAL);
        lpwr_set_timeout_manual(false);
    } else if (st == LPWR_STOP) {
        lpwr_update_timestamp();
        lpwr_set_state(LPWR_WAKEUP);
    }
    return pre_process_record_user(keycode, record);
}

bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (*md_getp_state() == MD_STATE_CONNECTED) {
        hs_rgb_blink_set_timer(timer_read32());
    }

    if (!process_record_user(keycode, record)) {
        return false;
    }

#ifdef WIRELESS_ENABLE
    if (!process_record_wls(keycode, record)) {
        return false;
    }
#endif

    if (test_white_light_flag && record->event.pressed && keycode != KC_SPC) {
        test_white_light_flag = false;
        rgb_matrix_set_color_all(0x00, 0x00, 0x00);
    }

    if (confinfo.devs != DEVS_USB && *md_getp_state() == MD_STATE_DISCONNECTED) {
        if (IS_BASIC_KEYCODE(keycode) || IS_MODIFIER_KEYCODE(keycode)) {
            return false;
        }
    }

    if (!hs_process_f_layer(keycode, record)) {
        return false;
    }

    switch (keycode) {
        case RGB_TOG: {
            if (record->event.pressed) {
                if (rgb_matrix_get_flags() == LED_FLAG_NONE) {
                    rgb_matrix_enable();
                    rgb_matrix_set_flags(LED_FLAG_ALL);
                } else {
                    rgb_matrix_set_flags(LED_FLAG_NONE);
                }
            }
            return false;
        } break;

        case RL_TOG: {
            if (record->event.pressed) {
                lightbar_toggle();
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case RL_MOD: {
            if (record->event.pressed) {
                lightbar_step_mode();
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case RL_HUI: {
            if (record->event.pressed) {
                lightbar_step_hue();
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case RL_VAI: {
            if (record->event.pressed) {
                lightbar_increase_val();
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case RL_VAD: {
            if (record->event.pressed) {
                lightbar_decrease_val();
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case KC_FTOG: {
            if (record->event.pressed) {
                clear_keys();
                confinfo.f_layer_swap = !confinfo.f_layer_swap;
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case LED_TOG: {
            if (record->event.pressed) {
                confinfo.indicator_en = !confinfo.indicator_en;
                eeconfig_confinfo_update();
            }
            return false;
        } break;

        case NK_TOGG: {
            if (record->event.pressed) {
                rgb_matrix_blink_set_color(RGB_MATRIX_BLINK_INDEX_ALL, WIITE_B, 0x00, 0x00);
                rgb_matrix_blink_set_times(RGB_MATRIX_BLINK_INDEX_ALL, 1);
                rgb_matrix_blink_set(RGB_MATRIX_BLINK_INDEX_ALL);
            }
        } break;

        case BT_TEST: {
            if (record->event.pressed) {
                md_send_devctrl(MD_SND_CMD_DEVCTRL_FORCED_PAIRING_BT);
            }
            return false;
        } break;

        case TRV_LCK: {
            if (record->event.pressed) {
                if (travel_lock_wake_time && timer_elapsed32(travel_lock_wake_time) < 1500) {
                    return false;
                }
                if (!travel_lock_pending) {
                    travel_lock_pending       = true;
                    travel_lock_pending_timer = timer_read32();
                    rgb_matrix_blink_set_color(HS_RGB_BLINK_INDEX_TRAVEL, 0xFF, 0x00, 0x00);
                    rgb_matrix_blink_set_remain_time(HS_RGB_BLINK_INDEX_TRAVEL, 0);
                    rgb_matrix_blink_set_interval_times(HS_RGB_BLINK_INDEX_TRAVEL, 120, 2);
                    rgb_matrix_blink_set(HS_RGB_BLINK_INDEX_TRAVEL);
                }
            }
            return false;
        } break;

        case KC_TEST: {
            if (record->event.pressed) {
                test_white_light_flag = true;
            }
            return false;
        } break;

        case KC_SPC: {
            if (test_white_light_flag) {
                if (record->event.pressed) {
                    if ((++test_color_cnt) > 3) {
                        test_color_cnt = 0;
                    }
                }
                return false;
            }
            return true;
        } break;

        case RGB_SPI: {
            if (record->event.pressed) {
                if (rgb_matrix_get_speed() >= (UINT8_MAX - RGB_MATRIX_SPD_STEP)) {
                    rgb_matrix_blink_set_remain_time(HS_RGB_BLINK_INDEX_SPD, 0);
                    rgb_matrix_blink_set_interval_times(HS_RGB_BLINK_INDEX_SPI, 250, 3);
                    rgb_matrix_blink_set(HS_RGB_BLINK_INDEX_SPI);
                }
            }
        } break;

        case RGB_SPD: {
            if (record->event.pressed) {
                if (rgb_matrix_get_speed() <= RGB_MATRIX_SPD_STEP) {
                    rgb_matrix_blink_set_remain_time(HS_RGB_BLINK_INDEX_SPI, 0);
                    rgb_matrix_blink_set_interval_times(HS_RGB_BLINK_INDEX_SPD, 250, 3);
                    rgb_matrix_blink_set(HS_RGB_BLINK_INDEX_SPD);
                }
            }
        } break;

        case RGB_VAI: {
            if (record->event.pressed) {
                if (rgb_matrix_get_val() >= (RGB_MATRIX_MAXIMUM_BRIGHTNESS - RGB_MATRIX_VAL_STEP)) {
                    rgb_matrix_blink_set_remain_time(HS_RGB_BLINK_INDEX_VAD, 0);
                    rgb_matrix_blink_set_interval_times(HS_RGB_BLINK_INDEX_VAI, 250, 3);
                    rgb_matrix_blink_set(HS_RGB_BLINK_INDEX_VAI);
                }
            }
        } break;

        case RGB_VAD: {
            if (record->event.pressed) {
                if (rgb_matrix_get_val() <= RGB_MATRIX_VAL_STEP) {
                    rgb_matrix_blink_set_remain_time(HS_RGB_BLINK_INDEX_VAI, 0);
                    rgb_matrix_blink_set_interval_times(HS_RGB_BLINK_INDEX_VAD, 250, 3);
                    rgb_matrix_blink_set(HS_RGB_BLINK_INDEX_VAD);
                }
            }
        } break;

        case HS_BATQ: {
            bat_query_flag = record->event.pressed;
            return false;
        } break;

        case EE_CLR: {
            if (record->event.pressed) {
                ee_clr_timer = timer_read32();
            } else {
                ee_clr_timer = 0;
            }
            return false;
        } break;

        default:
            break;
    }

    return true;
}

#ifdef RGB_MATRIX_ENABLE
#    ifdef WIRELESS_ENABLE

bool     wls_rgb_indicator_reset    = false;
uint32_t wls_rgb_indicator_timer    = 0x00;
uint32_t wls_rgb_indicator_interval = 0;
uint32_t wls_rgb_indicator_times    = 0;
uint32_t wls_rgb_indicator_index    = 0;
RGB      wls_rgb_indicator_rgb      = {0};

static void rgb_matrix_wls_indicator_set(uint8_t index, uint8_t r, uint8_t g, uint8_t b, uint32_t interval, uint8_t times) {
    wls_rgb_indicator_timer    = timer_read32();
    wls_rgb_indicator_index    = index;
    wls_rgb_indicator_interval = interval;
    wls_rgb_indicator_times    = times * 2;
    wls_rgb_indicator_rgb.r    = r;
    wls_rgb_indicator_rgb.g    = g;
    wls_rgb_indicator_rgb.b    = b;
}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    wls_rgb_indicator_reset = reset;

    if (confinfo.devs != wireless_get_current_devs()) {
        confinfo.devs = wireless_get_current_devs();
        if (confinfo.devs >= DEVS_BT1 && confinfo.devs <= DEVS_BT3) {
            confinfo.last_btdevs = confinfo.devs;
        }
        /* Defer SPI flash write so switching to USB never stalls enumeration. */
        eeconfig_confinfo_mark_dirty();
    }

    switch (new_devs) {
        case DEVS_BT1:
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT1, HS_LBACK_COLOR_BT1, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT1, HS_PAIR_COLOR_BT1, 500, 1);
            }
            break;
        case DEVS_BT2:
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT2, HS_LBACK_COLOR_BT2, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT2, HS_PAIR_COLOR_BT2, 500, 1);
            }
            break;
        case DEVS_BT3:
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT3, HS_LBACK_COLOR_BT3, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT3, HS_PAIR_COLOR_BT3, 500, 1);
            }
            break;
        case DEVS_2G4:
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_2G4, HS_LBACK_COLOR_2G4, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_2G4, HS_PAIR_COLOR_2G4, 500, 1);
            }
            break;
        case DEVS_USB:
            if (USB_DRIVER.state == USB_ACTIVE) {
                wls_rgb_indicator_timer = 0;
            } else if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_USB, HS_LBACK_COLOR_USB, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_USB, HS_PAIR_COLOR_USB, 500, 1);
            }
            break;
        default:
            break;
    }
}

bool rgb_matrix_wls_indicator_cb(void) {
    if (wireless_get_current_devs() == DEVS_USB) {
        if (USB_DRIVER.state != USB_ACTIVE) {
            wireless_devs_change_kb(DEVS_USB, DEVS_USB, wls_rgb_indicator_reset);
            return true;
        }
        led_wakeup();
        return false;
    }

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change_kb(wireless_get_current_devs(), wireless_get_current_devs(), wls_rgb_indicator_reset);
        return true;
    }

    led_wakeup();
    return false;
}

void rgb_matrix_wls_indicator(void) {
    if (!wls_rgb_indicator_timer) {
        return;
    }

    /* Stop flashing T key immediately once USB enumerates. */
    if (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE) {
        wls_rgb_indicator_timer = 0x00;
        led_wakeup();
        return;
    }

    if (timer_elapsed32(wls_rgb_indicator_timer) >= wls_rgb_indicator_interval) {
        wls_rgb_indicator_timer = timer_read32();

        if (wls_rgb_indicator_times) {
            wls_rgb_indicator_times--;
        }

        if (wls_rgb_indicator_times == 0) {
            wls_rgb_indicator_timer = 0x00;
            if (!rgb_matrix_wls_indicator_cb()) {
                return;
            }
        }
    }

    if (wls_rgb_indicator_times % 2) {
        rgb_matrix_set_color(wls_rgb_indicator_index, wls_rgb_indicator_rgb.r, wls_rgb_indicator_rgb.g, wls_rgb_indicator_rgb.b);
    } else {
        rgb_matrix_set_color(wls_rgb_indicator_index, 0x00, 0x00, 0x00);
    }
}

#    endif
#endif

bool hs_reset_settings_user(void) {
    rgb_matrix_blink_set_color(RGB_MATRIX_BLINK_INDEX_ALL, WIITE_B, WIITE_B, WIITE_B);
    rgb_matrix_blink_set_interval_times(RGB_MATRIX_BLINK_INDEX_ALL, 250, 3);
    rgb_matrix_blink_set(RGB_MATRIX_BLINK_INDEX_ALL);
    return true;
}

static void wb32_usb_ep0_kick(void) {
    /* Work around a WB32 ChibiOS USB LLD race in hal_usb_lld.c (usb_serve_ep0_handler):
     * if the next SETUP packet arrives while ep0state is still USB_EP0_IN_TX, the ISR
     * clears INTRIN, completes the IN stage (returning ep0state to USB_EP0_STP_WAITING),
     * and returns without servicing OUTPKTRDY — stranding the SETUP packet until the
     * host hits its 5s control-transfer timeout (5-15s USB enumeration stalls). */
    if (USBD1.state != USB_READY && USBD1.state != USB_SELECTED && USBD1.state != USB_ACTIVE) {
        return;
    }

    chSysDisable();
    if ((USBD1.state == USB_READY || USBD1.state == USB_SELECTED || USBD1.state == USB_ACTIVE) &&
        USBD1.ep0state == USB_EP0_STP_WAITING) {
        uint8_t saved_index = WB32_USB->INDEX;
        WB32_USB->INDEX     = 0;
        if (WB32_USB->CSR0 & USB_CSR0_OUTPKTRDY) {
            _usb_isr_invoke_setup_cb(&USBD1, 0);
        }
        WB32_USB->INDEX = saved_index;
    }
    chSysEnable();
}

static bool led_rail_needed(void) {
    if (start_paoma_flag || test_white_light_flag || bat_query_flag) {
        return true;
    }

    if (rgb_matrix_is_enabled() && rgb_matrix_get_flags() != LED_FLAG_NONE && rgb_matrix_get_val() > 0) {
        return true;
    }

    uint8_t lb_mode = lightbar_get_mode();
    if (lightbar_is_enabled() && lb_mode != LB_MODE_OFF && lightbar_get_val() > 0) {
        if (lb_mode != LB_MODE_SYNC || rgb_matrix_get_flags() != LED_FLAG_NONE) {
            return true;
        }
    }

    if ((USB_DRIVER.state == USB_ACTIVE || *md_getp_state() == MD_STATE_CONNECTED) &&
        host_keyboard_led_state().caps_lock) {
        return true;
    }

    if (keymap_config.no_gui) {
        return true;
    }

    if (confinfo.indicator_en && (charging_state || (*md_getp_bat() <= BATTERY_CAPACITY_LOW))) {
        return true;
    }

#ifdef WIRELESS_ENABLE
    if (wls_rgb_indicator_timer != 0) {
        return true;
    }
#endif

    for (uint8_t i = 0; i < RGB_MATRIX_BLINK_COUNT; i++) {
        if (blink_rgbs[i].index != RGB_MATRIX_BLINK_INDEX_BAT && blink_rgbs[i].remain_time != 0) {
            return true;
        }
    }

    return false;
}

void led_rail_set_power(bool on) {
    if (on) {
        if (!led_rail_powered) {
#ifdef HS_LED_BOOSTING_PIN
            gpio_write_pin_high(HS_LED_BOOSTING_PIN);
#endif
#ifdef LED_POWER_EN_PIN
            gpio_write_pin_high(LED_POWER_EN_PIN);
#endif
            lightbar_mux_init();
            led_rail_powered     = true;
            led_rail_reflash_tmr = timer_read32() | 1U;
        }
        led_rail_idle_timer = 0;
    } else {
        if (led_rail_powered) {
#ifdef LED_POWER_EN_PIN
            gpio_write_pin_low(LED_POWER_EN_PIN);
#endif
#ifdef HS_LED_BOOSTING_PIN
            gpio_write_pin_low(HS_LED_BOOSTING_PIN);
#endif
            led_rail_powered = false;
        }
        led_rail_reflash_tmr = 0;
    }
}

static void led_rail_power_task(void) {
    if (travel_lock || lower_sleep || lpwr_get_state() != LPWR_NORMAL) {
        return;
    }

    if (led_rail_needed()) {
        led_rail_set_power(true);
    } else if (led_rail_powered) {
        if (!led_rail_idle_timer) {
            led_rail_idle_timer = timer_read32() | 1U;
        } else if (timer_elapsed32(led_rail_idle_timer) >= LED_RAIL_IDLE_OFF_MS) {
            led_rail_set_power(false);
            led_rail_idle_timer = 0;
        }
    }

    if (led_rail_reflash_tmr && led_rail_powered && timer_elapsed32(led_rail_reflash_tmr) >= LED_RAIL_REFLASH_MS) {
        if (WS2812_SPI_DRIVER.state == SPI_READY) {
            extern rgb_led_t rgb_matrix_ws2812_array[RGB_MATRIX_LED_COUNT];
            ws2812_setleds(rgb_matrix_ws2812_array, RGB_MATRIX_LED_COUNT);
            led_rail_reflash_tmr = 0;
        }
    }
}

void housekeeping_task_user(void) {
    uint8_t         hs_now_mode;
    static uint8_t  last_charge_mode = 0xFF;
    static uint32_t bat_poll_timer   = 0;

    wb32_usb_ep0_kick();

    charging_state = readPin(HS_BAT_CABLE_PIN);
    bat_full_flag  = readPin(BAT_FULL_PIN);

    if (charging_state && bat_full_flag) {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING_DONE;
    } else if (charging_state) {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING;
    } else {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING_STOP;
    }

    /* Send charging state only on transitions; poll battery every 5s in USB mode
     * (wireless_task already polls every 3s in wireless mode). Skip while sleeping/locked. */
    if (!travel_lock && !lower_sleep) {
        if (hs_now_mode != last_charge_mode) {
            last_charge_mode = hs_now_mode;
            md_send_devctrl(hs_now_mode);
        }

        if (!bat_poll_timer || timer_elapsed32(bat_poll_timer) > 5000) {
            bat_poll_timer = timer_read32();
            if (wireless_get_current_devs() == DEVS_USB) {
                md_inquire_bat();
            }
        }
    }

    /* Release Travel Lock input suppression once the wake combo is released post-wake. */
    if (travel_lock_wait_release && lpwr_get_state() == LPWR_NORMAL) {
        bool combo_held = matrix_is_on(TRAVEL_LOCK_WAKE_ROW, TRAVEL_LOCK_WAKE_COL) ||
                          matrix_is_on(TRAVEL_LOCK_CAPS_ROW, TRAVEL_LOCK_CAPS_COL) ||
                          matrix_is_on(TRAVEL_LOCK_RSHIFT_ROW, TRAVEL_LOCK_RSHIFT_COL);
        if (!combo_held || (travel_lock_wake_time && timer_elapsed32(travel_lock_wake_time) >= 1500)) {
            travel_lock_wait_release = false;
            clear_keyboard();
            layer_clear();
        }
    }

    /* Expire post-wake Travel Lock cooldown cleanly. */
    if (travel_lock_wake_time && timer_elapsed32(travel_lock_wake_time) >= 1500) {
        travel_lock_wake_time = 0;
    }

    /* Enter Travel Lock once the confirmation blink completes and wake-combo keys are released. */
    if (travel_lock_pending && timer_elapsed32(travel_lock_pending_timer) >= 500) {
        bool combo_held = matrix_is_on(TRAVEL_LOCK_WAKE_ROW, TRAVEL_LOCK_WAKE_COL) ||
                          matrix_is_on(TRAVEL_LOCK_CAPS_ROW, TRAVEL_LOCK_CAPS_COL) ||
                          matrix_is_on(TRAVEL_LOCK_RSHIFT_ROW, TRAVEL_LOCK_RSHIFT_COL);
        if (!combo_held) {
            travel_lock_pending = false;
            clear_keyboard();
            layer_clear();
            if (confinfo_dirty) {
                eeconfig_confinfo_update();
            }
            if (USB_DRIVER.state != USB_STOP) {
                usb_power_disconnect();
                usbDisconnectBus(&USBD1);
                usbStop(&USBD1);
            }
            /* Queue wireless module sleep now so md_main_task() transmits it
             * during the presleep/stop delay window before entering STOP mode. */
            *md_getp_state() = MD_STATE_DISCONNECTED;
            md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
            travel_lock = true;
            lpwr_set_timeout_manual(true);
        }
    }

    /* Deferred EEPROM save for VIA slider/color adjustments. */
    if (confinfo_dirty && timer_elapsed32(confinfo_dirty_timer) >= CONFINFO_SAVE_DEBOUNCE_MS) {
        eeconfig_confinfo_update();
    }

    /* Dynamically gate LED 5V boost & power rail when all zones and indicators are off. */
    led_rail_power_task();

    static bool bat_once_flag = false;
    if (!bat_once_flag) {
        md_send_devctrl_bat(0x81);
        bat_once_flag = true;
    }
}

static void bat_query_render(void) {
    if (!bat_query_flag) {
        return;
    }

    static const uint8_t bat_led_map[10] = RGB_MATRIX_BAT_INDEX_MAP;
    uint8_t              bat             = *md_getp_bat();

    rgb_matrix_set_color_all(0x00, 0x00, 0x00);

    uint8_t lit = (bat + 9) / 10;
    if (lit < 1) {
        lit = 1;
    } else if (lit > 10) {
        lit = 10;
    }

    for (uint8_t i = 0; i < lit; i++) {
        if (bat >= 30) {
            rgb_matrix_set_color(bat_led_map[i], 0x00, RGB_MATRIX_BAT_VAL, 0x00);
        } else {
            rgb_matrix_set_color(bat_led_map[i], RGB_MATRIX_BAT_VAL, 0x00, 0x00);
        }
    }
}

#define WINDOW_SIZE 5
#define DELAY_TIME  50

static const uint8_t hs_rgb_buff_index[] = {
    56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70,
    5,  4,  3,  2,  1,  0,  55, 54, 53, 52, 51, 50, 49, 48, 47,
    6,  34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44,     45, 46,
    33,     32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20,
    7,  8,  9,          12,                 15, 16, 17, 18, 19
};

static void lightUpRainbowWindow(int startIndex) {
    for (int i = 0; i < WINDOW_SIZE; i++) {
        int     led_index = hs_rgb_buff_index[startIndex + i];
        uint8_t hue       = (uint8_t)((startIndex + i) * 10);
        RGB     rgb       = hsv_to_rgb((HSV){.h = hue, .s = 255, .v = 255});
        rgb_matrix_set_color(led_index, rgb.r, rgb.g, rgb.b);
    }
}

bool rgb_matrix_indicators_kb(void) {
    if (!rgb_matrix_indicators_user()) {
        return false;
    }

    if (!start_paoma_flag && !bat_query_flag) {
        /* Render all 80 Front Light Bar LEDs once per frame after the backlight
         * effect finishes all render chunks, so effects that write arbitrary LEDs
         * outside [led_min, led_max) (Jellybean Raindrops, Raindrops, Pixel Rain)
         * can never bleed onto the bar before flush. */
        lightbar_render();
    }

    return true;
}

bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
    if (start_paoma_flag) {
        static uint8_t led_start = 0;
        if (led_start < (ARRAY_SIZE(hs_rgb_buff_index) - WINDOW_SIZE)) {
            rgb_matrix_set_color_all(0x00, 0x00, 0x00);
            static uint32_t time_delay = 0;
            if (timer_elapsed32(time_delay) > DELAY_TIME) {
                time_delay = timer_read32();
                led_start++;
            }
            lightUpRainbowWindow(led_start);
        } else {
            start_paoma_flag = false;
        }
        return true;
    }

    /* When key backlight is off (LED_FLAG_NONE), clear key LEDs before drawing indicators
     * so no stale indicator pixels remain after an indicator turns off. */
    if (rgb_matrix_get_flags() == LED_FLAG_NONE) {
        uint8_t key_end = (led_max < LIGHTBAR_LED_START) ? led_max : LIGHTBAR_LED_START;
        for (uint8_t i = led_min; i < key_end; i++) {
            rgb_matrix_set_color(i, 0x00, 0x00, 0x00);
        }
    }

    if (ee_clr_timer && timer_elapsed32(ee_clr_timer) > 3000) {
        hs_reset_settings();
        ee_clr_timer = 0;
    }

    if (!bat_query_flag) {
        /* Caps Lock indicator */
        if (USB_DRIVER.state == USB_ACTIVE || *md_getp_state() == MD_STATE_CONNECTED) {
            if (host_keyboard_led_state().caps_lock) {
                RGB_MATRIX_INDICATOR_SET_COLOR(HS_RGB_INDEX_CAPS, 0xFF, 0xFF, 0xFF);
            }
        }

        /* Win Lock indicator */
        if (keymap_config.no_gui) {
            RGB_MATRIX_INDICATOR_SET_COLOR(HS_RGB_INDEX_WIN_LOCK, 0xFF, 0xFF, 0xFF);
        }

        /* Charging / Low-battery indicator (Left Ctrl) */
        if (confinfo.indicator_en && !test_white_light_flag) {
            if (charging_state && bat_full_flag) {
                RGB_MATRIX_INDICATOR_SET_COLOR(HS_MATRIX_BLINK_INDEX_BAT, 0x00, 0xFF, 0x00);
            } else if (charging_state) {
                RGB_MATRIX_INDICATOR_SET_COLOR(HS_MATRIX_BLINK_INDEX_BAT, 0xFF, 0x00, 0x00);
            } else if (*md_getp_bat() <= BATTERY_CAPACITY_LOW) {
                if (bat_low_blink_on) {
                    RGB_MATRIX_INDICATOR_SET_COLOR(HS_MATRIX_BLINK_INDEX_BAT, 0xFF, 0x00, 0x00);
                } else {
                    RGB_MATRIX_INDICATOR_SET_COLOR(HS_MATRIX_BLINK_INDEX_BAT, 0x00, 0x00, 0x00);
                }
            }
        }
    }

#ifdef WIRELESS_ENABLE
    hs_rgb_blink_hook_user();
    if (wireless_get_current_devs() != DEVS_USB) {
        if (!linker_blink) {
            rgb_matrix_wls_indicator();
        }
    } else {
        rgb_matrix_wls_indicator();
    }
#endif

    rgb_matrix_blink_task(led_min, led_max);
    hs_color_test();
    bat_query_render();

    return true;
}

void hs_reset_settings(void) {
    eeconfig_init();
    eeconfig_update_rgb_matrix_default();
    eeconfig_confinfo_default();
    keymap_config.raw = eeconfig_read_keymap();

    if (!hs_reset_settings_user()) {
        return;
    }

    keyboard_post_init_kb();
}

void lpwr_wakeup_hook(void) {
    hs_mode_scan(false, confinfo.devs, confinfo.last_btdevs);

    led_rail_idle_timer = 0;
    if (led_rail_needed()) {
        led_rail_set_power(true);
    } else {
        lightbar_mux_init();
    }
}

void hs_color_test(void) {
    if (!test_white_light_flag) {
        return;
    }

    RGB rgb_test_open = {0};
    switch (test_color_cnt) {
        case 0:
            rgb_test_open = hsv_to_rgb((HSV){.h = 0, .s = 255, .v = RGB_MATRIX_VAL_STEP * 5});
            break;
        case 1:
            rgb_test_open = hsv_to_rgb((HSV){.h = 85, .s = 255, .v = RGB_MATRIX_VAL_STEP * 5});
            break;
        case 2:
            rgb_test_open = hsv_to_rgb((HSV){.h = 170, .s = 255, .v = RGB_MATRIX_VAL_STEP * 5});
            break;
        case 3:
            rgb_test_open = hsv_to_rgb((HSV){.h = 0, .s = 0, .v = RGB_MATRIX_VAL_STEP * 5});
            break;
        default:
            break;
    }
    rgb_matrix_set_color_all(rgb_test_open.r, rgb_test_open.g, rgb_test_open.b);
}

void hs_rgb_blink_hook_user(void) {
    if (wireless_get_current_devs() == DEVS_USB) {
        return;
    }

    if (*md_getp_state() == MD_STATE_CONNECTED) {
        linker_ok   = true;
        linker_time = timer_read32();
    } else {
        if (linker_ok) {
            linker_blink = true;
            if (timer_elapsed32(linker_time) > 2000) {
                linker_ok = false;
            }
        } else {
            linker_blink = false;
        }
    }
}
