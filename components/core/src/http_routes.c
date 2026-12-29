#include "http_routes.h"
#include "http_security.h"

#include <string.h>

static bool is_path(const char *a, const char *b) {
    return a && b && strcmp(a, b) == 0;
}

bool http_routes_is_captive_probe(const char *path) {
    if (!path) {
        return false;
    }
    return is_path(path, "/generate_204") ||
           is_path(path, "/gen_204") ||
           is_path(path, "/hotspot-detect.html") ||
           is_path(path, "/canonical.html") ||
           is_path(path, "/ncsi.txt") ||
           is_path(path, "/connecttest.txt");
}

http_route_action_t http_routes_dispatch(const http_route_req_t *req) {
    if (!req || !req->path) {
        return ROUTE_NOT_FOUND;
    }

    /* 1. Handle connectivity/captive probes before Host allowlist (probes carry foreign hosts!) */
    if (req->method == HTTP_METHOD_GET && http_routes_is_captive_probe(req->path)) {
        /* Never spoof portal/204 responses for the target device */
        if (req->client_profile == CLIENT_PROFILE_TARGET ||
            req->portal_mode == PORTAL_MODE_OFF) {
            return ROUTE_NOT_FOUND;
        }
        if (req->portal_mode == PORTAL_MODE_EXP_204) {
            return ROUTE_PORTAL_204;
        }
        return ROUTE_PORTAL_REDIRECT_302;
    }

    bool host_ok = http_sec_host_allowed(req->host_hdr, req->ap_ip_str, req->admin_hostname);

    /* 2. Foreign-host HTTP GET when phone captive portal is active -> redirect to gateway */
    if (!host_ok) {
        if (req->method == HTTP_METHOD_GET &&
            req->client_profile != CLIENT_PROFILE_TARGET &&
            req->portal_mode == PORTAL_MODE_AUTO_POPUP &&
            strncmp(req->path, "/api/", 5) != 0) {
            return ROUTE_PORTAL_REDIRECT_302;
        }
        return ROUTE_DENY_HOST;
    }

    /* 3. Public local endpoints (gateway IP / admin hostname only) */
    if (req->method == HTTP_METHOD_GET) {
        if (is_path(req->path, "/") || is_path(req->path, "/index.html")) {
            return ROUTE_SERVE_UI;
        }
        if (is_path(req->path, "/api/status")) {
            return ROUTE_PUBLIC_STATUS;
        }
        if (is_path(req->path, "/api/links")) {
            return ROUTE_PUBLIC_LINKS;
        }
        if (is_path(req->path, "/api/auth/session")) {
            return ROUTE_AUTH_SESSION;
        }
    }

    /* 4. Login validates Origin when present (CSRF-safe login) */
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/auth/login")) {
        if (req->origin_hdr && req->origin_hdr[0] != '\0' &&
            !http_sec_origin_allowed(req->origin_hdr, req->ap_ip_str, req->admin_hostname)) {
            return ROUTE_DENY_CSRF;
        }
        return ROUTE_AUTH_LOGIN;
    }

    /* 5. All remaining API routes require auth */
    if (strncmp(req->path, "/api/", 5) != 0) {
        return ROUTE_NOT_FOUND;
    }

    if (!req->is_authenticated) {
        return ROUTE_DENY_UNAUTHORIZED;
    }

    /* 6. Authenticated read endpoints */
    if (req->method == HTTP_METHOD_GET) {
        if (is_path(req->path, "/api/upstream")) return ROUTE_ADMIN_UPSTREAM;
        if (is_path(req->path, "/api/policy"))   return ROUTE_ADMIN_POLICY;
        if (is_path(req->path, "/api/clients"))  return ROUTE_ADMIN_CLIENTS;
        if (is_path(req->path, "/api/log"))      return ROUTE_ADMIN_LOG;
        return ROUTE_NOT_FOUND;
    }

    /* 7. Mutating admin endpoints require Origin (if present) + CSRF token */
    if (req->method != HTTP_METHOD_POST && req->method != HTTP_METHOD_PUT) {
        return ROUTE_NOT_FOUND;
    }

    if (req->origin_hdr && req->origin_hdr[0] != '\0' &&
        !http_sec_origin_allowed(req->origin_hdr, req->ap_ip_str, req->admin_hostname)) {
        return ROUTE_DENY_CSRF;
    }
    if (!req->csrf_ok) {
        return ROUTE_DENY_CSRF;
    }

    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/auth/logout")) {
        return ROUTE_AUTH_LOGOUT;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/auth/password")) {
        return ROUTE_AUTH_PASSWORD;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/internet")) {
        if (req->requested_internet_on && !req->physical_switch_on && !req->allow_web_without_switch) {
            return ROUTE_DENY_SWITCH_LOCKED;
        }
        return ROUTE_ADMIN_INTERNET;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/mode")) {
        return ROUTE_ADMIN_MODE;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/training")) {
        return ROUTE_ADMIN_TRAINING;
    }
    if (req->method == HTTP_METHOD_PUT && is_path(req->path, "/api/upstream")) {
        return ROUTE_ADMIN_UPSTREAM;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/upstream/scan")) {
        return ROUTE_ADMIN_SCAN;
    }
    if (req->method == HTTP_METHOD_PUT && is_path(req->path, "/api/policy")) {
        return ROUTE_ADMIN_POLICY;
    }
    if (req->method == HTTP_METHOD_PUT && is_path(req->path, "/api/links")) {
        return ROUTE_ADMIN_LINKS;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/links/probe")) {
        return ROUTE_ADMIN_LINKS_PROBE;
    }
    if (req->method == HTTP_METHOD_PUT && is_path(req->path, "/api/clients")) {
        return ROUTE_ADMIN_CLIENTS;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/portal")) {
        return ROUTE_ADMIN_PORTAL;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/options")) {
        return ROUTE_ADMIN_OPTIONS;
    }
    if (req->method == HTTP_METHOD_POST && is_path(req->path, "/api/log/clear")) {
        return ROUTE_ADMIN_LOG_CLEAR;
    }

    return ROUTE_NOT_FOUND;
}
