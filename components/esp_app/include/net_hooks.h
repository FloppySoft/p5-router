#ifndef ESP_APP_NET_HOOKS_H
#define ESP_APP_NET_HOOKS_H

#include <stdbool.h>
#include <stdint.h>
#include "config_schema.h"
#include "ip_ptr_cache.h"
#include "policy_format.h"

void net_hooks_set_netifs(const void *ap_lwip_netif, const void *sta_lwip_netif);

void net_hooks_set_state(bool gate_open,
                         firewall_mode_t mode,
                         uint32_t ap_ip,
                         uint32_t ap_mask,
                         bool sta_subnet_valid,
                         uint32_t sta_ip,
                         uint32_t sta_mask,
                         const policy_view_t *policy);

bool net_hooks_gate_open(void);
void net_hooks_pin_allow_ip(uint32_t ip_host_order, uint32_t ttl_sec);
void net_hooks_clear_allow_pins(void);

void net_hooks_set_reverse_dns(bool enabled);
void net_hooks_set_ptr_verdict(uint32_t ip_host_order, ip_ptr_state_t state, uint32_t ttl_sec);
void net_hooks_clear_ptr_cache(void);
bool net_hooks_pop_ptr_request(uint32_t *out_ip);

#endif /* ESP_APP_NET_HOOKS_H */
