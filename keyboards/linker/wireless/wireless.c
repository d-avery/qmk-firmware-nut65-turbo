
// Copyright 2024 Su (@isuua)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "wireless.h"

#ifndef WLS_INQUIRY_BAT_TIME
#    define WLS_INQUIRY_BAT_TIME 3000
#endif

static uint8_t wls_devs = DEVS_USB;
bool im_test_rate_flag;

void last_matrix_activity_trigger(void);

uint8_t wireless_keyboard_leds(void);
void wireless_send_keyboard(report_keyboard_t *report);
void wireless_send_nkro(report_nkro_t *report);
void wireless_send_mouse(report_mouse_t *report);
void wireless_send_extra(report_extra_t *report);

host_driver_t wireless_driver = {
    .keyboard_leds = wireless_keyboard_leds,
    .send_keyboard = wireless_send_keyboard,
    .send_nkro     = wireless_send_nkro,
    .send_mouse    = wireless_send_mouse,
    .send_extra    = wireless_send_extra,
};

void wireless_init(void) {

    md_init();
}

uint8_t wireless_keyboard_leds(void) {

    if (*md_getp_state() == MD_STATE_CONNECTED) {
        return *md_getp_indicator();
    }

    return 0;
}

void wireless_send_keyboard(report_keyboard_t *report) {
    if(MD_STATE_PAIRING == *md_getp_state()){
        return;
    }
    uint8_t wls_report_kb[MD_SND_CMD_KB_LEN] = {0};

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    if (report != NULL) {
        memcpy(wls_report_kb, (uint8_t *)report, sizeof(wls_report_kb));
    }
    md_send_kb(wls_report_kb);
}

void wireless_send_nkro(report_nkro_t *report) {
    static report_keyboard_t temp_report_keyboard = {0};
    uint8_t wls_report_nkro[MD_SND_CMD_NKRO_LEN]  = {0};

    if(MD_STATE_PAIRING == *md_getp_state()){
        return;
    }

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    if (report != NULL) {
        temp_report_keyboard.mods = report->mods;

        /* Clear any keys in the 6KRO report that are no longer pressed. */
        for (uint8_t i = 0; i < KEYBOARD_REPORT_KEYS; i++) {
            uint8_t key = temp_report_keyboard.keys[i];
            if (key != 0x00) {
                uint8_t byte_idx = key >> 3;
                uint8_t bit_mask = (uint8_t)(1U << (key & 0x07));
                if (byte_idx >= NKRO_REPORT_BITS || !(report->bits[byte_idx] & bit_mask)) {
                    temp_report_keyboard.keys[i] = 0x00;
                }
            }
        }

        /*
         * Use NKRO for sending when more than 6 keys are pressed
         * to solve the issue of the lack of a protocol flag in wireless mode.
         */
        for (uint8_t byte_idx = 0; byte_idx < NKRO_REPORT_BITS; byte_idx++) {
            uint8_t bits = report->bits[byte_idx];
            while (bits) {
                uint8_t bit     = (uint8_t)__builtin_ctz(bits);
                uint8_t usageid = (uint8_t)((byte_idx << 3) | bit);
                bits &= (uint8_t)(bits - 1);

                /* Skip if already tracked in the 6KRO report */
                uint8_t idx;
                for (idx = 0; idx < KEYBOARD_REPORT_KEYS; idx++) {
                    if (temp_report_keyboard.keys[idx] == usageid) {
                        break;
                    }
                }
                /* Otherwise place into the first free 6KRO slot */
                if (idx == KEYBOARD_REPORT_KEYS) {
                    for (idx = 0; idx < KEYBOARD_REPORT_KEYS; idx++) {
                        if (temp_report_keyboard.keys[idx] == 0x00) {
                            temp_report_keyboard.keys[idx] = usageid;
                            break;
                        }
                    }
                }
                /* 7th+ simultaneous key overflows to the wireless NKRO bitmap */
                if (idx == KEYBOARD_REPORT_KEYS && (usageid < (MD_SND_CMD_NKRO_LEN * 8))) {
                    wls_report_nkro[usageid >> 3] |= (uint8_t)(1U << (usageid & 0x07));
                }
            }
        }
    } else {
        memset(&temp_report_keyboard, 0, sizeof(temp_report_keyboard));
    }

    // wireless_driver.send_keyboard(&temp_report_keyboard);
    uint32_t wait_start = sync_timer_read32();
    while (smsg_is_busy() && sync_timer_elapsed32(wait_start) < 50) {
        wireless_task();
    }
    host_keyboard_send(&temp_report_keyboard);
    md_send_nkro(wls_report_nkro);
}

void wireless_send_mouse(report_mouse_t *report) {
    
    if(MD_STATE_PAIRING == *md_getp_state()){
        return;
    }

    typedef struct {
        uint8_t buttons;
        int8_t x;
        int8_t y;
        int8_t z;
        int8_t h;
    } __attribute__((packed)) wls_report_mouse_t;

    wls_report_mouse_t wls_report_mouse = {0};

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    if (report != NULL) {
        wls_report_mouse.buttons = report->buttons;
        wls_report_mouse.x       = report->x;
        wls_report_mouse.y       = report->y;
        wls_report_mouse.z       = report->h;
        wls_report_mouse.h       = report->v;
    }

    md_send_mouse((uint8_t *)&wls_report_mouse);
}

void wireless_send_extra(report_extra_t *report) {
    if(MD_STATE_PAIRING == *md_getp_state()){
        return;
    }

    uint16_t usage = 0;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    if (report != NULL) {
        usage = report->usage;

        switch (usage) {
            case 0x81:
            case 0x82:
            case 0x83: { // system usage
                usage = 0x01 << (usage - 0x81);
                md_send_system((uint8_t *)&usage);
            } break;
            default: {
                md_send_consumer((uint8_t *)&usage);
            } break;
        }
    }
}

void wireless_devs_change_user(uint8_t old_devs, uint8_t new_devs, bool reset) __attribute__((weak));
void wireless_devs_change_user(uint8_t old_devs, uint8_t new_devs, bool reset) {}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) __attribute__((weak));
void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {}

void wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset) {
    bool changed = (old_devs == DEVS_USB) ? (new_devs != DEVS_USB) : (new_devs == DEVS_USB);

    if (changed) {
        set_transport((new_devs != DEVS_USB) ? TRANSPORT_WLS : TRANSPORT_USB);
    }

    if ((wls_devs != new_devs) || reset) {
        *md_getp_state()     = MD_STATE_DISCONNECTED;
        *md_getp_indicator() = 0;
    }

    wls_devs = new_devs;
    last_matrix_activity_trigger();

    md_devs_change(new_devs, reset);
    wireless_devs_change_kb(old_devs, new_devs, reset);
    wireless_devs_change_user(old_devs, new_devs, reset);
}

uint8_t wireless_get_current_devs(void) {
    return wls_devs;
}

void usb_mode_test_report_task(void) {
    extern void host_mouse_send(report_mouse_t * report);

    static uint8_t flip                = 0;
    static report_mouse_t mouse_format = {0};

    switch (flip) {
        case 0: { 
            mouse_format.x = 10;
            mouse_format.y = 0;
            host_mouse_send(&mouse_format);
            flip = 1;
        } break;
        case 1: { 
            mouse_format.x = 0;
            mouse_format.y = -10;
            host_mouse_send(&mouse_format);
            flip = 2;
        } break;
        case 2: { 
            mouse_format.x = -10;
            mouse_format.y = 0;
            host_mouse_send(&mouse_format);
            flip = 3;
        } break;
        case 3: { 
            mouse_format.x = 0;
            mouse_format.y = 10;
            host_mouse_send(&mouse_format);
            flip = 0;
        } break;
        default: {
            flip = 0;
        } break;
    }
}

void wireless_pre_task(void) __attribute__((weak));
void wireless_pre_task(void) {}

void wireless_post_task(void) __attribute__((weak));
void wireless_post_task(void) {}

void wireless_task(void) {

    wireless_pre_task();
    lpwr_task();
    md_main_task();
    wireless_post_task();

    /* usb_remote_wakeup() should be invoked last so that we have chance
     * to switch to wireless after start-up when usb is not connected
     */
    if (get_transport() == TRANSPORT_USB) {
        usb_remote_wakeup();
    } else if (lpwr_get_state() == LPWR_NORMAL) {
        static uint32_t inqtimer = 0x00;

        if (sync_timer_elapsed32(inqtimer) >= (WLS_INQUIRY_BAT_TIME)) {
            if (md_inquire_bat()) {
                inqtimer = sync_timer_read32();
            }
        }
    }
}

void housekeeping_task_kb(void) {
    if (wireless_get_current_devs() == DEVS_USB && im_test_rate_flag) usb_mode_test_report_task();
    wireless_task();
}