#ifndef ESP_APP_DNS_PROXY_H
#define ESP_APP_DNS_PROXY_H

#include <stdbool.h>
#include "config_schema.h"

void dns_proxy_start(const router_config_t *cfg);
void dns_proxy_update_config(const router_config_t *cfg);
void dns_proxy_update_mode(bool online, firewall_mode_t fw_mode, portal_mode_t portal_mode);
void dns_proxy_set_training_mode(bool enabled);
bool dns_proxy_get_training_mode(void);
void dns_proxy_flush_cache(void);

#endif /* ESP_APP_DNS_PROXY_H */
