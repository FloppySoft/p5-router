#include "airtrap_profile.h"
#include "config_schema.h"
#include "subnet_check.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static bool has_nul_within(const char *s, size_t max_len) {
    for (size_t i = 0; i <= max_len; i++) {
        if (s[i] == '\0') {
            return true;
        }
    }
    return false;
}

static bool has_ctl_chars(const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p < 0x20 || *p == 0x7F) {
            return true;
        }
    }
    return false;
}

bool config_is_valid_hostname(const char *host) {
    if (!host || *host == '\0') {
        return false;
    }
    size_t len = strlen(host);
    if (len > CFG_HOST_MAX_LEN) {
        return false;
    }
    size_t label_len = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)host[i];
        if (c == '.') {
            if (label_len == 0 || host[i - 1] == '-') {
                return false;
            }
            label_len = 0;
        } else if (isalnum(c) || c == '-') {
            if (label_len == 0 && c == '-') {
                return false;
            }
            label_len++;
            if (label_len > 63) {
                return false;
            }
        } else {
            return false;
        }
    }
    if (label_len == 0 || host[len - 1] == '-') {
        return false;
    }
    return true;
}

bool config_is_safe_http_url(const char *url) {
    if (!url || *url == '\0') {
        return false;
    }
    if (has_ctl_chars(url)) {
        return false;
    }
    bool is_http = (strncmp(url, "http://", 7) == 0);
    bool is_https = (strncmp(url, "https://", 8) == 0);
    if (!is_http && !is_https) {
        return false;
    }
    const char *rest = is_http ? url + 7 : url + 8;
    if (*rest == '\0' || *rest == '/' || *rest == ' ' || *rest == '?') {
        return false;
    }
    for (const char *p = rest; *p; p++) {
        if (*p == ' ' || *p == '<' || *p == '>' || *p == '"' || *p == '\'') {
            return false;
        }
    }
    return strlen(url) <= CFG_LINK_URL_MAX_LEN;
}

bool config_parse_link_endpoint(const char *url, char *host_out, size_t host_size, uint16_t *port_out) {
    if (!url || !host_out || host_size == 0 || !port_out) {
        return false;
    }
    if (!config_is_safe_http_url(url)) {
        return false;
    }
    bool is_https = (strncmp(url, "https://", 8) == 0);
    const char *host_start = url + (is_https ? 8 : 7);
    const char *p = host_start;
    while (*p && *p != ':' && *p != '/' && *p != '?') {
        p++;
    }
    size_t hlen = (size_t)(p - host_start);
    if (hlen == 0 || hlen >= host_size) {
        return false;
    }
    uint32_t port = is_https ? 443u : 80u;
    if (*p == ':') {
        p++;
        if (*p == '\0' || *p == '/' || *p == '?') {
            return false;
        }
        port = 0u;
        int digits = 0;
        while (*p && *p != '/' && *p != '?') {
            if (*p < '0' || *p > '9') {
                return false;
            }
            port = port * 10u + (uint32_t)(*p - '0');
            digits++;
            if (digits > 5 || port > 65535u) {
                return false;
            }
            p++;
        }
        if (port == 0u) {
            return false;
        }
    }
    memcpy(host_out, host_start, hlen);
    host_out[hlen] = '\0';
    *port_out = (uint16_t)port;
    return true;
}

void config_set_defaults(router_config_t *cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->ap_ssid, sizeof(cfg->ap_ssid), "%s", PROFILE_AP_SSID);
    snprintf(cfg->ap_psk, sizeof(cfg->ap_psk), "%s", PROFILE_AP_PSK);
    cfg->max_ap_clients = 4;
    cfg->ap_ip = 0xC0A84D01u;   /* 192.168.77.1 */
    cfg->ap_mask = 0xFFFFFF00u; /* 255.255.255.0 */
    snprintf(cfg->admin_hostname, sizeof(cfg->admin_hostname), "%s", PROFILE_ADMIN_HOSTNAME);
    snprintf(cfg->target_alias, sizeof(cfg->target_alias), "%s", PROFILE_DEFAULT_TARGET_ALIAS);

    /* Fail-closed defaults */
    cfg->web_internet_enabled = false;
    cfg->persist_internet_state = false;
    cfg->require_hw_switch = true;
    cfg->reverse_dns_filter = false;
    cfg->oled_screensaver = true;
    cfg->oled_traffic_only = false;
    cfg->oled_show_allowed = false;
    cfg->switch_gpio = -1;
    cfg->firewall_mode = FIREWALL_MODE_BLOCKLIST;
    cfg->portal_mode = PORTAL_MODE_AUTO_POPUP;
    cfg->enforce_known_clients = false;
}

cfg_error_t config_validate(const router_config_t *cfg) {
    if (!cfg) {
        return CFG_ERR_NULL;
    }

    if (!has_nul_within(cfg->ap_ssid, CFG_SSID_MAX_LEN) ||
        !has_nul_within(cfg->ap_psk, CFG_PSK_MAX_LEN) ||
        !has_nul_within(cfg->sta_ssid, CFG_SSID_MAX_LEN) ||
        !has_nul_within(cfg->sta_psk, CFG_PSK_MAX_LEN) ||
        !has_nul_within(cfg->admin_hostname, CFG_HOST_MAX_LEN) ||
        !has_nul_within(cfg->target_alias, CFG_HOST_MAX_LEN)) {
        return CFG_ERR_NULL;
    }

    size_t ap_ssid_len = strlen(cfg->ap_ssid);
    if (ap_ssid_len == 0 || ap_ssid_len > CFG_SSID_MAX_LEN || has_ctl_chars(cfg->ap_ssid)) {
        return CFG_ERR_SSID;
    }
    size_t ap_psk_len = strlen(cfg->ap_psk);
    if (ap_psk_len < 8 || ap_psk_len > CFG_PSK_MAX_LEN || has_ctl_chars(cfg->ap_psk)) {
        return CFG_ERR_PSK;
    }

    if (strlen(cfg->sta_ssid) > 0) {
        if (has_ctl_chars(cfg->sta_ssid)) {
            return CFG_ERR_SSID;
        }
        size_t sta_psk_len = strlen(cfg->sta_psk);
        if ((sta_psk_len > 0 && sta_psk_len < 8) || sta_psk_len > CFG_PSK_MAX_LEN ||
            has_ctl_chars(cfg->sta_psk)) {
            return CFG_ERR_PSK;
        }
    }

    if (cfg->max_ap_clients < 1 || cfg->max_ap_clients > 10) {
        return CFG_ERR_MAX_CLIENTS;
    }

    if (!ipv4_is_valid_netmask(cfg->ap_mask) || cfg->ap_mask == 0u ||
        cfg->ap_mask == 0xFFFFFFFFu) {
        return CFG_ERR_SUBNET;
    }
    uint32_t net = cfg->ap_ip & cfg->ap_mask;
    uint32_t bcast = net | ~cfg->ap_mask;
    if (cfg->ap_ip == net || cfg->ap_ip == bcast) {
        return CFG_ERR_SUBNET;
    }

    if (!config_is_valid_hostname(cfg->admin_hostname)) {
        return CFG_ERR_HOSTNAME;
    }
    if (cfg->target_alias[0] != '\0' && !config_is_valid_hostname(cfg->target_alias)) {
        return CFG_ERR_HOSTNAME;
    }

    if (cfg->firewall_mode != FIREWALL_MODE_BLOCKLIST &&
        cfg->firewall_mode != FIREWALL_MODE_ALLOWLIST) {
        return CFG_ERR_MODE;
    }

    if (cfg->portal_mode != PORTAL_MODE_OFF &&
        cfg->portal_mode != PORTAL_MODE_AUTO_POPUP &&
        cfg->portal_mode != PORTAL_MODE_EXP_204) {
        return CFG_ERR_MODE;
    }

    if (cfg->link_count > CFG_MAX_LINKS) {
        return CFG_ERR_LINK_COUNT;
    }
    for (uint8_t i = 0; i < cfg->link_count; i++) {
        if (!has_nul_within(cfg->links[i].label, CFG_LINK_LABEL_MAX_LEN) ||
            !has_nul_within(cfg->links[i].url, CFG_LINK_URL_MAX_LEN)) {
            return CFG_ERR_LINK_LABEL;
        }
        if (cfg->links[i].label[0] == '\0' || has_ctl_chars(cfg->links[i].label)) {
            return CFG_ERR_LINK_LABEL;
        }
        if (!config_is_safe_http_url(cfg->links[i].url)) {
            return CFG_ERR_LINK_URL;
        }
    }

    if (cfg->reservation_count > CFG_MAX_RESERVATIONS) {
        return CFG_ERR_RESV_COUNT;
    }
    for (uint8_t i = 0; i < cfg->reservation_count; i++) {
        const client_reservation_t *r = &cfg->reservations[i];
        if (!ipv4_in_cidr(r->ip, net, cfg->ap_mask) ||
            r->ip == net || r->ip == bcast || r->ip == cfg->ap_ip) {
            return CFG_ERR_RESV_IP;
        }
        if (r->profile != CLIENT_PROFILE_TARGET &&
            r->profile != CLIENT_PROFILE_PHONE &&
            r->profile != CLIENT_PROFILE_DEV) {
            return CFG_ERR_MODE;
        }
        for (uint8_t j = 0; j < i; j++) {
            if (cfg->reservations[j].ip == r->ip) {
                return CFG_ERR_RESV_IP;
            }
            if (memcmp(cfg->reservations[j].mac, r->mac, 6) == 0) {
                return CFG_ERR_RESV_IP;
            }
        }
        /* Reject zero or multicast MACs */
        bool all_zero = true;
        for (int b = 0; b < 6; b++) {
            if (r->mac[b] != 0) all_zero = false;
        }
        if (all_zero || (r->mac[0] & 0x01u) != 0) {
            return CFG_ERR_RESV_IP;
        }
    }

    if (cfg->switch_gpio < -1 || cfg->switch_gpio > 48) {
        return CFG_ERR_MODE;
    }

    return CFG_OK;
}

const char *config_error_name(cfg_error_t err) {
    switch (err) {
        case CFG_OK:              return "OK";
        case CFG_ERR_NULL:        return "NULL_OR_UNTERMINATED";
        case CFG_ERR_SSID:        return "INVALID_SSID";
        case CFG_ERR_PSK:         return "INVALID_PSK";
        case CFG_ERR_MAX_CLIENTS: return "INVALID_MAX_CLIENTS";
        case CFG_ERR_MODE:        return "INVALID_MODE";
        case CFG_ERR_SUBNET:      return "INVALID_SUBNET";
        case CFG_ERR_HOSTNAME:    return "INVALID_HOSTNAME";
        case CFG_ERR_LINK_COUNT:  return "INVALID_LINK_COUNT";
        case CFG_ERR_LINK_LABEL:  return "INVALID_LINK_LABEL";
        case CFG_ERR_LINK_URL:    return "INVALID_LINK_URL";
        case CFG_ERR_RESV_COUNT:  return "INVALID_RESV_COUNT";
        case CFG_ERR_RESV_IP:     return "INVALID_RESV_IP";
        default:                  return "UNKNOWN";
    }
}
