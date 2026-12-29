#ifndef BOARD_PINS_H
#define BOARD_PINS_H

/* ESP32-C3 SuperMini OLED (0.42" 72x40 SSD1306; runtime auto-detected if absent) */
#define BOARD_OLED_ENABLED            1
#define BOARD_OLED_SDA_GPIO           5
#define BOARD_OLED_SCL_GPIO           6
#define BOARD_OLED_I2C_ADDR           0x3C
#define BOARD_OLED_I2C_PORT           0
#define BOARD_OLED_I2C_FREQ_HZ        400000
#define BOARD_OLED_WIDTH              72
#define BOARD_OLED_HEIGHT             40
#define BOARD_OLED_COL_OFFSET         30
#define BOARD_OLED_ROW_OFFSET         12

#define BOARD_NET_SWITCH_GPIO         9
#define BOARD_NET_SWITCH_CONFIGURABLE 0 /* Fixed BOOT button on SuperMini OLED */
#define BOARD_NET_SWITCH_ACTIVE_HI    0
#define BOARD_NET_SWITCH_IS_MOMENTARY 1
#define BOARD_NET_SWITCH_DEBOUNCE_MS  50

#define BOARD_STATUS_LED_GPIO         8
#define BOARD_STATUS_LED_ACTIVE_LO    1

#endif /* BOARD_PINS_H */
