#ifndef ESP_APP_HTTP_PORTAL_H
#define ESP_APP_HTTP_PORTAL_H

#include "config_schema.h"
#include "state_machine.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

typedef void (*http_apply_sm_fn)(const router_sm_actions_t *act);

void http_portal_start(router_config_t *cfg,
                       router_sm_t *sm,
                       SemaphoreHandle_t state_lock,
                       http_apply_sm_fn apply_cb);

#endif /* ESP_APP_HTTP_PORTAL_H */
