#ifndef BOARD_PINS_H
#define BOARD_PINS_H

/* Generic ESP32-C6 DevKit (headless; BOOT button on GPIO 9, LED disabled by default) */
#define BOARD_OLED_ENABLED            0
#define BOARD_NET_SWITCH_GPIO         9
#define BOARD_NET_SWITCH_CONFIGURABLE 1 /* Editable via Web UI (Options) */
#define BOARD_NET_SWITCH_ACTIVE_HI    0
#define BOARD_NET_SWITCH_IS_MOMENTARY 1
#define BOARD_NET_SWITCH_DEBOUNCE_MS  50
#define BOARD_STATUS_LED_GPIO         -1
#define BOARD_STATUS_LED_ACTIVE_LO    1

#endif /* BOARD_PINS_H */
