// Copyright 2024 sdk66 (@sdk66)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define USB_POWER_EN_PIN                    B1 // USB D+ pull-up enable pin (active LOW)
#define LED_POWER_EN_PIN                    A8 // LED power enable pin
#define HS_BAT_CABLE_PIN                    A7 // USB cable detection pin
#define HS_LED_BOOSTING_PIN                 A9 // LED boost enable pin

#define BAT_FULL_PIN                        A15
#define BAT_FULL_STATE                      1

#define MD_BT1_NAME                         "NUT65 BT1"
#define MD_BT2_NAME                         "NUT65 BT2"
#define MD_BT3_NAME                         "NUT65 BT3"
#define MD_DONGLE_PRODUCT                   "NUT65 2.4G Wireless"

/* Device Connection RGB Indicator Light Index And Color */
#define HS_RGB_BLINK_INDEX_BT1              4
#define HS_RGB_BLINK_INDEX_BT2              3
#define HS_RGB_BLINK_INDEX_BT3              2
#define HS_RGB_BLINK_INDEX_2G4              1
#define HS_RGB_BLINK_INDEX_USB              0

#define WIITE_B                             0x30

#define HS_LBACK_COLOR_BT1                  RGB_BLUE
#define HS_LBACK_COLOR_BT2                  RGB_BLUE
#define HS_LBACK_COLOR_BT3                  RGB_BLUE
#define HS_LBACK_COLOR_2G4                  RGB_GREEN
#define HS_LBACK_COLOR_USB                  RGB_WHITE

#define HS_PAIR_COLOR_BT1                   RGB_BLUE
#define HS_PAIR_COLOR_BT2                   RGB_BLUE
#define HS_PAIR_COLOR_BT3                   RGB_BLUE
#define HS_PAIR_COLOR_2G4                   RGB_GREEN
#define HS_PAIR_COLOR_USB                   RGB_WHITE

/* Battery */
#define BATTERY_CAPACITY_LOW                15
#define BATTERY_CAPACITY_STOP               0
#define RGB_MATRIX_BAT_INDEX_MAP            {57, 58, 59, 60, 61, 62, 63, 64, 65, 66}
#define RGB_MATRIX_BAT_VAL                  150

#define HS_DEBOUNCE
#define USB_POWER_DOWN_DELAY                7000
#define LPWR_WAKEUP_DELAY                   0

/* Status Indicator Lamp */
#define RGB_MATRIX_BLINK_INDEX_ALL          0xFF
#define RGB_MATRIX_BLINK_INDEX_BAT          250
#define RGB_MATRIX_BLINK_COUNT              8

#define HS_MATRIX_BLINK_INDEX_BAT           7
#define HS_RGB_INDEX_CAPS                   6
#define HS_RGB_INDEX_WIN_LOCK               8
#define HS_RGB_BLINK_INDEX_VAI              21
#define HS_RGB_BLINK_INDEX_VAD              18
#define HS_RGB_BLINK_INDEX_SPI              19
#define HS_RGB_BLINK_INDEX_SPD              17
#define HS_RGB_BLINK_INDEX_DEB              36
#define HS_RGB_BLINK_INDEX_TRAVEL           70

/* Travel Lock wake combo: Caps Lock (2,0) + Right Shift (3,12) + Insert (0,14) */
#define TRAVEL_LOCK_CAPS_ROW                2
#define TRAVEL_LOCK_CAPS_COL                0
#define TRAVEL_LOCK_RSHIFT_ROW              3
#define TRAVEL_LOCK_RSHIFT_COL              12
#define TRAVEL_LOCK_WAKE_ROW                0
#define TRAVEL_LOCK_WAKE_COL                14

/* Front Light Bar (80 WS2812 LEDs at indices 71..150)
 * Hardware mux on B6 must stay LOW to route LED data from the main MCU
 * instead of the legacy music controller IC. */
#define LIGHTBAR_MUX_PIN                    B6
#define LIGHTBAR_MUSIC_MODE_PIN             B7
#define LIGHTBAR_LED_START                  71
#define LIGHTBAR_LED_COUNT                  80
#define LIGHTBAR_MAX_BRIGHTNESS             128

/* I2C */
#define I2C_DRIVER                          I2CD1
#define I2C1_OPMODE                         OPMODE_I2C
#define I2C1_CLOCK_SPEED                    100000

/* UART */
#define SERIAL_DRIVER                       SD3
#define SD1_TX_PIN                          C10
#define SD1_RX_PIN                          C11

/* SPI */
#define SPI_DRIVER                          SPIDQ
#define SPI_SCK_PIN                         B3
#define SPI_MOSI_PIN                        B5
#define SPI_MISO_PIN                        B4

/* Flash / EEPROM */
#define EXTERNAL_FLASH_SPI_SLAVE_SELECT_PIN C12
#define WEAR_LEVELING_LOGICAL_SIZE          (WEAR_LEVELING_BACKING_SIZE / 2)
#define EECONFIG_KB_DATA_SIZE               12
#define VIA_EEPROM_ALLOW_RESET
#define DYNAMIC_KEYMAP_MACRO_COUNT          32

/* RGB Matrix & WS2812 */
#define WS2812_BYTE_ORDER                   WS2812_BYTE_ORDER_GRB
#define RGB_MATRIX_FRAMEBUFFER_EFFECTS
#define RGB_MATRIX_KEYPRESSES
#define WS2812_T1H                          660
#define WS2812_T0H                          330
#define WS2812_SPI_DRIVER                   SPIDM2
#define WS2812_SPI_DIVISOR                  32
