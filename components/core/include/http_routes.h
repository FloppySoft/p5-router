#ifndef CORE_HTTP_ROUTES_H
#define CORE_HTTP_ROUTES_H

#include <stdbool.h>

#include "config_schema.h"

typedef enum {
    HTTP_METHOD_GET = 0,
    HTTP_METHOD_POST,
    HTTP_METHOD_PUT,
    HTTP_METHOD_OTHER,
} http_method_t;

typedef enum {
    ROUTE_SERVE_UI = 0,
    ROUTE_PORTAL_REDIRECT_302,
    ROUTE_PORTAL_204,
    ROUTE_PUBLIC_STATUS,
    ROUTE_PUBLIC_LINKS,
    ROUTE_AUTH_LOGIN,
    ROUTE_AUTH_LOGOUT,
    ROUTE_AUTH_SESSION,
    ROUTE_AUTH_PASSWORD,
    ROUTE_ADMIN_INTERNET,
    ROUTE_ADMIN_MODE,
    ROUTE_ADMIN_TRAINING,
    ROUTE_ADMIN_UPSTREAM,
    ROUTE_ADMIN_SCAN,
    ROUTE_ADMIN_POLICY,
    ROUTE_ADMIN_LINKS,
    ROUTE_ADMIN_LINKS_PROBE,
    ROUTE_ADMIN_CLIENTS,
    ROUTE_ADMIN_PORTAL,
    ROUTE_ADMIN_OPTIONS,
    ROUTE_ADMIN_LOG,
    ROUTE_ADMIN_LOG_CLEAR,
    ROUTE_DENY_HOST,
    ROUTE_DENY_UNAUTHORIZED,
    ROUTE_DENY_CSRF,
    ROUTE_DENY_SWITCH_LOCKED,
    ROUTE_NOT_FOUND,
} http_route_action_t;

typedef struct {
    http_method_t method;
    const char *path;           /* URI path without query string */
    const char *host_hdr;
    const char *origin_hdr;     /* May be NULL if omitted */
    const char *ap_ip_str;
    const char *admin_hostname;
    client_profile_t client_profile;
    portal_mode_t portal_mode;
    bool is_authenticated;
    bool csrf_ok;
    bool physical_switch_on;
    bool allow_web_without_switch; /* false (default) = require hardware button */
    bool requested_internet_on; /* Used for POST /api/internet */
} http_route_req_t;

bool http_routes_is_captive_probe(const char *path);
http_route_action_t http_routes_dispatch(const http_route_req_t *req);

#endif /* CORE_HTTP_ROUTES_H */
