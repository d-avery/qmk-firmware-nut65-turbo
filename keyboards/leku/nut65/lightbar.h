// Copyright 2024 sdk66 (@sdk66)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LB_MODE_OFF = 0,
    LB_MODE_SOLID,
    LB_MODE_BREATHING,
    LB_MODE_CYCLE_ALL,
    LB_MODE_RAINBOW_LR,
    LB_MODE_RAINBOW_RL,
    LB_MODE_RAINBOW_CENTER,
    LB_MODE_SYNC,
    LB_MODE_COUNT,
} lightbar_mode_t;

typedef struct {
    bool    enable;
    uint8_t mode;
    uint8_t hue;
    uint8_t sat;
    uint8_t val;
    uint8_t speed;
} lightbar_config_t;

void lightbar_mux_init(void);
void lightbar_mux_sleep(void);

void lightbar_init(const lightbar_config_t *cfg);
void lightbar_get_config(lightbar_config_t *cfg);

/* Render LEDs LIGHTBAR_LED_START .. LIGHTBAR_LED_START + LIGHTBAR_LED_COUNT - 1 */
void lightbar_render(uint8_t led_min, uint8_t led_max);

/* Accessors (RAM-only; caller persists via eeconfig_confinfo_update / VIA save) */
bool    lightbar_is_enabled(void);
void    lightbar_set_enable(bool enable);
uint8_t lightbar_get_mode(void);
void    lightbar_set_mode(uint8_t mode);
uint8_t lightbar_get_hue(void);
uint8_t lightbar_get_sat(void);
void    lightbar_set_hs(uint8_t hue, uint8_t sat);
uint8_t lightbar_get_val(void);
void    lightbar_set_val(uint8_t val);
uint8_t lightbar_get_speed(void);
void    lightbar_set_speed(uint8_t speed);

/* On-board keycode helpers */
void lightbar_toggle(void);
void lightbar_step_mode(void);
void lightbar_step_hue(void);
void lightbar_increase_val(void);
void lightbar_decrease_val(void);
