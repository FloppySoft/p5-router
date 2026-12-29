#include "status_led.h"
#include "board_config.h"

#if BOARD_STATUS_LED_GPIO >= 0
#include "driver/gpio.h"

static void led_set_on(bool on) {
    int level = BOARD_STATUS_LED_ACTIVE_LO ? (on ? 0 : 1) : (on ? 1 : 0);
    gpio_set_level(BOARD_STATUS_LED_GPIO, level);
}

void status_led_init(void) {
    /* Pre-load inactive output latch before enabling push-pull output driver */
    led_set_on(false);
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << BOARD_STATUS_LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
}

void status_led_update(router_state_t state, uint32_t now_ms) {
    switch (state) {
        case ROUTER_STATE_ONLINE_FILTERED:
            led_set_on(true);
            break;
        case ROUTER_STATE_CONNECTING:
            led_set_on(((now_ms / 250u) & 1u) != 0u);
            break;
        case ROUTER_STATE_FAULT_LOCKED:
            led_set_on(((now_ms / 100u) & 1u) != 0u);
            break;
        case ROUTER_STATE_BOOT_LOCKED:
        case ROUTER_STATE_OFFLINE_LOCAL:
        default:
            led_set_on(false);
            break;
    }
}
#else /* Headless / no simple GPIO status LED */
void status_led_init(void) {}
void status_led_update(router_state_t state, uint32_t now_ms) {
    (void)state;
    (void)now_ms;
}
#endif
