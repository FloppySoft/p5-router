#ifndef ESP_APP_STATUS_LED_H
#define ESP_APP_STATUS_LED_H

#include <stdbool.h>
#include "state_machine.h"

void status_led_init(void);
void status_led_update(router_state_t state, uint32_t now_ms);

#endif /* ESP_APP_STATUS_LED_H */
