#ifndef CORE_CONFIG_SCHEMA_H
#define CORE_CONFIG_SCHEMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CFG_SSID_MAX_LEN        32
#define CFG_PSK_MAX_LEN         63
#define CFG_HOST_MAX_LEN        64
#define CFG_MAX_LINKS           16
#define CFG_LINK_LABEL_MAX_LEN  32
#define CFG_LINK_URL_MAX_LEN    128
#define CFG_MAX_RESERVATIONS    8
#define CFG_CLIENT_NAME_MAX_LEN 24

typedef enum {
    FIREWALL_MODE_BLOCKLIST = 0,
    FIREWALL_MODE_ALLOWLIST = 1,
} firewall_mode_t;

typedef enum {
    PORTAL_MODE_OFF = 0,
    PORTAL_MODE_AUTO_POPUP = 1,
    PORTAL_MODE_EXP_204 = 2,
} portal_mode_t;

typedef enum {
    CLIENT_PROFILE_TARGET = 0,
    CLIENT_PROFILE_PHONE = 1,
    CLIENT_PROFILE_DEV = 2,
} client_profile_t;

typedef enum {
    CFG_OK = 0,
    CFG_ERR_NULL,
    CFG_ERR_SSID,
    CFG_ERR_PSK,
    CFG_ERR_MAX_CLIENTS,
    CFG_ERR_MODE,
    CFG_ERR_SUBNET,
    CFG_ERR_HOSTNAME,
    CFG_ERR_LINK_COUNT,
    CFG_ERR_LINK_LABEL,
    CFG_ERR_LINK_URL,
    CFG_ERR_RESV_COUNT,
    CFG_ERR_RESV_IP,
} cfg_error_t;

typedef struct {
    char label[CFG_LINK_LABEL_MAX_LEN + 1];
    char url[CFG_LINK_URL_MAX_LEN + 1];
} target_link_t;

typedef struct {
    uint8_t mac[6];
    uint32_t ip; /* host byte order */
    client_profile_t profile;
    char name[CFG_CLIENT_NAME_MAX_LEN + 1];
} client_reservation_t;

typedef struct {
    char ap_ssid[CFG_SSID_MAX_LEN + 1];
    char ap_psk[CFG_PSK_MAX_LEN + 1];
    uint8_t max_ap_clients;
    uint32_t ap_ip;
    uint32_t ap_mask;
    char admin_hostname[CFG_HOST_MAX_LEN + 1];
    char target_alias[CFG_HOST_MAX_LEN + 1];

    char sta_ssid[CFG_SSID_MAX_LEN + 1];
    char sta_psk[CFG_PSK_MAX_LEN + 1];

    bool web_internet_enabled;
    bool persist_internet_state;
    bool require_hw_switch;
    bool reverse_dns_filter;
    bool oled_screensaver;
    bool oled_traffic_only;
    bool oled_show_allowed;
    int8_t switch_gpio; /* -1 = use board default BOARD_NET_SWITCH_GPIO */
    firewall_mode_t firewall_mode;
    portal_mode_t portal_mode;
    bool enforce_known_clients;

    uint8_t link_count;
    target_link_t links[CFG_MAX_LINKS];

    uint8_t reservation_count;
    client_reservation_t reservations[CFG_MAX_RESERVATIONS];
} router_config_t;

void config_set_defaults(router_config_t *cfg);
cfg_error_t config_validate(const router_config_t *cfg);
bool config_is_valid_hostname(const char *host);
bool config_is_safe_http_url(const char *url);
bool config_parse_link_endpoint(const char *url, char *host_out, size_t host_size, uint16_t *port_out);
const char *config_error_name(cfg_error_t err);

#endif /* CORE_CONFIG_SCHEMA_H */
