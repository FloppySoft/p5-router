#include "gpio_switch.h"
#include "board_config.h"
#include "switch_debounce.h"

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "gpio_sw";
static switch_debouncer_t s_debouncer;
static int s_switch_gpio = BOARD_NET_SWITCH_GPIO;
#if BOARD_NET_SWITCH_IS_MOMENTARY
static bool s_latched_on = false;
#endif

bool gpio_switch_is_valid_pin(int pin) {
    if (pin < 0 || !GPIO_IS_VALID_GPIO((gpio_num_t)pin)) {
        return false;
    }
    /* Guard native USB Serial/JTAG D-/D+ pins so users cannot lock out serial recovery */
#if CONFIG_IDF_TARGET_ESP32C3
    if (pin == 18 || pin == 19) return false;
#elif CONFIG_IDF_TARGET_ESP32C6
    if (pin == 12 || pin == 13) return false;
#elif CONFIG_IDF_TARGET_ESP32S3
    if (pin == 19 || pin == 20) return false;
#endif
    return true;
}

static bool configure_pin(int pin) {
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << (unsigned)pin,
        .mode = GPIO_MODE_INPUT,
        /* Open-circuit / released defaults to OFF */
        .pull_up_en = BOARD_NET_SWITCH_ACTIVE_HI ? GPIO_PULLUP_DISABLE : GPIO_PULLUP_ENABLE,
        .pull_down_en = BOARD_NET_SWITCH_ACTIVE_HI ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&cfg) == ESP_OK;
}

void gpio_switch_init(void) {
    s_switch_gpio = BOARD_NET_SWITCH_GPIO;
    configure_pin(s_switch_gpio);
    switch_debouncer_init(&s_debouncer, BOARD_NET_SWITCH_DEBOUNCE_MS, BOARD_NET_SWITCH_ACTIVE_HI != 0);
#if BOARD_NET_SWITCH_IS_MOMENTARY
    s_latched_on = false;
#endif
}

bool gpio_switch_set_pin(int pin) {
    if (!gpio_switch_is_valid_pin(pin)) {
        ESP_LOGW(TAG, "Rejecting invalid/reserved switch GPIO %d", pin);
        return false;
    }
    if (!configure_pin(pin)) {
        return false;
    }
    s_switch_gpio = pin;
    switch_debouncer_init(&s_debouncer, BOARD_NET_SWITCH_DEBOUNCE_MS, BOARD_NET_SWITCH_ACTIVE_HI != 0);
#if BOARD_NET_SWITCH_IS_MOMENTARY
    /* Fail closed: drop any latched ON state when switching to a different pin */
    s_latched_on = false;
#endif
    ESP_LOGI(TAG, "Switch GPIO set to %d", s_switch_gpio);
    return true;
}

int gpio_switch_get_pin(void) {
    return s_switch_gpio;
}

bool gpio_switch_poll(uint32_t now_ms, bool *out_changed) {
    int raw = gpio_get_level((gpio_num_t)s_switch_gpio);
    bool edge = switch_debouncer_update(&s_debouncer, raw, now_ms);
    bool changed = false;

#if BOARD_NET_SWITCH_IS_MOMENTARY
    /* Toggle latched state only on press edge (debounced transition to logical ON) */
    if (edge && switch_debouncer_is_on(&s_debouncer)) {
        s_latched_on = !s_latched_on;
        changed = true;
    }
    if (out_changed) {
        *out_changed = changed;
    }
    return s_latched_on;
#else
    changed = edge;
    if (out_changed) {
        *out_changed = changed;
    }
    return switch_debouncer_is_on(&s_debouncer);
#endif
}

bool gpio_switch_is_on(void) {
#if BOARD_NET_SWITCH_IS_MOMENTARY
    return s_latched_on;
#else
    return switch_debouncer_is_on(&s_debouncer);
#endif
}

bool gpio_switch_raw_pressed(void) {
    int raw = gpio_get_level((gpio_num_t)s_switch_gpio);
    return BOARD_NET_SWITCH_ACTIVE_HI ? (raw == 1) : (raw == 0);
}

void gpio_switch_force_off(void) {
#if BOARD_NET_SWITCH_IS_MOMENTARY
    s_latched_on = false;
#endif
}

void gpio_switch_force_on(void) {
#if BOARD_NET_SWITCH_IS_MOMENTARY
    s_latched_on = true;
#endif
}
