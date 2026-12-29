#include "http_security.h"

#include <ctype.h>
#include <string.h>

bool http_sec_constant_time_eq(const uint8_t *a, const uint8_t *b, size_t len) {
    if (!a || !b) {
        return false;
    }
    uint8_t diff = 0;
    for (size_t i = 0; i < len; i++) {
        diff |= (uint8_t)(a[i] ^ b[i]);
    }
    return diff == 0;
}

static bool ascii_ieq_n(const char *a, const char *b, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
            return false;
        }
    }
    return true;
}

static bool match_host_only(const char *host, size_t host_len, const char *allowed) {
    if (!allowed || *allowed == '\0') {
        return false;
    }
    size_t allowed_len = strlen(allowed);
    if (host_len != allowed_len) {
        return false;
    }
    return ascii_ieq_n(host, allowed, host_len);
}

static bool valid_port_suffix(const char *port_str) {
    if (*port_str == '\0') {
        return false;
    }
    uint32_t port = 0;
    for (const char *p = port_str; *p; p++) {
        if (*p < '0' || *p > '9') {
            return false;
        }
        port = port * 10u + (uint32_t)(*p - '0');
        if (port > 65535u) {
            return false;
        }
    }
    return port == 80u;
}

bool http_sec_host_allowed(const char *host_hdr, const char *ap_ip_str, const char *admin_hostname) {
    if (!host_hdr || *host_hdr == '\0') {
        return false;
    }

    const char *colon = strchr(host_hdr, ':');
    size_t host_len = strlen(host_hdr);

    if (colon) {
        /* Reject multiple colons (IPv6 / malformed) */
        if (strchr(colon + 1, ':') != NULL) {
            return false;
        }
        if (!valid_port_suffix(colon + 1)) {
            return false;
        }
        host_len = (size_t)(colon - host_hdr);
    }

    if (host_len == 0) {
        return false;
    }

    return match_host_only(host_hdr, host_len, ap_ip_str) ||
           match_host_only(host_hdr, host_len, admin_hostname);
}

bool http_sec_origin_allowed(const char *origin_hdr, const char *ap_ip_str, const char *admin_hostname) {
    if (!origin_hdr || *origin_hdr == '\0') {
        return false;
    }
    if (strncmp(origin_hdr, "http://", 7) != 0) {
        return false;
    }
    const char *host_part = origin_hdr + 7;
    /* Reject path, query, fragment, or userinfo in Origin */
    if (strpbrk(host_part, "/?#@") != NULL) {
        return false;
    }
    return http_sec_host_allowed(host_part, ap_ip_str, admin_hostname);
}

bool http_sec_csrf_valid(const char *expected_token, const char *provided_token) {
    if (!expected_token || !provided_token) {
        return false;
    }
    size_t exp_len = strlen(expected_token);
    size_t prov_len = strlen(provided_token);
    if (exp_len == 0 || exp_len != prov_len) {
        return false;
    }
    return http_sec_constant_time_eq((const uint8_t *)expected_token,
                                     (const uint8_t *)provided_token,
                                     exp_len);
}

bool http_sec_session_valid(const char *expected_token,
                            const char *provided_token,
                            uint32_t created_ms,
                            uint32_t ttl_ms,
                            uint32_t now_ms) {
    if (ttl_ms == 0u) {
        return false;
    }
    if (!http_sec_csrf_valid(expected_token, provided_token)) {
        return false;
    }
    uint32_t elapsed = now_ms - created_ms; /* Wrap-safe unsigned diff */
    return elapsed < ttl_ms;
}
