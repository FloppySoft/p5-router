#ifndef ESP_APP_WIFI_AP_STA_H
#define ESP_APP_WIFI_AP_STA_H

#include <stdbool.h>
#include <stdint.h>
#include "config_schema.h"

#define WIFI_SCAN_MAX_RESULTS 12u
#define WIFI_MAX_CONNECTED_CLIENTS 10u

typedef struct {
    uint8_t mac[6];
    uint32_t ip; /* host byte order; 0 if DHCP lease not yet assigned */
} wifi_connected_client_t;

typedef struct {
    char ssid[CFG_SSID_MAX_LEN + 1];
    uint8_t channel;
    int8_t rssi;
} wifi_scan_entry_t;

typedef struct {
    bool sta_connected;
    bool sta_subnet_overlap;
    uint32_t sta_ip;
    uint32_t sta_mask;
    uint32_t upstream_dns_ip; /* host byte order, 0 if unknown */
    int8_t sta_rssi;
    uint8_t wifi_channel;
    uint8_t client_count;
} wifi_status_t;

bool wifi_ap_sta_init(const router_config_t *cfg);
void wifi_ap_sta_start_sta(const router_config_t *cfg);
void wifi_ap_sta_stop_sta_hard(void);
void wifi_ap_sta_set_napt(bool enable);
/* Strictly read-only status snapshot (safe to call from HTTP & ctrl tasks). */
void wifi_ap_sta_get_status(wifi_status_t *out);
/* Consumes edge events — call ONLY from ctrl_task. */
void wifi_ap_sta_take_sta_events(bool *out_disconnected, bool *out_failed);
void wifi_ap_sta_get_netif_impls(const void **out_ap_netif, const void **out_sta_netif);
uint32_t wifi_ap_sta_get_upstream_dns(void);
uint16_t wifi_ap_sta_scan(wifi_scan_entry_t *out, uint16_t max_entries);
uint8_t wifi_ap_sta_get_connected_clients(wifi_connected_client_t *out, uint8_t max_entries);
bool wifi_ap_sta_find_mac_for_ip(uint32_t client_ip, uint8_t out_mac[6]);
client_profile_t wifi_ap_sta_lookup_profile(const client_reservation_t *reservations,
                                            uint8_t count,
                                            uint32_t client_ip,
                                            const uint8_t *client_mac);
uint32_t wifi_ap_sta_resolve_target_ip(const client_reservation_t *reservations, uint8_t count);

#endif /* ESP_APP_WIFI_AP_STA_H */
