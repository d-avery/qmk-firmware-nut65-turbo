// Copyright 2024 sdk66 (@sdk66)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include QMK_KEYBOARD_H
#include "quantum.h"
#include <stdbool.h>
#include "wireless.h"
#include "raw_hid.h"
#include "via.h"

#ifdef MM_BT_DEF_PIN
#    define HS_BT_DEF_PIN MM_BT_DEF_PIN
#endif

#ifdef MM_2G4_DEF_PIN
#    define HS_2G4_DEF_PIN MM_2G4_DEF_PIN
#endif

#define HS_BT_PIN_STATE         0, 1
#define HS_2G4_PIN_STATE        1, 0
#define HS_USB_PIN_STATE        1, 1

#define HS_GET_MODE_PIN_(pin_bt, pin_2g4) ((((#pin_bt)[0] == 'x') || ((readPin(HS_BT_DEF_PIN) + 0x30) == ((#pin_bt)[0]))) && (((#pin_2g4)[0] == 'x') || ((readPin(HS_2G4_DEF_PIN) + 0x30) == ((#pin_2g4)[0]))))
#define HS_GET_MODE_PIN(state)            HS_GET_MODE_PIN_(state)
#define HS_MODEIO_DETECTION_TIME          50
#define HS_LBACK_TIMEOUT                  (30 * 1000)
#define HS_PAIR_TIMEOUT                   (30 * 1000) // BT
#define HS_PAIR_TIMEOUT1                  (30 * 1000) // 2.4G
#define HS_SLEEP_TIMEOUT                  (5 * 60000)

enum modeio_mode {
    hs_none = 0,
    hs_usb,
    hs_bt,
    hs_2g4,
    hs_wireless,
};

enum mm_sleep_timeout {
    hs_sleep_timeout_none = 0,
    hs_sleep_timeout_1min,
    hs_sleep_timeout_3min,
    hs_sleep_timeout_5min,
    hs_sleep_timeout_10min,
    hs_sleep_timeout_20min,
    hs_sleep_timeout_30min,
    hs_sleep_timeout_vendor, // Default 5min
};

enum via_custom_defined_id {
    id_sleep_timeout         = 0x01,
    id_lightbar_brightness   = 0x02,
    id_lightbar_effect       = 0x03,
    id_lightbar_effect_speed = 0x04,
    id_lightbar_color        = 0x05,
    id_low_latency           = 0x06,
    id_indicator_leds        = 0x07,
    id_battery_status        = 0x08,
};

extern bool     charging_state;
extern bool     bat_full_flag;
extern bool     lower_sleep;
extern bool     travel_lock;
extern bool     travel_lock_wait_release;
extern uint32_t travel_lock_wake_time;
extern uint8_t  hs_get_sleep_timeout(void);
extern void     hs_set_sleep_timeout(uint8_t time);
extern uint32_t hs_sleep_timeout_to_ms(uint8_t setting);
extern bool     hs_get_low_latency(void);
extern void    hs_set_low_latency(bool enable);
extern bool    hs_get_indicator_leds(void);
extern void    hs_set_indicator_leds(bool enable);
extern void    eeconfig_confinfo_update(void);
extern void    eeconfig_confinfo_mark_dirty(void);
extern void    hs_reset_settings(void);
extern void    led_rail_set_power(bool on);

bool hs_rgb_blink_hook(void);
bool hs_mode_scan(bool update, uint8_t mode, uint8_t last_btdev);
bool hs_modeio_detection(bool update, uint8_t *mode, uint8_t last_btdev);
void hs_rgb_blink_set_timer(uint32_t time);
