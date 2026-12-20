// Copyright 2024 sdk66 (@sdk66)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "lightbar.h"
#include <lib/lib8tion/lib8tion.h>

#define LIGHTBAR_VAL_STEP 16
#define LIGHTBAR_HUE_STEP 16

_Static_assert(RGB_MATRIX_LED_COUNT == LIGHTBAR_LED_START + LIGHTBAR_LED_COUNT, "RGB_MATRIX_LED_COUNT mismatch with lightbar bounds");

static lightbar_config_t lb_cfg = {
    .enable = true,
    .mode   = LB_MODE_RAINBOW_LR,
    .hue    = 0,
    .sat    = 255,
    .val    = 96,
    .speed  = 128,
};

/* Shadow cache for LB_MODE_SYNC so incremental RGB animations (Raindrops,
 * Pixel Rain, Pixel Flow, Digital Rain, etc.) are never compounded by
 * in-place rescaling across frames. */
static rgb_led_t sync_raw[LIGHTBAR_LED_COUNT];
static rgb_led_t sync_out[LIGHTBAR_LED_COUNT];
static uint8_t   sync_raw_v[LIGHTBAR_LED_COUNT];
static bool      sync_cache_valid = false;
static uint8_t   sync_last_effect = 0xFF;

void lightbar_mux_init(void) {
#ifdef LIGHTBAR_MUSIC_MODE_PIN
    gpio_set_pin_output(LIGHTBAR_MUSIC_MODE_PIN);
    gpio_write_pin_low(LIGHTBAR_MUSIC_MODE_PIN);
#endif
#ifdef LIGHTBAR_MUX_PIN
    gpio_set_pin_output(LIGHTBAR_MUX_PIN);
    gpio_write_pin_low(LIGHTBAR_MUX_PIN);
#endif
}

void lightbar_mux_sleep(void) {
#ifdef LIGHTBAR_MUSIC_MODE_PIN
    gpio_write_pin_low(LIGHTBAR_MUSIC_MODE_PIN);
#endif
#ifdef LIGHTBAR_MUX_PIN
    gpio_write_pin_low(LIGHTBAR_MUX_PIN);
#endif
}

void lightbar_init(const lightbar_config_t *cfg) {
    if (cfg != NULL) {
        lb_cfg = *cfg;
        if (lb_cfg.mode == LB_MODE_OFF || lb_cfg.mode >= LB_MODE_COUNT) {
            lb_cfg.mode = LB_MODE_RAINBOW_LR;
        }
    }
}

void lightbar_get_config(lightbar_config_t *cfg) {
    if (cfg != NULL) {
        *cfg = lb_cfg;
    }
}

bool lightbar_is_enabled(void) {
    return lb_cfg.enable;
}

void lightbar_set_enable(bool enable) {
    lb_cfg.enable = enable;
}

uint8_t lightbar_get_mode(void) {
    return lb_cfg.enable ? lb_cfg.mode : LB_MODE_OFF;
}

void lightbar_set_mode(uint8_t mode) {
    if (mode == LB_MODE_OFF) {
        lb_cfg.enable = false;
    } else if (mode < LB_MODE_COUNT) {
        lb_cfg.enable = true;
        lb_cfg.mode   = mode;
    }
}

uint8_t lightbar_get_hue(void) {
    return lb_cfg.hue;
}

uint8_t lightbar_get_sat(void) {
    return lb_cfg.sat;
}

void lightbar_set_hs(uint8_t hue, uint8_t sat) {
    lb_cfg.hue = hue;
    lb_cfg.sat = sat;
}

uint8_t lightbar_get_val(void) {
    return lb_cfg.val;
}

void lightbar_set_val(uint8_t val) {
    lb_cfg.val = val;
}

uint8_t lightbar_get_speed(void) {
    return lb_cfg.speed;
}

void lightbar_set_speed(uint8_t speed) {
    lb_cfg.speed = speed;
}

void lightbar_toggle(void) {
    lb_cfg.enable = !lb_cfg.enable;
}

void lightbar_step_mode(void) {
    if (!lb_cfg.enable) {
        lb_cfg.enable = true;
        return;
    }
    lb_cfg.mode++;
    if (lb_cfg.mode >= LB_MODE_COUNT) {
        lb_cfg.mode = LB_MODE_SOLID;
    }
}

void lightbar_step_hue(void) {
    lb_cfg.hue += LIGHTBAR_HUE_STEP;
    lb_cfg.sat = 255;
}

void lightbar_increase_val(void) {
    lb_cfg.val = qadd8(lb_cfg.val, LIGHTBAR_VAL_STEP);
}

void lightbar_decrease_val(void) {
    lb_cfg.val = qsub8(lb_cfg.val, LIGHTBAR_VAL_STEP);
}

static uint8_t lightbar_scaled_val(void) {
    if (lb_cfg.val == 0) {
        return 0;
    }
    uint8_t scaled = scale8(lb_cfg.val, LIGHTBAR_MAX_BRIGHTNESS);
    return scaled > 0 ? scaled : 1;
}

/* Keep full brightness on single/dual colors (up to LIGHTBAR_MAX_BRIGHTNESS per channel)
 * while gently capping 3-channel white (R+G+B <= 255, i.e. 85/ch — well below the
 * factory white-test rating of 160/ch). */
static inline void lightbar_set_led_safe(uint8_t idx, uint8_t r, uint8_t g, uint8_t b) {
    uint16_t       sum     = (uint16_t)r + g + b;
    const uint16_t max_sum = 255;
    if (sum > max_sum) {
        r = (uint8_t)((uint32_t)r * max_sum / sum);
        g = (uint8_t)((uint32_t)g * max_sum / sum);
        b = (uint8_t)((uint32_t)b * max_sum / sum);
    }
    rgb_matrix_set_color(idx, r, g, b);
}

void lightbar_render(uint8_t led_min, uint8_t led_max) {
    uint8_t start = (led_min > LIGHTBAR_LED_START) ? led_min : LIGHTBAR_LED_START;
    uint8_t end   = (led_max < RGB_MATRIX_LED_COUNT) ? led_max : RGB_MATRIX_LED_COUNT;
    if (start >= end) {
        return;
    }

    if (!lb_cfg.enable || lb_cfg.mode == LB_MODE_OFF || lb_cfg.val == 0) {
        sync_cache_valid = false;
        for (uint8_t i = start; i < end; i++) {
            rgb_matrix_set_color(i, 0, 0, 0);
        }
        return;
    }

    uint8_t val = lightbar_scaled_val();

    if (lb_cfg.mode == LB_MODE_SYNC) {
        if (rgb_matrix_get_flags() == LED_FLAG_NONE) {
            sync_cache_valid = false;
            for (uint8_t i = start; i < end; i++) {
                rgb_matrix_set_color(i, 0, 0, 0);
            }
            return;
        }
        /* QMK RGB Matrix already rendered the active backlight effect onto
         * LEDs 71..150 (LED_FLAG_UNDERGLOW) scaled by Backlight brightness (bm_v).
         * Cache unscaled pixels so incremental animations aren't repeatedly
         * rescaled on untouched LEDs, then rescale to lightbar brightness (val). */
        extern rgb_led_t rgb_matrix_ws2812_array[RGB_MATRIX_LED_COUNT];
        uint8_t          bm_v   = rgb_matrix_get_val();
        uint8_t          effect = rgb_matrix_get_mode();
        if (effect != sync_last_effect) {
            sync_cache_valid = false;
            sync_last_effect = effect;
        }

        for (uint8_t i = start; i < end; i++) {
            uint8_t   idx = i - LIGHTBAR_LED_START;
            rgb_led_t cur = rgb_matrix_ws2812_array[i];

            if (!sync_cache_valid ||
                cur.r != sync_out[idx].r ||
                cur.g != sync_out[idx].g ||
                cur.b != sync_out[idx].b) {
                sync_raw[idx]   = cur;
                sync_raw_v[idx] = bm_v;
            }

            uint8_t src_v = sync_raw_v[idx];
            if (src_v > 0) {
                uint32_t r = ((uint32_t)sync_raw[idx].r * val + src_v / 2) / src_v;
                uint32_t g = ((uint32_t)sync_raw[idx].g * val + src_v / 2) / src_v;
                uint32_t b = ((uint32_t)sync_raw[idx].b * val + src_v / 2) / src_v;
                lightbar_set_led_safe(i, r > 255 ? 255 : (uint8_t)r, g > 255 ? 255 : (uint8_t)g, b > 255 ? 255 : (uint8_t)b);
            } else {
                RGB rgb = hsv_to_rgb((HSV){.h = rgb_matrix_get_hue(), .s = rgb_matrix_get_sat(), .v = val});
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
            sync_out[idx] = rgb_matrix_ws2812_array[i];
        }

        if (end >= RGB_MATRIX_LED_COUNT) {
            sync_cache_valid = true;
        }
        return;
    }

    sync_cache_valid = false;

    /* Smooth speed-scaled phase counter derived from QMK's g_rgb_timer */
    uint8_t time = scale16by8(g_rgb_timer, qadd8(lb_cfg.speed / 4, 8));

    switch (lb_cfg.mode) {
        case LB_MODE_SOLID: {
            RGB rgb = hsv_to_rgb((HSV){.h = lb_cfg.hue, .s = lb_cfg.sat, .v = val});
            for (uint8_t i = start; i < end; i++) {
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
        } break;

        case LB_MODE_BREATHING: {
            uint8_t breath_val = scale8(sin8(time), val);
            RGB     rgb        = hsv_to_rgb((HSV){.h = lb_cfg.hue, .s = lb_cfg.sat, .v = breath_val});
            for (uint8_t i = start; i < end; i++) {
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
        } break;

        case LB_MODE_CYCLE_ALL: {
            RGB rgb = hsv_to_rgb((HSV){.h = time, .s = lb_cfg.sat, .v = val});
            for (uint8_t i = start; i < end; i++) {
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
        } break;

        case LB_MODE_RAINBOW_LR: {
            for (uint8_t i = start; i < end; i++) {
                uint8_t pos = i - LIGHTBAR_LED_START;
                uint8_t hue = (uint8_t)(time - (uint16_t)pos * 256 / LIGHTBAR_LED_COUNT);
                RGB     rgb = hsv_to_rgb((HSV){.h = hue, .s = lb_cfg.sat, .v = val});
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
        } break;

        case LB_MODE_RAINBOW_RL: {
            for (uint8_t i = start; i < end; i++) {
                uint8_t pos = i - LIGHTBAR_LED_START;
                uint8_t hue = (uint8_t)(time + (uint16_t)pos * 256 / LIGHTBAR_LED_COUNT);
                RGB     rgb = hsv_to_rgb((HSV){.h = hue, .s = lb_cfg.sat, .v = val});
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
        } break;

        case LB_MODE_RAINBOW_CENTER: {
            uint8_t center = LIGHTBAR_LED_COUNT / 2;
            for (uint8_t i = start; i < end; i++) {
                uint8_t pos  = i - LIGHTBAR_LED_START;
                uint8_t dist = (pos > center) ? (pos - center) : (center - pos);
                uint8_t hue  = (uint8_t)(time - (uint16_t)dist * 512 / LIGHTBAR_LED_COUNT);
                RGB     rgb  = hsv_to_rgb((HSV){.h = hue, .s = lb_cfg.sat, .v = val});
                lightbar_set_led_safe(i, rgb.r, rgb.g, rgb.b);
            }
        } break;

        default:
            break;
    }
}
