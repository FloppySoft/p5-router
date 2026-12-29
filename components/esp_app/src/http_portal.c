#include "airtrap_profile.h"
#include "http_portal.h"
#include "board_config.h"
#include "config_nvs.h"
#include "display_oled.h"
#include "dns_proxy.h"
#include "domain_matcher.h"
#include "firewall_eval.h"
#include "gpio_switch.h"
#include "http_routes.h"
#include "http_security.h"
#include "net_hooks.h"
#include "policy_builder.h"
#include "policy_store.h"
#include "ring_log.h"
#include "subnet_check.h"
#include "ui_assets.h"
#include "wifi_ap_sta.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "lwip/sockets.h"

#define MAX_SESSIONS       4
#define SESSION_TTL_MS     (30u * 60u * 1000u)
#define MAX_JSON_BODY      32768
#define LOGIN_FAIL_LIMIT   5u
#define LOGIN_MAX_DELAY_MS 30000u

typedef struct {
    bool active;
    char sid[33];
    char csrf[33];
    uint32_t created_ms;
} session_slot_t;

static const char *TAG = "http_portal";
static router_config_t *s_cfg = NULL;
static router_sm_t *s_sm = NULL;
static uint32_t s_login_fails = 0;
static uint32_t s_login_lock_until_ms = 0;
static SemaphoreHandle_t s_lock = NULL;
static http_apply_sm_fn s_apply_cb = NULL;
static httpd_handle_t s_server = NULL;
static session_slot_t s_sessions[MAX_SESSIONS];
static router_config_t s_tmp_cfg; /* guarded by s_lock; avoids ~3.2 KiB stack usage */

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000LL);
}

static const char *fault_name(router_fault_t f) {
    switch (f) {
        case ROUTER_FAULT_CONFIG_INVALID:   return "CONFIG_INVALID";
        case ROUTER_FAULT_POLICY_INVALID:   return "POLICY_INVALID";
        case ROUTER_FAULT_SUBNET_OVERLAP:   return "SUBNET_OVERLAP";
        case ROUTER_FAULT_STA_CONNECT_FAIL: return "STA_CONNECT_FAIL";
        default:                            return "NONE";
    }
}

static void gen_hex_token(char out[33]) {
    uint8_t raw[16];
    esp_fill_random(raw, sizeof(raw));
    for (int i = 0; i < 16; i++) {
        snprintf(out + i * 2, 3, "%02x", raw[i]);
    }
    out[32] = '\0';
}

static session_slot_t *issue_session(httpd_req_t *req, char *cookie_hdr, size_t cookie_hdr_size) {
    uint32_t t = now_ms();
    session_slot_t *slot = &s_sessions[0];
    uint32_t max_age = (uint32_t)(t - slot->created_ms);
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (!s_sessions[i].active) {
            slot = &s_sessions[i];
            break;
        }
        uint32_t age = (uint32_t)(t - s_sessions[i].created_ms);
        if (age > max_age) {
            max_age = age;
            slot = &s_sessions[i];
        }
    }
    slot->active = true;
    gen_hex_token(slot->sid);
    gen_hex_token(slot->csrf);
    slot->created_ms = t;

    snprintf(cookie_hdr, cookie_hdr_size, "sid=%s; HttpOnly; SameSite=Strict; Path=/", slot->sid);
    httpd_resp_set_hdr(req, "Set-Cookie", cookie_hdr);
    return slot;
}

static esp_err_t send_json(httpd_req_t *req, const char *status, const char *body) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t send_cjson(httpd_req_t *req, const char *status, cJSON *obj) {
    char *txt = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (!txt) {
        return send_json(req, "500 Internal Server Error", "{\"error\":\"OOM\"}");
    }
    esp_err_t res = send_json(req, status, txt);
    cJSON_free(txt);
    return res;
}

static void strip_query(const char *uri, char *path_out, size_t out_size) {
    const char *q = strchr(uri, '?');
    size_t len = q ? (size_t)(q - uri) : strlen(uri);
    if (len >= out_size) len = out_size - 1;
    memcpy(path_out, uri, len);
    path_out[len] = '\0';
}

static bool req_arrived_on_ap(httpd_req_t *req) {
    int fd = httpd_req_to_sockfd(req);
    struct sockaddr_in local = { 0 };
    socklen_t llen = sizeof(local);
    if (getsockname(fd, (struct sockaddr *)&local, &llen) != 0) {
        return false;
    }
    uint32_t ap_ip = s_cfg ? s_cfg->ap_ip : 0xC0A84D01u;
    return ntohl(local.sin_addr.s_addr) == ap_ip;
}

static uint32_t peer_ipv4(httpd_req_t *req) {
    int fd = httpd_req_to_sockfd(req);
    struct sockaddr_in peer = { 0 };
    socklen_t plen = sizeof(peer);
    if (getpeername(fd, (struct sockaddr *)&peer, &plen) != 0) {
        return 0;
    }
    return ntohl(peer.sin_addr.s_addr);
}

static bool extract_cookie_sid(httpd_req_t *req, char *out, size_t out_size) {
    char hdr[192] = { 0 };
    if (httpd_req_get_hdr_value_str(req, "Cookie", hdr, sizeof(hdr)) != ESP_OK) {
        return false;
    }
    const char *p = hdr;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ';') {
            p++;
        }
        if (strncmp(p, "sid=", 4) == 0) {
            p += 4;
            size_t i = 0;
            while (*p && *p != ';' && *p != ' ' && i + 1 < out_size) {
                out[i++] = *p++;
            }
            out[i] = '\0';
            return i > 0;
        }
        while (*p && *p != ';') {
            p++;
        }
    }
    return false;
}

static bool parse_mac_strict(const char *s, uint8_t out[6]) {
    if (!s || strlen(s) != 17) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        char c0 = s[i * 3];
        char c1 = s[i * 3 + 1];
        if (i < 5 && s[i * 3 + 2] != ':') {
            return false;
        }
        unsigned int hi = 0;
        unsigned int lo = 0;
        if (c0 >= '0' && c0 <= '9') hi = (unsigned)(c0 - '0');
        else if (c0 >= 'a' && c0 <= 'f') hi = (unsigned)(c0 - 'a' + 10);
        else if (c0 >= 'A' && c0 <= 'F') hi = (unsigned)(c0 - 'A' + 10);
        else return false;
        if (c1 >= '0' && c1 <= '9') lo = (unsigned)(c1 - '0');
        else if (c1 >= 'a' && c1 <= 'f') lo = (unsigned)(c1 - 'a' + 10);
        else if (c1 >= 'A' && c1 <= 'F') lo = (unsigned)(c1 - 'A' + 10);
        else return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

static void format_ipv4_str(uint32_t ip, char out[16]) {
    snprintf(out, 16, "%lu.%lu.%lu.%lu",
             (unsigned long)((ip >> 24) & 0xFFu),
             (unsigned long)((ip >> 16) & 0xFFu),
             (unsigned long)((ip >> 8) & 0xFFu),
             (unsigned long)(ip & 0xFFu));
}

static bool has_target_pinned_locked(void) {
    if (!s_cfg) {
        return false;
    }
    for (uint8_t i = 0; i < s_cfg->reservation_count; i++) {
        if (s_cfg->reservations[i].profile == CLIENT_PROFILE_TARGET) {
            return true;
        }
    }
    return false;
}

static client_profile_t lookup_profile_locked(uint32_t client_ip, const uint8_t *client_mac) {
    if (!s_cfg) {
        return CLIENT_PROFILE_PHONE;
    }
    return wifi_ap_sta_lookup_profile(s_cfg->reservations, s_cfg->reservation_count, client_ip, client_mac);
}

static session_slot_t *find_valid_session(httpd_req_t *req) {
    char sid[48] = { 0 };
    if (!extract_cookie_sid(req, sid, sizeof(sid))) {
        return NULL;
    }
    uint32_t t = now_ms();
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (s_sessions[i].active &&
            http_sec_session_valid(s_sessions[i].sid, sid, s_sessions[i].created_ms, SESSION_TTL_MS, t)) {
            return &s_sessions[i];
        }
    }
    return NULL;
}

static http_route_action_t classify_req(httpd_req_t *req,
                                        http_method_t method,
                                        const char *path,
                                        bool requested_internet_on,
                                        session_slot_t **out_sess) {
    char host[96] = { 0 };
    char origin[128] = { 0 };
    char csrf[64] = { 0 };
    httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host));
    httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin));
    httpd_req_get_hdr_value_str(req, "X-CSRF-Token", csrf, sizeof(csrf));

    session_slot_t *sess = find_valid_session(req);
    if (out_sess) *out_sess = sess;

    uint32_t peer_ip = peer_ipv4(req);
    uint8_t peer_mac[6];
    const uint8_t *mac_ptr = wifi_ap_sta_find_mac_for_ip(peer_ip, peer_mac) ? peer_mac : NULL;

    bool csrf_ok = sess && http_sec_csrf_valid(sess->csrf, csrf);
    char ap_ip_str[16];
    char admin_host[CFG_HOST_MAX_LEN + 1];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    client_profile_t prof = lookup_profile_locked(peer_ip, mac_ptr);
    format_ipv4_str(s_cfg ? s_cfg->ap_ip : 0xC0A84D01u, ap_ip_str);
    strncpy(admin_host, s_cfg ? s_cfg->admin_hostname : PROFILE_ADMIN_HOSTNAME, CFG_HOST_MAX_LEN);
    admin_host[CFG_HOST_MAX_LEN] = '\0';
    portal_mode_t pm = s_cfg ? s_cfg->portal_mode : PORTAL_MODE_AUTO_POPUP;
    bool allow_no_sw = s_cfg ? !s_cfg->require_hw_switch : false;
    xSemaphoreGive(s_lock);

    http_route_req_t rr = {
        .method = method,
        .path = path,
        .host_hdr = host,
        .origin_hdr = origin[0] ? origin : NULL,
        .ap_ip_str = ap_ip_str,
        .admin_hostname = admin_host,
        .client_profile = prof,
        .portal_mode = pm,
        .is_authenticated = (sess != NULL),
        .csrf_ok = csrf_ok,
        .physical_switch_on = gpio_switch_is_on(),
        .allow_web_without_switch = allow_no_sw,
        .requested_internet_on = requested_internet_on,
    };
    return http_routes_dispatch(&rr);
}

static esp_err_t send_route_denial(httpd_req_t *req, http_route_action_t act) {
    char host[96] = { 0 };
    char origin[128] = { 0 };
    httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host));
    httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin));
    ESP_LOGW(TAG, "Denied method=%d uri=%s act=%d host='%s' origin='%s'",
             (int)req->method, req->uri, (int)act, host, origin);
    switch (act) {
        case ROUTE_DENY_HOST:          return send_json(req, "403 Forbidden", "{\"error\":\"Forbidden host\"}");
        case ROUTE_DENY_UNAUTHORIZED:  return send_json(req, "401 Unauthorized", "{\"error\":\"Unauthorized\"}");
        case ROUTE_DENY_CSRF:          return send_json(req, "403 Forbidden", "{\"error\":\"Invalid CSRF or origin\"}");
        case ROUTE_DENY_SWITCH_LOCKED: return send_json(req, "409 Conflict", "{\"error\":\"Physical switch is OFF\"}");
        default:                       return send_json(req, "404 Not Found", "{\"error\":\"Not Found\"}");
    }
}

static char *read_body_alloc(httpd_req_t *req, size_t max_bytes, size_t *out_len) {
    if (req->content_len > max_bytes) {
        return NULL;
    }
    char *buf = (char *)malloc(req->content_len + 1);
    if (!buf) return NULL;
    size_t got = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, buf + got, req->content_len - got);
        if (n <= 0) {
            free(buf);
            return NULL;
        }
        got += (size_t)n;
    }
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

static esp_err_t parse_json_body(httpd_req_t *req, cJSON **out_json) {
    size_t len = 0;
    char *raw = read_body_alloc(req, MAX_JSON_BODY, &len);
    if (!raw) {
        return send_json(req, "400 Bad Request", "{\"error\":\"Body missing or too large\"}");
    }
    cJSON *root = cJSON_ParseWithLength(raw, len);
    free(raw);
    if (!root) {
        return send_json(req, "400 Bad Request", "{\"error\":\"Invalid JSON\"}");
    }
    *out_json = root;
    return ESP_OK;
}

static const char *policy_build_err_msg(policy_build_error_t err) {
    static char cap_msg[96];
    static char ovf_msg[96];
    switch (err) {
        case POLICY_BUILD_ERR_CAPACITY:
            snprintf(cap_msg, sizeof(cap_msg),
                     "Too many entries (max %u IPs, %u CIDRs, %u domains per list)",
                     (unsigned)POLICY_BUILD_MAX_IPS,
                     (unsigned)POLICY_BUILD_MAX_CIDRS,
                     (unsigned)POLICY_BUILD_MAX_DOMAINS);
            return cap_msg;
        case POLICY_BUILD_ERR_INVALID_IP:     return "Invalid IPv4 address in policy";
        case POLICY_BUILD_ERR_INVALID_CIDR:   return "Invalid CIDR entry in policy";
        case POLICY_BUILD_ERR_INVALID_DOMAIN: return "Invalid domain name in policy (max 253 chars, label max 63)";
        case POLICY_BUILD_ERR_OVERFLOW:
            snprintf(ovf_msg, sizeof(ovf_msg),
                     "Policy exceeds %u KiB domain pool or %u KiB flash slot",
                     (unsigned)(POLICY_BUILD_DOMAIN_POOL_SIZE / 1024u),
                     (unsigned)(POLICY_SLOT_SIZE / 1024u));
            return ovf_msg;
        default:                              return "Invalid policy input";
    }
}

static bool add_json_section(cJSON *sec_obj, policy_section_input_t *out, const char **err_out) {
    policy_section_init(out);
    if (!sec_obj || cJSON_IsNull(sec_obj)) return true;
    if (!cJSON_IsObject(sec_obj)) {
        if (err_out) *err_out = "Policy section must be a JSON object";
        return false;
    }

    const cJSON *arr = cJSON_GetObjectItem(sec_obj, "domains");
    if (arr && !cJSON_IsArray(arr)) {
        if (err_out) *err_out = "domains must be an array of strings";
        return false;
    }
    if (cJSON_IsArray(arr)) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            if (!cJSON_IsString(it)) {
                if (err_out) *err_out = "Each domain must be a string";
                return false;
            }
            policy_build_error_t e = policy_section_add_domain_str(out, it->valuestring);
            if (e != POLICY_BUILD_OK) {
                if (err_out) *err_out = policy_build_err_msg(e);
                return false;
            }
        }
    }
    arr = cJSON_GetObjectItem(sec_obj, "ips");
    if (arr && !cJSON_IsArray(arr)) {
        if (err_out) *err_out = "ips must be an array of strings";
        return false;
    }
    if (cJSON_IsArray(arr)) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            if (!cJSON_IsString(it)) {
                if (err_out) *err_out = "Each IP must be a string";
                return false;
            }
            policy_build_error_t e = policy_section_add_ip_str(out, it->valuestring);
            if (e != POLICY_BUILD_OK) {
                if (err_out) *err_out = policy_build_err_msg(e);
                return false;
            }
        }
    }
    arr = cJSON_GetObjectItem(sec_obj, "cidrs");
    if (arr && !cJSON_IsArray(arr)) {
        if (err_out) *err_out = "cidrs must be an array of strings";
        return false;
    }
    if (cJSON_IsArray(arr)) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            if (!cJSON_IsString(it)) {
                if (err_out) *err_out = "Each CIDR must be a string";
                return false;
            }
            policy_build_error_t e = policy_section_add_cidr_str(out, it->valuestring);
            if (e != POLICY_BUILD_OK) {
                if (err_out) *err_out = policy_build_err_msg(e);
                return false;
            }
        }
    }
    return true;
}

/* Bounded JSON preview for legacy callers (callers check `truncated` and fetch `?format=bin`). */
static cJSON *policy_section_to_cjson(const uint8_t *ips, uint16_t ip_count,
                                       const uint8_t *cidrs, uint16_t cidr_count,
                                       const uint8_t *dom_blob, uint32_t dom_bytes) {
    cJSON *sec = cJSON_CreateObject();
    cJSON *j_ips = cJSON_AddArrayToObject(sec, "ips");
    cJSON *j_cidrs = cJSON_AddArrayToObject(sec, "cidrs");
    cJSON *j_doms = cJSON_AddArrayToObject(sec, "domains");

    char ip_buf[16];
    for (uint16_t i = 0; i < ip_count && i < 64u; i++) {
        format_ipv4_str(policy_read_u32_le(ips + (size_t)i * 4u), ip_buf);
        cJSON_AddItemToArray(j_ips, cJSON_CreateString(ip_buf));
    }
    char cidr_buf[20];
    for (uint16_t i = 0; i < cidr_count && i < 64u; i++) {
        uint32_t net = policy_read_u32_le(cidrs + (size_t)i * 8u);
        uint32_t mask = policy_read_u32_le(cidrs + (size_t)i * 8u + 4u);
        uint8_t prefix = 0;
        for (int b = 31; b >= 0; b--) {
            if ((mask & (1u << b)) != 0u) prefix++;
            else break;
        }
        format_ipv4_str(net, ip_buf);
        snprintf(cidr_buf, sizeof(cidr_buf), "%s/%u", ip_buf, (unsigned)prefix);
        cJSON_AddItemToArray(j_cidrs, cJSON_CreateString(cidr_buf));
    }
    uint32_t off = 0;
    uint16_t emitted = 0;
    char rev_buf[DOMAIN_MAX_LEN + 1];
    char d_buf[DOMAIN_MAX_LEN + 1];
    while (off < dom_bytes && emitted < 256u) {
        uint8_t dlen = dom_blob[off++];
        if (dlen == 0 || off + dlen > dom_bytes) break;
        memcpy(rev_buf, dom_blob + off, dlen);
        rev_buf[dlen] = '\0';
        /* Policy v2 stores domains reversed by labels for O(log N) lookup; convert back for JSON UI */
        if (!domain_reverse_labels(rev_buf, d_buf, sizeof(d_buf))) {
            memcpy(d_buf, rev_buf, (size_t)dlen + 1u);
        }
        cJSON_AddItemToArray(j_doms, cJSON_CreateString(d_buf));
        off += dlen;
        emitted++;
    }
    return sec;
}

static void resolve_live_target_ip(char out_ip[16]) {
    out_ip[0] = '\0';
    client_reservation_t copy[CFG_MAX_RESERVATIONS];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint8_t count = s_cfg->reservation_count;
    if (count > 0u) {
        memcpy(copy, s_cfg->reservations, (size_t)count * sizeof(copy[0]));
    }
    xSemaphoreGive(s_lock);

    uint32_t live_ip = wifi_ap_sta_resolve_target_ip(copy, count);
    if (live_ip != 0u) {
        format_ipv4_str(live_ip, out_ip);
    }
}

static bool probe_tcp_port(uint32_t ip_host, uint16_t port, uint32_t timeout_ms, uint32_t *out_ms) {
    if (out_ms) *out_ms = 0u;
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return false;
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in dst = { 0 };
    dst.sin_family = AF_INET;
    dst.sin_port = htons(port);
    dst.sin_addr.s_addr = htonl(ip_host);

    int64_t t0 = esp_timer_get_time();
    int rc = connect(fd, (struct sockaddr *)&dst, sizeof(dst));
    bool open = false;
    if (rc == 0) {
        open = true;
    } else if (errno == EINPROGRESS) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(fd, &wfds);
        struct timeval tv = {
            .tv_sec = (long)(timeout_ms / 1000u),
            .tv_usec = (long)((timeout_ms % 1000u) * 1000u),
        };
        if (select(fd + 1, NULL, &wfds, NULL, &tv) > 0) {
            int so_err = 0;
            socklen_t slen = sizeof(so_err);
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) == 0 && so_err == 0) {
                open = true;
            }
        }
    }
    if (out_ms) {
        *out_ms = (uint32_t)((esp_timer_get_time() - t0) / 1000LL);
    }
    close(fd);
    return open;
}

static cJSON *drop_reasons_to_cjson(const uint32_t reasons[EVENT_LOG_MAX_REASONS]) {
    cJSON *d = cJSON_CreateObject();
    cJSON_AddNumberToObject(d, "gateClosed", reasons[FW_DROP_GATE_CLOSED]);
    cJSON_AddNumberToObject(d, "nonIpv4", reasons[FW_DROP_NON_IPV4]);
    cJSON_AddNumberToObject(d, "inbound", reasons[FW_DROP_INBOUND]);
    cJSON_AddNumberToObject(d, "spoofed", reasons[FW_DROP_SPOOFED_SRC]);
    cJSON_AddNumberToObject(d, "privateDst", reasons[FW_DROP_PRIVATE_DST]);
    cJSON_AddNumberToObject(d, "dotDoq", reasons[FW_DROP_DOT_DOQ]);
    cJSON_AddNumberToObject(d, "fragment", reasons[FW_DROP_FRAGMENT]);
    cJSON_AddNumberToObject(d, "blocklist", reasons[FW_DROP_BLOCKLIST]);
    cJSON_AddNumberToObject(d, "allowlist", reasons[FW_DROP_ALLOWLIST]);
    cJSON_AddNumberToObject(d, "dnsPolicy", reasons[EVENT_DROP_DNS_POLICY]);
    return d;
}

static const char *dns_action_name(uint8_t act) {
    switch (act) {
        case EVENT_DNS_BLOCKED:        return "blocked";
        case EVENT_DNS_DOMAIN_BLOCKED: return "domain_blocked";
        case EVENT_DNS_EXCEPTION:      return "exception";
        case EVENT_DNS_PORTAL:         return "portal";
        case EVENT_DNS_TRAIN_BLOCKED:  return "train_blocked";
        default:                       return "allowed";
    }
}

static esp_err_t dispatch_get(httpd_req_t *req, const char *path) {
    session_slot_t *sess = NULL;
    http_route_action_t act = classify_req(req, HTTP_METHOD_GET, path, false, &sess);
    if (act == ROUTE_AUTH_SESSION) {
        bool pw_req = config_nvs_get_password_required();
        char cookie_hdr[96];
        if (!sess && !pw_req) {
            sess = issue_session(req, cookie_hdr, sizeof(cookie_hdr));
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "passwordRequired", pw_req);
        if (sess) {
            cJSON_AddBoolToObject(o, "authenticated", true);
            cJSON_AddStringToObject(o, "csrfToken", sess->csrf);
        } else {
            cJSON_AddBoolToObject(o, "authenticated", false);
        }
        return send_cjson(req, "200 OK", o);
    }
    if (act == ROUTE_PORTAL_REDIRECT_302) {
        char ip_str[16];
        char loc[32];
        xSemaphoreTake(s_lock, portMAX_DELAY);
        format_ipv4_str(s_cfg ? s_cfg->ap_ip : 0xC0A84D01u, ip_str);
        xSemaphoreGive(s_lock);
        snprintf(loc, sizeof(loc), "http://%s/", ip_str);
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", loc);
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        return httpd_resp_send(req, NULL, 0);
    }
    if (act == ROUTE_PORTAL_204) {
        httpd_resp_set_status(req, "204 No Content");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        return httpd_resp_send(req, NULL, 0);
    }
    if (act == ROUTE_SERVE_UI) {
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        return httpd_resp_send(req, (const char *)UI_INDEX_HTML_GZ, (ssize_t)UI_INDEX_HTML_GZ_LEN);
    }
    if (act == ROUTE_PUBLIC_STATUS) {
        wifi_status_t ws;
        wifi_ap_sta_get_status(&ws);
        cJSON *o = cJSON_CreateObject();
        xSemaphoreTake(s_lock, portMAX_DELAY);
        cJSON_AddStringToObject(o, "state", router_state_name(s_sm->state));
        cJSON_AddStringToObject(o, "fault", fault_name(s_sm->fault));
        cJSON_AddBoolToObject(o, "physicalSwitchOn", gpio_switch_is_on());
        cJSON_AddBoolToObject(o, "webInternetOn", s_sm->web_internet_on);
        cJSON_AddBoolToObject(o, "persistInternet", s_cfg->persist_internet_state);
        cJSON_AddBoolToObject(o, "requireHwSwitch", s_cfg->require_hw_switch);
        cJSON_AddBoolToObject(o, "switchConfigurable", BOARD_NET_SWITCH_CONFIGURABLE != 0);
        cJSON_AddNumberToObject(o, "switchGpio", gpio_switch_get_pin());
        cJSON_AddBoolToObject(o, "reverseDnsFilter", s_cfg->reverse_dns_filter);
        cJSON_AddBoolToObject(o, "oledPresent", display_oled_is_present());
        cJSON_AddBoolToObject(o, "oledScreensaver", s_cfg->oled_screensaver);
        cJSON_AddBoolToObject(o, "oledTrafficOnly", s_cfg->oled_traffic_only);
        cJSON_AddBoolToObject(o, "oledShowAllowed", s_cfg->oled_show_allowed);
        cJSON_AddBoolToObject(o, "trainingMode", dns_proxy_get_training_mode());
        cJSON_AddBoolToObject(o, "passwordRequired", config_nvs_get_password_required());
        cJSON_AddBoolToObject(o, "hasPassword", config_nvs_has_admin_password());
        cJSON_AddStringToObject(o, "targetAlias", s_cfg->target_alias);
        cJSON_AddStringToObject(o, "adminHostname", s_cfg->admin_hostname);
        cJSON_AddStringToObject(o, "firewallMode",
                                s_cfg->firewall_mode == FIREWALL_MODE_ALLOWLIST ? "allowlist" : "blocklist");
        cJSON_AddStringToObject(o, "portalMode",
                                s_cfg->portal_mode == PORTAL_MODE_OFF ? "off" :
                                s_cfg->portal_mode == PORTAL_MODE_EXP_204 ? "exp-204" : "auto-popup");
        cJSON_AddNumberToObject(o, "maxClients", s_cfg->max_ap_clients);
        xSemaphoreGive(s_lock);
        uint32_t total_drops = 0;
        uint32_t drop_reasons[EVENT_LOG_MAX_REASONS];
        ring_log_get_drop_snapshot(&total_drops, drop_reasons);
        cJSON_AddNumberToObject(o, "clients", ws.client_count);
        cJSON_AddNumberToObject(o, "channel", ws.wifi_channel);
        cJSON_AddNumberToObject(o, "drops", total_drops);
        cJSON_AddItemToObject(o, "dropReasons", drop_reasons_to_cjson(drop_reasons));
        cJSON_AddNumberToObject(o, "freeHeap", esp_get_free_heap_size());
        cJSON_AddNumberToObject(o, "minFreeHeap", esp_get_minimum_free_heap_size());
        return send_cjson(req, "200 OK", o);
    }
    if (act == ROUTE_PUBLIC_LINKS) {
        char live_target_ip[16];
        resolve_live_target_ip(live_target_ip);

        cJSON *o = cJSON_CreateObject();
        cJSON *arr = cJSON_AddArrayToObject(o, "links");
        xSemaphoreTake(s_lock, portMAX_DELAY);
        for (uint8_t i = 0; i < s_cfg->link_count; i++) {
            const char *url = s_cfg->links[i].url;
            char rewritten[CFG_LINK_URL_MAX_LEN + 24];
            if (live_target_ip[0] != '\0' && strncmp(url, "http://", 7) == 0) {
                const char *host_start = url + 7;
                const char *host_end = host_start;
                while (*host_end && *host_end != ':' && *host_end != '/' && *host_end != '?') {
                    host_end++;
                }
                snprintf(rewritten, sizeof(rewritten), "http://%s%s", live_target_ip, host_end);
                url = rewritten;
            }
            cJSON *l = cJSON_CreateObject();
            cJSON_AddStringToObject(l, "label", s_cfg->links[i].label);
            cJSON_AddStringToObject(l, "url", url);
            cJSON_AddItemToArray(arr, l);
        }
        xSemaphoreGive(s_lock);
        return send_cjson(req, "200 OK", o);
    }
    if (act == ROUTE_ADMIN_LOG) {
        uint32_t total_drops = 0;
        uint32_t drop_reasons[EVENT_LOG_MAX_REASONS];
        ring_log_get_drop_snapshot(&total_drops, drop_reasons);
        event_dns_entry_t *entries = (event_dns_entry_t *)calloc(EVENT_LOG_CAP, sizeof(*entries));
        uint32_t total_seen = 0;
        uint16_t n = entries ? ring_log_snapshot_dns(entries, EVENT_LOG_CAP, &total_seen) : 0u;

        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "uptimeSec", ring_log_uptime_sec());
        cJSON_AddNumberToObject(o, "totalDrops", total_drops);
        cJSON_AddItemToObject(o, "dropReasons", drop_reasons_to_cjson(drop_reasons));
        cJSON_AddNumberToObject(o, "dnsTotalSeen", total_seen);
        cJSON *arr = cJSON_AddArrayToObject(o, "dns");
        for (uint16_t i = 0; i < n; i++) {
            cJSON *it = cJSON_CreateObject();
            cJSON_AddNumberToObject(it, "t", entries[i].uptime_s);
            cJSON_AddStringToObject(it, "action", dns_action_name(entries[i].action));
            cJSON_AddStringToObject(it, "domain", entries[i].domain);
            cJSON_AddItemToArray(arr, it);
        }
        free(entries);
        return send_cjson(req, "200 OK", o);
    }
    if (act == ROUTE_ADMIN_UPSTREAM) {
        cJSON *o = cJSON_CreateObject();
        xSemaphoreTake(s_lock, portMAX_DELAY);
        cJSON_AddStringToObject(o, "ssid", s_cfg->sta_ssid);
        cJSON_AddBoolToObject(o, "configured", s_cfg->sta_ssid[0] != '\0');
        xSemaphoreGive(s_lock);
        return send_cjson(req, "200 OK", o);
    }
    if (act == ROUTE_ADMIN_POLICY) {
        char qbuf[48] = { 0 };
        char fmt[16] = { 0 };
        bool want_bin = (httpd_req_get_url_query_str(req, qbuf, sizeof(qbuf)) == ESP_OK &&
                         httpd_query_key_value(qbuf, "format", fmt, sizeof(fmt)) == ESP_OK &&
                         strcmp(fmt, "bin") == 0);
        if (want_bin) {
            const uint8_t *raw_ptr = NULL;
            size_t raw_len = 0;
            if (!policy_store_get_raw_active(&raw_ptr, &raw_len) || !raw_ptr || raw_len < POLICY_HEADER_SIZE) {
                return send_json(req, "404 Not Found", "{\"error\":\"No active policy\"}");
            }
            httpd_resp_set_type(req, "application/octet-stream");
            httpd_resp_set_hdr(req, "Cache-Control", "no-store");
            size_t off = 0;
            while (off < raw_len) {
                size_t chunk = (raw_len - off > 1024u) ? 1024u : (raw_len - off);
                if (httpd_resp_send_chunk(req, (const char *)(raw_ptr + off), (ssize_t)chunk) != ESP_OK) {
                    return ESP_FAIL;
                }
                off += chunk;
            }
            return httpd_resp_send_chunk(req, NULL, 0);
        }

        policy_view_t pv;
        bool has_pv = policy_store_get_active(&pv);
        bool truncated = has_pv && (
            pv.block_ip_count > 64u || pv.block_cidr_count > 64u || pv.block_domain_count > 256u ||
            pv.allow_ip_count > 64u || pv.allow_cidr_count > 64u || pv.allow_domain_count > 256u);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "generation", has_pv ? pv.generation : 0);
        cJSON_AddBoolToObject(o, "truncated", truncated);
        cJSON_AddNumberToObject(o, "blockIpCount", has_pv ? pv.block_ip_count : 0);
        cJSON_AddNumberToObject(o, "blockCidrCount", has_pv ? pv.block_cidr_count : 0);
        cJSON_AddNumberToObject(o, "blockDomainCount", has_pv ? pv.block_domain_count : 0);
        cJSON_AddNumberToObject(o, "allowIpCount", has_pv ? pv.allow_ip_count : 0);
        cJSON_AddNumberToObject(o, "allowCidrCount", has_pv ? pv.allow_cidr_count : 0);
        cJSON_AddNumberToObject(o, "allowDomainCount", has_pv ? pv.allow_domain_count : 0);
        cJSON_AddNumberToObject(o, "crc32", has_pv ? pv.crc32 : 0);
        if (has_pv) {
            cJSON_AddItemToObject(o, "block",
                                  policy_section_to_cjson(pv.block_ips, pv.block_ip_count,
                                                          pv.block_cidrs, pv.block_cidr_count,
                                                          pv.block_domains, pv.block_domain_bytes));
            cJSON_AddItemToObject(o, "allow",
                                  policy_section_to_cjson(pv.allow_ips, pv.allow_ip_count,
                                                          pv.allow_cidrs, pv.allow_cidr_count,
                                                          pv.allow_domains, pv.allow_domain_bytes));
        }
        return send_cjson(req, "200 OK", o);
    }
    if (act == ROUTE_ADMIN_CLIENTS) {
        cJSON *o = cJSON_CreateObject();
        cJSON *arr = cJSON_AddArrayToObject(o, "clients");
        xSemaphoreTake(s_lock, portMAX_DELAY);
        cJSON_AddStringToObject(o, "targetAlias", s_cfg->target_alias);
        for (uint8_t i = 0; i < s_cfg->reservation_count; i++) {
            const client_reservation_t *r = &s_cfg->reservations[i];
            cJSON *c = cJSON_CreateObject();
            char ip[16], mac[18];
            snprintf(ip, sizeof(ip), "%lu.%lu.%lu.%lu",
                     (unsigned long)((r->ip >> 24) & 0xFFu),
                     (unsigned long)((r->ip >> 16) & 0xFFu),
                     (unsigned long)((r->ip >> 8) & 0xFFu),
                     (unsigned long)(r->ip & 0xFFu));
            snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                     r->mac[0], r->mac[1], r->mac[2], r->mac[3], r->mac[4], r->mac[5]);
            cJSON_AddStringToObject(c, "ip", ip);
            cJSON_AddStringToObject(c, "mac", mac);
            cJSON_AddStringToObject(c, "name", r->name);
            cJSON_AddStringToObject(c, "profile",
                                    r->profile == CLIENT_PROFILE_PHONE ? "phone" :
                                    r->profile == CLIENT_PROFILE_DEV ? "dev" : "target");
            cJSON_AddItemToArray(arr, c);
        }
        xSemaphoreGive(s_lock);

        wifi_connected_client_t conn[WIFI_MAX_CONNECTED_CLIENTS];
        uint8_t conn_n = wifi_ap_sta_get_connected_clients(conn, WIFI_MAX_CONNECTED_CLIENTS);
        cJSON *conn_arr = cJSON_AddArrayToObject(o, "connected");
        for (uint8_t i = 0; i < conn_n; i++) {
            cJSON *item = cJSON_CreateObject();
            char mac[18];
            snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                     conn[i].mac[0], conn[i].mac[1], conn[i].mac[2],
                     conn[i].mac[3], conn[i].mac[4], conn[i].mac[5]);
            cJSON_AddStringToObject(item, "mac", mac);
            if (conn[i].ip != 0u) {
                char ip[16];
                format_ipv4_str(conn[i].ip, ip);
                cJSON_AddStringToObject(item, "ip", ip);
            } else {
                cJSON_AddStringToObject(item, "ip", "");
            }
            cJSON_AddItemToArray(conn_arr, item);
        }
        return send_cjson(req, "200 OK", o);
    }
    return send_route_denial(req, act);
}

static void refresh_net_hooks_locked(void) {
    wifi_status_t ws;
    wifi_ap_sta_get_status(&ws);
    policy_view_t pv;
    net_hooks_set_state(router_sm_gate_open(s_sm), s_cfg->firewall_mode, s_cfg->ap_ip, s_cfg->ap_mask,
                        ws.sta_connected, ws.sta_ip, ws.sta_mask,
                        policy_store_get_active(&pv) ? &pv : NULL);
}

static esp_err_t dispatch_mutate(httpd_req_t *req, http_method_t method, const char *path) {
    session_slot_t *sess = NULL;
    http_route_action_t act = classify_req(req, method, path, false, &sess);

    if (act == ROUTE_AUTH_LOGIN) {
        bool pw_req = config_nvs_get_password_required();
        uint32_t t_now = now_ms();
        if (pw_req && (int32_t)(t_now - s_login_lock_until_ms) < 0) {
            return send_json(req, "429 Too Many Requests",
                             "{\"error\":\"Too many failed attempts; wait a moment and retry\"}");
        }
        cJSON *body = NULL;
        if (parse_json_body(req, &body) != ESP_OK) {
            ESP_LOGW(TAG, "Login: invalid/oversized JSON body (content_len=%u)", (unsigned)req->content_len);
            return ESP_OK;
        }
        const cJSON *pw = cJSON_GetObjectItem(body, "password");
        bool is_str = cJSON_IsString(pw);
        bool ok = !pw_req || (is_str && config_nvs_verify_admin_password(pw->valuestring));
        ESP_LOGI(TAG, "Login attempt: pw_req=%d is_str=%d ok=%d",
                 pw_req ? 1 : 0, is_str ? 1 : 0, ok ? 1 : 0);
        cJSON_Delete(body);
        if (!ok) {
            s_login_fails++;
            if (s_login_fails >= LOGIN_FAIL_LIMIT) {
                uint32_t shift = s_login_fails - LOGIN_FAIL_LIMIT;
                if (shift > 5u) shift = 5u;
                uint32_t delay = 1000u << shift;
                if (delay > LOGIN_MAX_DELAY_MS) delay = LOGIN_MAX_DELAY_MS;
                s_login_lock_until_ms = now_ms() + delay;
            }
            return send_json(req, "401 Unauthorized", "{\"error\":\"Invalid password\"}");
        }
        s_login_fails = 0;
        s_login_lock_until_ms = 0;
        char cookie_hdr[96];
        session_slot_t *slot = issue_session(req, cookie_hdr, sizeof(cookie_hdr));

        cJSON *resp = cJSON_CreateObject();
        cJSON_AddBoolToObject(resp, "ok", true);
        cJSON_AddBoolToObject(resp, "passwordRequired", pw_req);
        cJSON_AddBoolToObject(resp, "hasPassword", config_nvs_has_admin_password());
        cJSON_AddStringToObject(resp, "csrfToken", slot->csrf);
        return send_cjson(req, "200 OK", resp);
    }

    if (act != ROUTE_AUTH_LOGOUT && act != ROUTE_AUTH_PASSWORD &&
        act != ROUTE_ADMIN_INTERNET && act != ROUTE_ADMIN_MODE &&
        act != ROUTE_ADMIN_TRAINING &&
        act != ROUTE_ADMIN_UPSTREAM && act != ROUTE_ADMIN_SCAN && act != ROUTE_ADMIN_POLICY &&
        act != ROUTE_ADMIN_LINKS && act != ROUTE_ADMIN_LINKS_PROBE &&
        act != ROUTE_ADMIN_CLIENTS && act != ROUTE_ADMIN_PORTAL &&
        act != ROUTE_ADMIN_OPTIONS &&
        act != ROUTE_ADMIN_LOG_CLEAR) {
        return send_route_denial(req, act);
    }

    if (act == ROUTE_ADMIN_LOG_CLEAR) {
        ring_log_clear();
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_LINKS_PROBE) {
        char live_target_ip[16];
        resolve_live_target_ip(live_target_ip);

        target_link_t *links_copy = (target_link_t *)calloc(CFG_MAX_LINKS, sizeof(target_link_t));
        if (!links_copy) {
            return send_json(req, "500 Internal Server Error", "{\"error\":\"OOM\"}");
        }
        uint8_t count = 0;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        count = s_cfg->link_count <= CFG_MAX_LINKS ? s_cfg->link_count : CFG_MAX_LINKS;
        memcpy(links_copy, s_cfg->links, (size_t)count * sizeof(target_link_t));
        xSemaphoreGive(s_lock);

        cJSON *o = cJSON_CreateObject();
        cJSON *arr = cJSON_AddArrayToObject(o, "results");
        for (uint8_t i = 0; i < count; i++) {
            char host[CFG_HOST_MAX_LEN + 1];
            uint16_t port = 0;
            if (!config_parse_link_endpoint(links_copy[i].url, host, sizeof(host), &port)) {
                continue;
            }
            const char *probe_host = (live_target_ip[0] != '\0' && strncmp(links_copy[i].url, "http://", 7) == 0)
                                         ? live_target_ip
                                         : host;
            uint32_t ip_host = 0;
            uint32_t ms = 0;
            bool open = ipv4_parse(probe_host, &ip_host) && probe_tcp_port(ip_host, port, 200u, &ms);
            cJSON *it = cJSON_CreateObject();
            cJSON_AddStringToObject(it, "label", links_copy[i].label);
            cJSON_AddStringToObject(it, "host", probe_host);
            cJSON_AddNumberToObject(it, "port", port);
            cJSON_AddBoolToObject(it, "open", open);
            cJSON_AddNumberToObject(it, "latencyMs", ms);
            cJSON_AddItemToArray(arr, it);
        }
        free(links_copy);
        return send_cjson(req, "200 OK", o);
    }

    if (act == ROUTE_AUTH_LOGOUT) {
        if (sess) memset(sess, 0, sizeof(*sess));
        httpd_resp_set_hdr(req, "Set-Cookie", "sid=; Max-Age=0; HttpOnly; SameSite=Strict; Path=/");
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_SCAN) {
        wifi_scan_entry_t list[WIFI_SCAN_MAX_RESULTS];
        uint16_t n = wifi_ap_sta_scan(list, WIFI_SCAN_MAX_RESULTS);
        cJSON *o = cJSON_CreateObject();
        cJSON *arr = cJSON_AddArrayToObject(o, "networks");
        for (uint16_t i = 0; i < n; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "ssid", list[i].ssid);
            cJSON_AddNumberToObject(item, "channel", list[i].channel);
            cJSON_AddNumberToObject(item, "rssi", list[i].rssi);
            cJSON_AddItemToArray(arr, item);
        }
        return send_cjson(req, "200 OK", o);
    }

    /* Streaming binary policy upload (1 KiB chunk buffer — zero 64 KiB heap spike) */
    char ct[48] = { 0 };
    if (act == ROUTE_ADMIN_POLICY &&
        httpd_req_get_hdr_value_str(req, "Content-Type", ct, sizeof(ct)) == ESP_OK &&
        strstr(ct, "application/octet-stream") != NULL) {
        size_t total = req->content_len;
        if (total < POLICY_HEADER_SIZE || total > POLICY_SLOT_SIZE) {
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid policy size\"}");
        }
        /* Read & validate 40-byte header BEFORE erasing the inactive 64 KiB flash slot */
        uint8_t hdr[POLICY_HEADER_SIZE];
        size_t hgot = 0;
        while (hgot < POLICY_HEADER_SIZE) {
            int n = httpd_req_recv(req, (char *)(hdr + hgot), POLICY_HEADER_SIZE - hgot);
            if (n <= 0) {
                return send_json(req, "400 Bad Request", "{\"error\":\"Truncated policy header\"}");
            }
            hgot += (size_t)n;
        }
        if (policy_read_u32_le(hdr + 0) != POLICY_MAGIC ||
            policy_read_u16_le(hdr + 4) != POLICY_VERSION ||
            policy_read_u32_le(hdr + 12) != (uint32_t)(total - POLICY_HEADER_SIZE)) {
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid policy header; flash untouched\"}");
        }
        policy_slot_t target = POLICY_SLOT_NONE;
        if (!policy_store_begin_stream(total, &target) ||
            !policy_store_write_stream(target, 0, hdr, POLICY_HEADER_SIZE)) {
            return send_json(req, "400 Bad Request", "{\"error\":\"Policy flash erase/write failed\"}");
        }
        uint8_t chunk[1024];
        size_t off = POLICY_HEADER_SIZE;
        bool write_ok = true;
        while (off < total) {
            size_t want = (total - off > sizeof(chunk)) ? sizeof(chunk) : (total - off);
            int n = httpd_req_recv(req, (char *)chunk, want);
            if (n <= 0 || !policy_store_write_stream(target, off, chunk, (size_t)n)) {
                write_ok = false;
                break;
            }
            off += (size_t)n;
        }
        if (!write_ok || !policy_store_commit_stream(target, total)) {
            return send_json(req, "400 Bad Request", "{\"error\":\"Policy validation failed; previous policy retained\"}");
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        router_sm_actions_t a = router_sm_handle_event(s_sm, ROUTER_EVT_POLICY_VALID);
        if (s_apply_cb) s_apply_cb(&a);
        /* Always refresh net_hooks snapshot even when state did not transition */
        refresh_net_hooks_locked();
        xSemaphoreGive(s_lock);
        dns_proxy_flush_cache();
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddNumberToObject(o, "generation", policy_read_u32_le(hdr + 8));
        return send_cjson(req, "200 OK", o);
    }

    cJSON *body = NULL;
    if (parse_json_body(req, &body) != ESP_OK) return ESP_OK;

    if (act == ROUTE_AUTH_PASSWORD) {
        const cJSON *req_flag = cJSON_GetObjectItem(body, "requirePassword");
        if (cJSON_IsBool(req_flag)) {
            bool want_req = cJSON_IsTrue(req_flag);
            cJSON_Delete(body);
            if (want_req && !config_nvs_has_admin_password()) {
                return send_json(req, "400 Bad Request",
                                 "{\"error\":\"Set an admin password first before enabling password protection\"}");
            }
            if (!config_nvs_set_password_required(want_req)) {
                return send_json(req, "500 Internal Server Error", "{\"error\":\"Failed to save auth setting\"}");
            }
            cJSON *o = cJSON_CreateObject();
            cJSON_AddBoolToObject(o, "ok", true);
            cJSON_AddBoolToObject(o, "passwordRequired", want_req);
            return send_cjson(req, "200 OK", o);
        }
        const cJSON *cur_pw = cJSON_GetObjectItem(body, "currentPassword");
        const cJSON *new_pw = cJSON_GetObjectItem(body, "newPassword");
        if (!cJSON_IsString(cur_pw) || !cJSON_IsString(new_pw)) {
            cJSON_Delete(body);
            return send_json(req, "400 Bad Request", "{\"error\":\"Missing password fields\"}");
        }
        size_t new_len = strlen(new_pw->valuestring);
        if (new_len < 4 || new_len > 64) {
            cJSON_Delete(body);
            return send_json(req, "400 Bad Request", "{\"error\":\"New password must be 4-64 characters\"}");
        }
        if (!config_nvs_verify_admin_password(cur_pw->valuestring)) {
            cJSON_Delete(body);
            return send_json(req, "401 Unauthorized", "{\"error\":\"Current password is incorrect\"}");
        }
        bool saved = config_nvs_set_admin_password(new_pw->valuestring);
        cJSON_Delete(body);
        if (!saved) {
            return send_json(req, "500 Internal Server Error", "{\"error\":\"Failed to save password in NVS\"}");
        }
        /* Invalidate all other sessions after a password change */
        for (int i = 0; i < MAX_SESSIONS; i++) {
            if (&s_sessions[i] != sess) {
                memset(&s_sessions[i], 0, sizeof(s_sessions[i]));
            }
        }
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_INTERNET) {
        const cJSON *en = cJSON_GetObjectItem(body, "enabled");
        bool want_on = cJSON_IsTrue(en);
        cJSON_Delete(body);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (want_on && s_cfg->require_hw_switch && !gpio_switch_is_on()) {
            xSemaphoreGive(s_lock);
            return send_json(req, "409 Conflict", "{\"error\":\"Physical switch is OFF\"}");
        }
        if (want_on && s_cfg->sta_ssid[0] == '\0') {
            xSemaphoreGive(s_lock);
            return send_json(req, "409 Conflict", "{\"error\":\"Configure an upstream Wi-Fi AP first\"}");
        }
        if (want_on && !s_cfg->require_hw_switch && !s_sm->switch_on) {
            gpio_switch_force_on();
            router_sm_actions_t a_sw = router_sm_handle_event(s_sm, ROUTER_EVT_SWITCH_ON);
            if (s_apply_cb) s_apply_cb(&a_sw);
        }
        router_sm_actions_t a = router_sm_handle_event(
            s_sm, want_on ? ROUTER_EVT_WEB_INTERNET_ON : ROUTER_EVT_WEB_INTERNET_OFF);
        if (s_apply_cb) s_apply_cb(&a);
        if (!want_on && !s_cfg->require_hw_switch) {
            gpio_switch_force_off();
            router_sm_actions_t a_sw = router_sm_handle_event(s_sm, ROUTER_EVT_SWITCH_OFF);
            if (s_apply_cb) s_apply_cb(&a_sw);
        }
        if (s_cfg->persist_internet_state) {
            s_cfg->web_internet_enabled = want_on;
            config_nvs_save(s_cfg);
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "state", router_state_name(s_sm->state));
        cJSON_AddBoolToObject(o, "webInternetOn", s_sm->web_internet_on);
        xSemaphoreGive(s_lock);
        return send_cjson(req, "200 OK", o);
    }

    if (act == ROUTE_ADMIN_OPTIONS) {
        const cJSON *persist_j = cJSON_GetObjectItem(body, "persistInternet");
        const cJSON *req_hw_j = cJSON_GetObjectItem(body, "requireHwSwitch");
        const cJSON *rdns_j = cJSON_GetObjectItem(body, "reverseDnsFilter");
        const cJSON *saver_j = cJSON_GetObjectItem(body, "oledScreensaver");
        const cJSON *tronly_j = cJSON_GetObjectItem(body, "oledTrafficOnly");
        const cJSON *showalw_j = cJSON_GetObjectItem(body, "oledShowAllowed");
        const cJSON *sw_gpio_j = cJSON_GetObjectItem(body, "switchGpio");
        bool has_persist = cJSON_IsBool(persist_j);
        bool has_req_hw = cJSON_IsBool(req_hw_j);
        bool has_rdns = cJSON_IsBool(rdns_j);
        bool has_saver = cJSON_IsBool(saver_j);
        bool has_tronly = cJSON_IsBool(tronly_j);
        bool has_showalw = cJSON_IsBool(showalw_j);
        bool has_sw_gpio = cJSON_IsNumber(sw_gpio_j);
        if (!has_persist && !has_req_hw && !has_rdns && !has_saver && !has_tronly && !has_showalw && !has_sw_gpio) {
            cJSON_Delete(body);
            return send_json(req, "400 Bad Request", "{\"error\":\"No option fields supplied\"}");
        }
        bool want_persist = has_persist && cJSON_IsTrue(persist_j);
        bool want_req_hw = has_req_hw && cJSON_IsTrue(req_hw_j);
        bool want_rdns = has_rdns && cJSON_IsTrue(rdns_j);
        bool want_saver = has_saver && cJSON_IsTrue(saver_j);
        bool want_tronly = has_tronly && cJSON_IsTrue(tronly_j);
        bool want_showalw = has_showalw && cJSON_IsTrue(showalw_j);
        int want_sw_gpio = has_sw_gpio ? sw_gpio_j->valueint : -1;
        cJSON_Delete(body);

        if (has_sw_gpio) {
#if !BOARD_NET_SWITCH_CONFIGURABLE
            return send_json(req, "400 Bad Request", "{\"error\":\"Button GPIO is fixed on this board\"}");
#else
            if (!gpio_switch_is_valid_pin(want_sw_gpio)) {
                return send_json(req, "400 Bad Request", "{\"error\":\"Invalid or reserved GPIO pin\"}");
            }
#endif
        }

        xSemaphoreTake(s_lock, portMAX_DELAY);
#if BOARD_NET_SWITCH_CONFIGURABLE
        if (has_sw_gpio) {
            int prev_pin = gpio_switch_get_pin();
            if (!gpio_switch_set_pin(want_sw_gpio)) {
                xSemaphoreGive(s_lock);
                return send_json(req, "500 Internal Server Error",
                                 "{\"error\":\"Failed to configure switch GPIO\"}");
            }
            s_cfg->switch_gpio = (int8_t)want_sw_gpio;
            if (want_sw_gpio != prev_pin) {
                router_sm_actions_t sw_off = router_sm_handle_event(s_sm, ROUTER_EVT_SWITCH_OFF);
                if (s_apply_cb) s_apply_cb(&sw_off);
            }
        }
#endif
        if (has_persist) {
            s_cfg->persist_internet_state = want_persist;
            s_cfg->web_internet_enabled = want_persist ? s_sm->web_internet_on : false;
        }
        if (has_req_hw) {
            s_cfg->require_hw_switch = want_req_hw;
        }
        if (has_rdns) {
            s_cfg->reverse_dns_filter = want_rdns;
            net_hooks_set_reverse_dns(want_rdns);
        }
        if (has_saver) {
            s_cfg->oled_screensaver = want_saver;
        }
        if (has_tronly) {
            s_cfg->oled_traffic_only = want_tronly;
        }
        if (has_showalw) {
            s_cfg->oled_show_allowed = want_showalw;
        }
        config_nvs_save(s_cfg);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddBoolToObject(o, "persistInternet", s_cfg->persist_internet_state);
        cJSON_AddBoolToObject(o, "requireHwSwitch", s_cfg->require_hw_switch);
        cJSON_AddBoolToObject(o, "switchConfigurable", BOARD_NET_SWITCH_CONFIGURABLE != 0);
        cJSON_AddNumberToObject(o, "switchGpio", gpio_switch_get_pin());
        cJSON_AddBoolToObject(o, "reverseDnsFilter", s_cfg->reverse_dns_filter);
        cJSON_AddBoolToObject(o, "oledPresent", display_oled_is_present());
        cJSON_AddBoolToObject(o, "oledScreensaver", s_cfg->oled_screensaver);
        cJSON_AddBoolToObject(o, "oledTrafficOnly", s_cfg->oled_traffic_only);
        cJSON_AddBoolToObject(o, "oledShowAllowed", s_cfg->oled_show_allowed);
        cJSON_AddStringToObject(o, "state", router_state_name(s_sm->state));
        cJSON_AddBoolToObject(o, "webInternetOn", s_sm->web_internet_on);
        xSemaphoreGive(s_lock);
        return send_cjson(req, "200 OK", o);
    }

    if (act == ROUTE_ADMIN_TRAINING) {
        const cJSON *en = cJSON_GetObjectItem(body, "enabled");
        bool want = cJSON_IsTrue(en);
        cJSON_Delete(body);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        bool has_target = has_target_pinned_locked();
        xSemaphoreGive(s_lock);
        if (want && !has_target) {
            return send_json(req, "409 Conflict",
                             "{\"error\":\"Pin a target device first before enabling Training Mode\"}");
        }
        dns_proxy_set_training_mode(want);
        (void)config_nvs_set_training_mode(want);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "trainingMode", want);
        return send_cjson(req, "200 OK", o);
    }

    if (act == ROUTE_ADMIN_MODE) {
        const cJSON *m = cJSON_GetObjectItem(body, "mode");
        firewall_mode_t next;
        if (cJSON_IsString(m) && strcmp(m->valuestring, "allowlist") == 0) next = FIREWALL_MODE_ALLOWLIST;
        else if (cJSON_IsString(m) && strcmp(m->valuestring, "blocklist") == 0) next = FIREWALL_MODE_BLOCKLIST;
        else { cJSON_Delete(body); return send_json(req, "400 Bad Request", "{\"error\":\"Invalid mode\"}"); }
        cJSON_Delete(body);

        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_cfg->firewall_mode = next;
        config_nvs_save(s_cfg);
        dns_proxy_update_mode(router_sm_gate_open(s_sm), s_cfg->firewall_mode, s_cfg->portal_mode);
        dns_proxy_flush_cache();
        refresh_net_hooks_locked();
        xSemaphoreGive(s_lock);
        return send_json(req, "200 OK",
                         next == FIREWALL_MODE_ALLOWLIST ? "{\"firewallMode\":\"allowlist\"}"
                                                         : "{\"firewallMode\":\"blocklist\"}");
    }

    if (act == ROUTE_ADMIN_PORTAL) {
        const cJSON *m = cJSON_GetObjectItem(body, "mode");
        portal_mode_t next;
        if (cJSON_IsString(m) && strcmp(m->valuestring, "off") == 0) next = PORTAL_MODE_OFF;
        else if (cJSON_IsString(m) && strcmp(m->valuestring, "exp-204") == 0) next = PORTAL_MODE_EXP_204;
        else if (cJSON_IsString(m) && strcmp(m->valuestring, "auto-popup") == 0) next = PORTAL_MODE_AUTO_POPUP;
        else { cJSON_Delete(body); return send_json(req, "400 Bad Request", "{\"error\":\"Invalid portal mode\"}"); }
        cJSON_Delete(body);

        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_cfg->portal_mode = next;
        config_nvs_save(s_cfg);
        dns_proxy_update_mode(router_sm_gate_open(s_sm), s_cfg->firewall_mode, s_cfg->portal_mode);
        xSemaphoreGive(s_lock);
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_UPSTREAM) {
        const cJSON *ssid = cJSON_GetObjectItem(body, "ssid");
        const cJSON *psk = cJSON_GetObjectItem(body, "psk");
        const cJSON *clear_psk = cJSON_GetObjectItem(body, "clearPsk");
        if (!cJSON_IsString(ssid) || strlen(ssid->valuestring) > CFG_SSID_MAX_LEN) {
            cJSON_Delete(body);
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid SSID\"}");
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_tmp_cfg = *s_cfg;
        strncpy(s_tmp_cfg.sta_ssid, ssid->valuestring, CFG_SSID_MAX_LEN);
        s_tmp_cfg.sta_ssid[CFG_SSID_MAX_LEN] = '\0';
        if (cJSON_IsTrue(clear_psk)) {
            s_tmp_cfg.sta_psk[0] = '\0';
        } else if (cJSON_IsString(psk) && psk->valuestring[0] != '\0') {
            strncpy(s_tmp_cfg.sta_psk, psk->valuestring, CFG_PSK_MAX_LEN);
            s_tmp_cfg.sta_psk[CFG_PSK_MAX_LEN] = '\0';
        }
        cJSON_Delete(body);
        if (config_validate(&s_tmp_cfg) != CFG_OK) {
            xSemaphoreGive(s_lock);
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid upstream config\"}");
        }
        *s_cfg = s_tmp_cfg;
        config_nvs_save(s_cfg);
        router_sm_actions_t a = router_sm_handle_event(
            s_sm, s_cfg->sta_ssid[0] ? ROUTER_EVT_STA_CONFIGURED : ROUTER_EVT_STA_CLEARED);
        if (s_apply_cb) s_apply_cb(&a);
        xSemaphoreGive(s_lock);
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_LINKS) {
        const cJSON *arr = cJSON_GetObjectItem(body, "links");
        if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) > CFG_MAX_LINKS) {
            cJSON_Delete(body);
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid links list\"}");
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_tmp_cfg = *s_cfg;
        s_tmp_cfg.link_count = 0;
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            const cJSON *lbl = cJSON_GetObjectItem(it, "label");
            const cJSON *url = cJSON_GetObjectItem(it, "url");
            if (!cJSON_IsString(lbl) || !cJSON_IsString(url) ||
                strlen(lbl->valuestring) > CFG_LINK_LABEL_MAX_LEN ||
                strlen(url->valuestring) > CFG_LINK_URL_MAX_LEN) {
                xSemaphoreGive(s_lock);
                cJSON_Delete(body);
                return send_json(req, "400 Bad Request", "{\"error\":\"Invalid link entry\"}");
            }
            strcpy(s_tmp_cfg.links[s_tmp_cfg.link_count].label, lbl->valuestring);
            strcpy(s_tmp_cfg.links[s_tmp_cfg.link_count].url, url->valuestring);
            s_tmp_cfg.link_count++;
        }
        cJSON_Delete(body);
        if (config_validate(&s_tmp_cfg) != CFG_OK) {
            xSemaphoreGive(s_lock);
            return send_json(req, "400 Bad Request", "{\"error\":\"Unsafe or invalid link URL\"}");
        }
        *s_cfg = s_tmp_cfg;
        config_nvs_save(s_cfg);
        xSemaphoreGive(s_lock);
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_CLIENTS) {
        const cJSON *arr = cJSON_GetObjectItem(body, "clients");
        const cJSON *alias_j = cJSON_GetObjectItem(body, "targetAlias");
        if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) > CFG_MAX_RESERVATIONS) {
            cJSON_Delete(body);
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid clients list\"}");
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_tmp_cfg = *s_cfg;
        if (cJSON_IsString(alias_j)) {
            if (strlen(alias_j->valuestring) > CFG_HOST_MAX_LEN) {
                xSemaphoreGive(s_lock);
                cJSON_Delete(body);
                return send_json(req, "400 Bad Request", "{\"error\":\"Invalid target alias\"}");
            }
            strncpy(s_tmp_cfg.target_alias, alias_j->valuestring, CFG_HOST_MAX_LEN);
            s_tmp_cfg.target_alias[CFG_HOST_MAX_LEN] = '\0';
        }
        s_tmp_cfg.reservation_count = 0;
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            const cJSON *ip_j = cJSON_GetObjectItem(it, "ip");
            const cJSON *mac_j = cJSON_GetObjectItem(it, "mac");
            const cJSON *name_j = cJSON_GetObjectItem(it, "name");
            const cJSON *prof_j = cJSON_GetObjectItem(it, "profile");
            uint32_t ip = 0;
            uint8_t mac[6];
            if (!cJSON_IsString(ip_j) || !ipv4_parse(ip_j->valuestring, &ip) ||
                !cJSON_IsString(mac_j) || !parse_mac_strict(mac_j->valuestring, mac)) {
                xSemaphoreGive(s_lock);
                cJSON_Delete(body);
                return send_json(req, "400 Bad Request", "{\"error\":\"Invalid client entry\"}");
            }
            client_reservation_t *r = &s_tmp_cfg.reservations[s_tmp_cfg.reservation_count++];
            r->ip = ip;
            memcpy(r->mac, mac, 6);
            if (!cJSON_IsString(prof_j) || strcmp(prof_j->valuestring, "target") == 0) {
                r->profile = CLIENT_PROFILE_TARGET;
            } else if (strcmp(prof_j->valuestring, "phone") == 0) {
                r->profile = CLIENT_PROFILE_PHONE;
            } else if (strcmp(prof_j->valuestring, "dev") == 0) {
                r->profile = CLIENT_PROFILE_DEV;
            } else {
                xSemaphoreGive(s_lock);
                cJSON_Delete(body);
                return send_json(req, "400 Bad Request", "{\"error\":\"Invalid client profile (use target, phone, or dev)\"}");
            }
            if (cJSON_IsString(name_j)) {
                strncpy(r->name, name_j->valuestring, CFG_CLIENT_NAME_MAX_LEN);
                r->name[CFG_CLIENT_NAME_MAX_LEN] = '\0';
            }
        }
        cJSON_Delete(body);
        if (config_validate(&s_tmp_cfg) != CFG_OK) {
            xSemaphoreGive(s_lock);
            return send_json(req, "400 Bad Request", "{\"error\":\"Invalid client reservation or target alias\"}");
        }
        *s_cfg = s_tmp_cfg;
        config_nvs_save(s_cfg);
        dns_proxy_update_config(s_cfg);
        if (!has_target_pinned_locked() && dns_proxy_get_training_mode()) {
            dns_proxy_set_training_mode(false);
            (void)config_nvs_set_training_mode(false);
        }
        xSemaphoreGive(s_lock);
        return send_json(req, "200 OK", "{\"ok\":true}");
    }

    if (act == ROUTE_ADMIN_POLICY) {
        policy_section_input_t *blk = (policy_section_input_t *)calloc(1, sizeof(*blk));
        policy_section_input_t *alw = (policy_section_input_t *)calloc(1, sizeof(*alw));
        const char *err_msg = "Invalid policy entries";
        bool ok = blk && alw &&
                  add_json_section(cJSON_GetObjectItem(body, "block"), blk, &err_msg) &&
                  add_json_section(cJSON_GetObjectItem(body, "allow"), alw, &err_msg);
        if (!blk || !alw) {
            err_msg = "Out of memory staging policy";
        }
        /* Free parsed JSON tree BEFORE allocating the compiled binary buffer to reduce peak heap */
        cJSON_Delete(body);
        size_t bin_len = 0;
        size_t bin_cap = 0;
        uint8_t *bin = NULL;
        policy_view_t cur;
        bool has_cur = policy_store_get_active(&cur);
        uint32_t next_gen = has_cur ? (cur.generation + 1u) : 1u;
        if (ok) {
            bin_cap = POLICY_HEADER_SIZE +
                      (size_t)blk->ip_count * 4u + (size_t)blk->cidr_count * 8u + (size_t)blk->domain_pool_used +
                      (size_t)alw->ip_count * 4u + (size_t)alw->cidr_count * 8u + (size_t)alw->domain_pool_used + 64u;
            if (bin_cap > POLICY_SLOT_SIZE) {
                err_msg = policy_build_err_msg(POLICY_BUILD_ERR_OVERFLOW);
                ok = false;
            } else {
                bin = (uint8_t *)malloc(bin_cap);
                if (!bin) {
                    err_msg = "Out of memory compiling policy";
                    ok = false;
                }
            }
        }
        if (ok) {
            policy_build_error_t be = policy_build_binary(next_gen, blk, alw, bin, bin_cap, &bin_len);
            if (be != POLICY_BUILD_OK) {
                err_msg = policy_build_err_msg(be);
                ok = false;
            } else if (!policy_store_update_binary(bin, bin_len)) {
                err_msg = "Flash policy write/verify failed; previous policy retained";
                ok = false;
            }
        }
        free(blk);
        free(alw);
        free(bin);
        if (!ok) {
            cJSON *e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "error", err_msg);
            return send_cjson(req, "400 Bad Request", e);
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        router_sm_actions_t a = router_sm_handle_event(s_sm, ROUTER_EVT_POLICY_VALID);
        if (s_apply_cb) s_apply_cb(&a);
        /* Always refresh net_hooks snapshot so it never holds pointers into an erased flash slot */
        refresh_net_hooks_locked();
        xSemaphoreGive(s_lock);
        dns_proxy_flush_cache();
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddNumberToObject(o, "generation", next_gen);
        return send_cjson(req, "200 OK", o);
    }

    cJSON_Delete(body);
    return send_json(req, "404 Not Found", "{\"error\":\"Not Found\"}");
}

static esp_err_t handle_any(httpd_req_t *req) {
    if (!req_arrived_on_ap(req)) {
        ESP_LOGW(TAG, "Rejected non-AP request uri=%s", req->uri);
        return send_json(req, "403 Forbidden", "{\"error\":\"AP interface only\"}");
    }
    char path[128];
    strip_query(req->uri, path, sizeof(path));

    if (req->method == HTTP_GET) {
        return dispatch_get(req, path);
    }
    if (req->method == HTTP_POST) {
        return dispatch_mutate(req, HTTP_METHOD_POST, path);
    }
    if (req->method == HTTP_PUT) {
        return dispatch_mutate(req, HTTP_METHOD_PUT, path);
    }
    return send_json(req, "404 Not Found", "{\"error\":\"Not Found\"}");
}

void http_portal_start(router_config_t *cfg,
                       router_sm_t *sm,
                       SemaphoreHandle_t state_lock,
                       http_apply_sm_fn apply_cb) {
    s_cfg = cfg;
    s_sm = sm;
    s_lock = state_lock;
    s_apply_cb = apply_cb;

    httpd_config_t hcfg = HTTPD_DEFAULT_CONFIG();
    hcfg.max_open_sockets = 4;
    hcfg.max_uri_handlers = 16;
    hcfg.lru_purge_enable = true;
    hcfg.stack_size = 8192;
    hcfg.uri_match_fn = httpd_uri_match_wildcard;

    if (httpd_start(&s_server, &hcfg) != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server start failed");
        return;
    }

    /* Register fork/profile routes BEFORE the catch-all wildcard handlers so they match first. */
    profile_register_http_routes(s_server);

    static const httpd_uri_t u_get  = { .uri = "/*", .method = HTTP_GET,  .handler = handle_any };
    static const httpd_uri_t u_post = { .uri = "/*", .method = HTTP_POST, .handler = handle_any };
    static const httpd_uri_t u_put  = { .uri = "/*", .method = HTTP_PUT,  .handler = handle_any };
    httpd_register_uri_handler(s_server, &u_get);
    httpd_register_uri_handler(s_server, &u_post);
    httpd_register_uri_handler(s_server, &u_put);
    ESP_LOGI(TAG, "HTTP portal/admin server started (AP-only ingress check)");
}
