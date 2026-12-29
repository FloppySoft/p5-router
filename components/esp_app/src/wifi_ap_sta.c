#include "wifi_ap_sta.h"
#include "board_config.h"
#include "net_hooks.h"
#include "ring_log.h"
#include "subnet_check.h"

#include <stdatomic.h>
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lwip/def.h"
#include "lwip/etharp.h"
#include "lwip/tcpip.h"

#define WIFI_MAX_STA_RETRIES 5u

static const char *TAG = "wifi_ap_sta";
static esp_netif_t *s_ap_netif = NULL;
static esp_netif_t *s_sta_netif = NULL;
static SemaphoreHandle_t s_wifi_lock = NULL;

static atomic_bool s_sta_enabled = false;
static atomic_bool s_sta_connected = false;
static atomic_bool s_sta_disc_evt = false;
static atomic_bool s_sta_fail_evt = false;
static atomic_bool s_subnet_overlap = false;
static atomic_uint_fast32_t s_retry_count = 0;
static uint32_t s_ap_ip = 0xC0A84D01u;
static uint32_t s_ap_mask = 0xFFFFFF00u;
static atomic_uint_fast32_t s_sta_ip = 0;
static atomic_uint_fast32_t s_sta_mask = 0;
static atomic_uint_fast32_t s_upstream_dns = 0;

static void capture_upstream_dns(void) {
    if (!s_sta_netif) {
        return;
    }
    const esp_netif_dns_type_t order[2] = { ESP_NETIF_DNS_MAIN, ESP_NETIF_DNS_BACKUP };
    for (int i = 0; i < 2; i++) {
        esp_netif_dns_info_t dns = { 0 };
        if (esp_netif_get_dns_info(s_sta_netif, order[i], &dns) == ESP_OK &&
            dns.ip.type == ESP_IPADDR_TYPE_V4 && dns.ip.u_addr.ip4.addr != 0) {
            uint32_t ip_h = lwip_ntohl(dns.ip.u_addr.ip4.addr);
            atomic_store(&s_upstream_dns, ip_h);
            ESP_LOGI(TAG, "Captured upstream DNS (%s): %lu.%lu.%lu.%lu",
                     i == 0 ? "main" : "backup",
                     (unsigned long)((ip_h >> 24) & 0xFFu),
                     (unsigned long)((ip_h >> 16) & 0xFFu),
                     (unsigned long)((ip_h >> 8) & 0xFFu),
                     (unsigned long)(ip_h & 0xFFu));
            return;
        }
    }
    atomic_store(&s_upstream_dns, 0);
    ESP_LOGW(TAG, "No IPv4 upstream DNS provided by DHCP (main and backup empty)");
    ring_log_push("STA DHCP provided no upstream DNS");
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (atomic_load(&s_sta_enabled)) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        atomic_store(&s_sta_connected, false);
        atomic_store(&s_sta_ip, 0);
        atomic_store(&s_sta_mask, 0);
        atomic_store(&s_upstream_dns, 0);
        atomic_store(&s_sta_disc_evt, true);

        /* Hard-off suppresses auto-reconnect; cap retries to avoid tight reconnect storms */
        if (atomic_load(&s_sta_enabled)) {
            uint32_t retries = (uint32_t)atomic_fetch_add(&s_retry_count, 1) + 1u;
            if (retries <= WIFI_MAX_STA_RETRIES) {
                esp_wifi_connect();
            } else {
                atomic_store(&s_sta_enabled, false);
                atomic_store(&s_sta_fail_evt, true);
                ring_log_push("STA connect retry limit reached");
            }
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *evt = (const ip_event_got_ip_t *)data;
        uint32_t ip = lwip_ntohl(evt->ip_info.ip.addr);
        uint32_t mask = lwip_ntohl(evt->ip_info.netmask.addr);
        atomic_store(&s_sta_ip, ip);
        atomic_store(&s_sta_mask, mask);
        bool overlap = ipv4_subnets_overlap(s_ap_ip, s_ap_mask, ip, mask);
        atomic_store(&s_subnet_overlap, overlap);
        if (overlap) {
            atomic_store(&s_sta_enabled, false);
            atomic_store(&s_sta_connected, false);
            atomic_store(&s_upstream_dns, 0);
            ring_log_push("STA subnet overlap detected; staying locked");
            esp_wifi_disconnect();
        } else {
            atomic_store(&s_retry_count, 0);
            capture_upstream_dns();
            atomic_store(&s_sta_disc_evt, false);
            atomic_store(&s_sta_fail_evt, false);
            atomic_store(&s_sta_connected, true);
            ring_log_push("STA got non-overlapping IP");
        }
    }
}

void wifi_ap_sta_get_netif_impls(const void **out_ap_netif, const void **out_sta_netif) {
    if (out_ap_netif) {
        *out_ap_netif = s_ap_netif ? esp_netif_get_netif_impl(s_ap_netif) : NULL;
    }
    if (out_sta_netif) {
        *out_sta_netif = s_sta_netif ? esp_netif_get_netif_impl(s_sta_netif) : NULL;
    }
}

bool wifi_ap_sta_init(const router_config_t *cfg) {
    if (!cfg) {
        return false;
    }
    if (!s_wifi_lock) {
        s_wifi_lock = xSemaphoreCreateMutex();
        configASSERT(s_wifi_lock != NULL);
    }

    s_ap_ip = cfg->ap_ip;
    s_ap_mask = cfg->ap_mask;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_ap_netif = esp_netif_create_default_wifi_ap();
    s_sta_netif = esp_netif_create_default_wifi_sta();

    /* Configure static AP subnet & explicit DHCP DNS option -> gateway IP */
    esp_netif_ip_info_t ip_info = { 0 };
    ip_info.ip.addr = lwip_htonl(cfg->ap_ip);
    ip_info.gw.addr = lwip_htonl(cfg->ap_ip);
    ip_info.netmask.addr = lwip_htonl(cfg->ap_mask);
    ESP_ERROR_CHECK(esp_netif_dhcps_stop(s_ap_netif));
    ESP_ERROR_CHECK(esp_netif_set_ip_info(s_ap_netif, &ip_info));

    uint8_t offer_dns = 1;
    esp_netif_dhcps_option(s_ap_netif, ESP_NETIF_OP_SET,
                           ESP_NETIF_DOMAIN_NAME_SERVER, &offer_dns, sizeof(offer_dns));
    esp_netif_dns_info_t ap_dns = { 0 };
    ap_dns.ip.type = ESP_IPADDR_TYPE_V4;
    ap_dns.ip.u_addr.ip4.addr = lwip_htonl(cfg->ap_ip);
    esp_netif_set_dns_info(s_ap_netif, ESP_NETIF_DNS_MAIN, &ap_dns);
    ESP_ERROR_CHECK(esp_netif_dhcps_start(s_ap_netif));

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL));

    wifi_config_t ap_cfg = { 0 };
    size_t ssid_len = strlen(cfg->ap_ssid);
    if (ssid_len > sizeof(ap_cfg.ap.ssid)) {
        ssid_len = sizeof(ap_cfg.ap.ssid);
    }
    memcpy(ap_cfg.ap.ssid, cfg->ap_ssid, ssid_len);
    ap_cfg.ap.ssid_len = (uint8_t)ssid_len;
    size_t psk_len = strlen(cfg->ap_psk);
    if (psk_len > sizeof(ap_cfg.ap.password)) {
        psk_len = sizeof(ap_cfg.ap.password);
    }
    memcpy(ap_cfg.ap.password, cfg->ap_psk, psk_len);
    ap_cfg.ap.channel = APP_AP_DEFAULT_CHANNEL;
    ap_cfg.ap.max_connection = cfg->max_ap_clients;
    ap_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;

    /* Boot offline: AP only, STA unstarted */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    /* Register exact lwIP netif pointers for direction checks in net_hooks */
    const void *ap_impl = NULL;
    const void *sta_impl = NULL;
    wifi_ap_sta_get_netif_impls(&ap_impl, &sta_impl);
    net_hooks_set_netifs(ap_impl, sta_impl);
    ESP_LOGI(TAG, "Registered lwIP netifs: ap=%p sta=%p", ap_impl, sta_impl);

    ESP_LOGI(TAG, "SoftAP started: SSID=%s max_clients=%u", cfg->ap_ssid, cfg->max_ap_clients);
    return true;
}

void wifi_ap_sta_start_sta(const router_config_t *cfg) {
    if (!cfg || cfg->sta_ssid[0] == '\0' || !s_wifi_lock) {
        return;
    }
    xSemaphoreTake(s_wifi_lock, portMAX_DELAY);
    atomic_store(&s_retry_count, 0);
    atomic_store(&s_subnet_overlap, false);
    atomic_store(&s_sta_disc_evt, false);
    atomic_store(&s_sta_fail_evt, false);
    atomic_store(&s_sta_enabled, true);

    wifi_mode_t cur_mode = WIFI_MODE_AP;
    esp_wifi_get_mode(&cur_mode);

    wifi_config_t sta_cfg = { 0 };
    size_t ssid_len = strlen(cfg->sta_ssid);
    if (ssid_len > sizeof(sta_cfg.sta.ssid)) {
        ssid_len = sizeof(sta_cfg.sta.ssid);
    }
    memcpy(sta_cfg.sta.ssid, cfg->sta_ssid, ssid_len);
    size_t psk_len = strlen(cfg->sta_psk);
    if (psk_len > sizeof(sta_cfg.sta.password)) {
        psk_len = sizeof(sta_cfg.sta.password);
    }
    memcpy(sta_cfg.sta.password, cfg->sta_psk, psk_len);
    sta_cfg.sta.threshold.authmode = (psk_len > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_STA, &sta_cfg);

    /* If already in APSTA, STA_START will not re-fire, so connect explicitly */
    if (cur_mode == WIFI_MODE_APSTA) {
        esp_wifi_connect();
    }
    xSemaphoreGive(s_wifi_lock);
    ring_log_push("STA connecting");
}

void wifi_ap_sta_stop_sta_hard(void) {
    if (!s_wifi_lock) {
        return;
    }
    xSemaphoreTake(s_wifi_lock, portMAX_DELAY);
    atomic_store(&s_sta_enabled, false);
    atomic_store(&s_sta_connected, false);
    atomic_store(&s_subnet_overlap, false);
    atomic_store(&s_sta_disc_evt, false);
    atomic_store(&s_sta_fail_evt, false);
    atomic_store(&s_retry_count, 0);
    atomic_store(&s_sta_ip, 0);
    atomic_store(&s_sta_mask, 0);
    atomic_store(&s_upstream_dns, 0);
    wifi_ap_sta_set_napt(false);
    esp_wifi_disconnect();
    esp_wifi_set_mode(WIFI_MODE_AP);
    xSemaphoreGive(s_wifi_lock);
    ring_log_push("STA hard-off (AP only)");
}

void wifi_ap_sta_set_napt(bool enable) {
    if (!s_ap_netif) {
        return;
    }
    if (enable) {
        esp_netif_napt_enable(s_ap_netif);
    } else {
        esp_netif_napt_disable(s_ap_netif);
    }
}

uint32_t wifi_ap_sta_get_upstream_dns(void) {
    return (uint32_t)atomic_load(&s_upstream_dns);
}

uint16_t wifi_ap_sta_scan(wifi_scan_entry_t *out, uint16_t max_entries) {
    if (!out || max_entries == 0 || !s_wifi_lock) {
        return 0;
    }
    if (max_entries > WIFI_SCAN_MAX_RESULTS) {
        max_entries = WIFI_SCAN_MAX_RESULTS;
    }

    xSemaphoreTake(s_wifi_lock, portMAX_DELAY);
    wifi_mode_t prev_mode = WIFI_MODE_AP;
    esp_wifi_get_mode(&prev_mode);
    bool switched = (prev_mode == WIFI_MODE_AP);
    if (switched) {
        esp_wifi_set_mode(WIFI_MODE_APSTA);
    }

    wifi_scan_config_t sc = { 0 };
    uint16_t found = max_entries;
    wifi_ap_record_t records[WIFI_SCAN_MAX_RESULTS];
    memset(records, 0, sizeof(records));

    if (esp_wifi_scan_start(&sc, true) == ESP_OK &&
        esp_wifi_scan_get_ap_records(&found, records) == ESP_OK) {
        for (uint16_t i = 0; i < found; i++) {
            strncpy(out[i].ssid, (const char *)records[i].ssid, CFG_SSID_MAX_LEN);
            out[i].ssid[CFG_SSID_MAX_LEN] = '\0';
            out[i].channel = records[i].primary;
            out[i].rssi = records[i].rssi;
        }
    } else {
        found = 0;
    }

    if (switched && !atomic_load(&s_sta_enabled)) {
        esp_wifi_set_mode(WIFI_MODE_AP);
    }
    xSemaphoreGive(s_wifi_lock);
    return found;
}

void wifi_ap_sta_get_status(wifi_status_t *out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->sta_connected = atomic_load(&s_sta_connected);
    out->sta_subnet_overlap = atomic_load(&s_subnet_overlap);
    out->sta_ip = (uint32_t)atomic_load(&s_sta_ip);
    out->sta_mask = (uint32_t)atomic_load(&s_sta_mask);
    out->upstream_dns_ip = (uint32_t)atomic_load(&s_upstream_dns);

    uint8_t primary = APP_AP_DEFAULT_CHANNEL;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&primary, &second) == ESP_OK) {
        out->wifi_channel = primary;
    }

    wifi_sta_list_t stas = { 0 };
    if (esp_wifi_ap_get_sta_list(&stas) == ESP_OK) {
        out->client_count = (uint8_t)stas.num;
    }

    if (out->sta_connected) {
        wifi_ap_record_t ap = { 0 };
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            out->sta_rssi = ap.rssi;
        }
    }
}

void wifi_ap_sta_take_sta_events(bool *out_disconnected, bool *out_failed) {
    if (out_disconnected) {
        *out_disconnected = atomic_exchange(&s_sta_disc_evt, false);
    }
    if (out_failed) {
        *out_failed = atomic_exchange(&s_sta_fail_evt, false);
    }
}

uint8_t wifi_ap_sta_get_connected_clients(wifi_connected_client_t *out, uint8_t max_entries) {
    if (!out || max_entries == 0 || !s_ap_netif) {
        return 0;
    }
    wifi_sta_list_t stas = { 0 };
    if (esp_wifi_ap_get_sta_list(&stas) != ESP_OK || stas.num <= 0) {
        return 0;
    }
    uint8_t count = (uint8_t)stas.num;
    if (count > max_entries) {
        count = max_entries;
    }
    if (count > WIFI_MAX_CONNECTED_CLIENTS) {
        count = WIFI_MAX_CONNECTED_CLIENTS;
    }
    esp_netif_pair_mac_ip_t pairs[WIFI_MAX_CONNECTED_CLIENTS];
    memset(pairs, 0, sizeof(pairs));
    for (uint8_t i = 0; i < count; i++) {
        memcpy(pairs[i].mac, stas.sta[i].mac, 6);
    }
    esp_err_t dhcps_err = esp_netif_dhcps_get_clients_by_mac(s_ap_netif, (int)count, pairs);
    bool need_arp = false;
    for (uint8_t i = 0; i < count; i++) {
        memcpy(out[i].mac, pairs[i].mac, 6);
        out[i].ip = (dhcps_err == ESP_OK) ? lwip_ntohl(pairs[i].ip.addr) : 0u;
        if (out[i].ip == 0u) {
            need_arp = true;
        }
    }

    /* ARP fallback: catches clients that re-associated with cached IP after ESP32 reboot */
    if (need_arp) {
        struct netif *ap_lwip = (struct netif *)esp_netif_get_netif_impl(s_ap_netif);
        LOCK_TCPIP_CORE();
        for (size_t a = 0; a < ARP_TABLE_SIZE; a++) {
            ip4_addr_t *ipaddr = NULL;
            struct netif *entry_netif = NULL;
            struct eth_addr *eth = NULL;
            if (!etharp_get_entry(a, &ipaddr, &entry_netif, &eth) || !ipaddr || !eth) {
                continue;
            }
            if (ap_lwip && entry_netif != ap_lwip) {
                continue;
            }
            uint32_t ip_h = lwip_ntohl(ipaddr->addr);
            if ((ip_h & s_ap_mask) != (s_ap_ip & s_ap_mask) || ip_h == s_ap_ip) {
                continue;
            }
            for (uint8_t i = 0; i < count; i++) {
                if (out[i].ip == 0u && memcmp(out[i].mac, eth->addr, 6) == 0) {
                    out[i].ip = ip_h;
                }
            }
        }
        UNLOCK_TCPIP_CORE();
    }
    return count;
}

bool wifi_ap_sta_find_mac_for_ip(uint32_t client_ip, uint8_t out_mac[6]) {
    if (!out_mac || client_ip == 0u) {
        return false;
    }
    wifi_connected_client_t conn[WIFI_MAX_CONNECTED_CLIENTS];
    uint8_t n = wifi_ap_sta_get_connected_clients(conn, WIFI_MAX_CONNECTED_CLIENTS);
    for (uint8_t i = 0; i < n; i++) {
        if (conn[i].ip == client_ip) {
            memcpy(out_mac, conn[i].mac, 6);
            return true;
        }
    }
    return false;
}

client_profile_t wifi_ap_sta_lookup_profile(const client_reservation_t *reservations,
                                            uint8_t count,
                                            uint32_t client_ip,
                                            const uint8_t *client_mac) {
    if (reservations) {
        for (uint8_t i = 0; i < count; i++) {
            if (client_mac && memcmp(reservations[i].mac, client_mac, 6) == 0) {
                return reservations[i].profile;
            }
        }
        /* Only fall back to saved IP when live MAC is unknown (prevents stale IP stealing another client) */
        if (!client_mac) {
            for (uint8_t i = 0; i < count; i++) {
                if (reservations[i].ip == client_ip) {
                    return reservations[i].profile;
                }
            }
        }
    }
    /* Default to phone so the captive portal works out of the box; only a pinned target skips it */
    return CLIENT_PROFILE_PHONE;
}

uint32_t wifi_ap_sta_resolve_target_ip(const client_reservation_t *reservations, uint8_t count) {
    if (!reservations) {
        return 0u;
    }
    uint32_t saved_ip = 0u;
    uint8_t target_mac[6] = { 0 };
    bool has_target = false;
    for (uint8_t i = 0; i < count; i++) {
        if (reservations[i].profile == CLIENT_PROFILE_TARGET) {
            memcpy(target_mac, reservations[i].mac, 6);
            saved_ip = reservations[i].ip;
            has_target = true;
            break;
        }
    }
    if (!has_target) {
        return 0u;
    }
    bool saved_ip_taken = false;
    wifi_connected_client_t conn[WIFI_MAX_CONNECTED_CLIENTS];
    uint8_t n = wifi_ap_sta_get_connected_clients(conn, WIFI_MAX_CONNECTED_CLIENTS);
    for (uint8_t i = 0; i < n; i++) {
        if (memcmp(conn[i].mac, target_mac, 6) == 0 && conn[i].ip != 0u) {
            return conn[i].ip;
        }
        if (saved_ip != 0u && conn[i].ip == saved_ip) {
            saved_ip_taken = true;
        }
    }
    /* Do not point target links/probes at another device reusing the stale saved IP */
    return saved_ip_taken ? 0u : saved_ip;
}
