#ifndef ESP_APP_CONFIG_NVS_H
#define ESP_APP_CONFIG_NVS_H

#include <stdbool.h>
#include <stdint.h>
#include "config_schema.h"

bool config_nvs_init(void);
bool config_nvs_load(router_config_t *out);
bool config_nvs_save(const router_config_t *cfg);
bool config_nvs_verify_admin_password(const char *password);
bool config_nvs_set_admin_password(const char *password);
bool config_nvs_has_admin_password(void);
bool config_nvs_get_password_required(void);
bool config_nvs_set_password_required(bool required);
bool config_nvs_get_training_mode(void);
bool config_nvs_set_training_mode(bool enabled);
bool config_nvs_factory_reset(void);

#endif /* ESP_APP_CONFIG_NVS_H */
