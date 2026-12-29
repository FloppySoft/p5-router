#ifndef ESP_APP_GPIO_SWITCH_H
#define ESP_APP_GPIO_SWITCH_H

#include <stdbool.h>
#include <stdint.h>

void gpio_switch_init(void);
bool gpio_switch_is_valid_pin(int pin);
bool gpio_switch_set_pin(int pin);
int gpio_switch_get_pin(void);
bool gpio_switch_poll(uint32_t now_ms, bool *out_changed);
bool gpio_switch_is_on(void);
bool gpio_switch_raw_pressed(void);
void gpio_switch_force_off(void);
void gpio_switch_force_on(void);

#endif /* ESP_APP_GPIO_SWITCH_H */
