#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/*
 * Board pin mapping wrapper.
 * Each PlatformIO environment adds `-Iboards/<board_id>` supplying `board_pins.h`.
 * Fallback defaults match the verified ESP32-C3 OLED 0.42" SuperMini target.
 */
#if __has_include("board_pins.h")
#include "board_pins.h"
#endif

/* Optional onboard 0.42" OLED (72x40, SSD1306-compatible over I2C0; auto-detected when enabled) */
#ifndef BOARD_OLED_ENABLED
#define BOARD_OLED_ENABLED         1
#endif
#ifndef BOARD_OLED_SDA_GPIO
#define BOARD_OLED_SDA_GPIO        5
#endif
#ifndef BOARD_OLED_SCL_GPIO
#define BOARD_OLED_SCL_GPIO        6
#endif
#ifndef BOARD_OLED_I2C_ADDR
#define BOARD_OLED_I2C_ADDR        0x3C
#endif
#ifndef BOARD_OLED_I2C_PORT
#define BOARD_OLED_I2C_PORT        0
#endif
#ifndef BOARD_OLED_I2C_FREQ_HZ
#define BOARD_OLED_I2C_FREQ_HZ     400000
#endif
#ifndef BOARD_OLED_WIDTH
#define BOARD_OLED_WIDTH           72
#endif
#ifndef BOARD_OLED_HEIGHT
#define BOARD_OLED_HEIGHT          40
#endif
#ifndef BOARD_OLED_COL_OFFSET
#define BOARD_OLED_COL_OFFSET      30
#endif
#ifndef BOARD_OLED_ROW_OFFSET
#define BOARD_OLED_ROW_OFFSET      12
#endif

/* Physical Internet Control (default: onboard BOOT button, momentary toggle) */
#ifndef BOARD_NET_SWITCH_GPIO
#define BOARD_NET_SWITCH_GPIO         9
#endif
#ifndef BOARD_NET_SWITCH_CONFIGURABLE
#define BOARD_NET_SWITCH_CONFIGURABLE 0
#endif
#ifndef BOARD_NET_SWITCH_ACTIVE_HI
#define BOARD_NET_SWITCH_ACTIVE_HI    0
#endif
#ifndef BOARD_NET_SWITCH_IS_MOMENTARY
#define BOARD_NET_SWITCH_IS_MOMENTARY 1
#endif
#ifndef BOARD_NET_SWITCH_DEBOUNCE_MS
#define BOARD_NET_SWITCH_DEBOUNCE_MS  50
#endif

/* Optional GPIO status LED (-1 disables status LED GPIO calls) */
#ifndef BOARD_STATUS_LED_GPIO
#define BOARD_STATUS_LED_GPIO      8
#endif
#ifndef BOARD_STATUS_LED_ACTIVE_LO
#define BOARD_STATUS_LED_ACTIVE_LO 1
#endif

/* Router defaults */
#ifndef APP_MAX_AP_CLIENTS
#define APP_MAX_AP_CLIENTS         4
#endif
#ifndef APP_AP_SUBNET_IP
#define APP_AP_SUBNET_IP           "192.168.77.1"
#endif
#ifndef APP_AP_SUBNET_MASK
#define APP_AP_SUBNET_MASK         "255.255.255.0"
#endif
#ifndef APP_AP_DEFAULT_CHANNEL
#define APP_AP_DEFAULT_CHANNEL     6
#endif

#endif /* BOARD_CONFIG_H */
