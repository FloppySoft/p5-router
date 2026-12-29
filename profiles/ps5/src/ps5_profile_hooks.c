#include "airtrap_profile.h"
#include "ps_logo_3d.h"

/* Override weak idle logo hook with classic rotating 3D PS logo. */
void profile_idle_logo_render(uint8_t angle, uint8_t fb[AIRTRAP_OLED_FB_SIZE]) {
    ps_logo_3d_render(angle, fb);
}

/* Future hook: mount reserved ext_data partition for local PS5 payload assets. */
void profile_on_boot(const void *router_cfg) {
    (void)router_cfg;
}

/* Future hook: register custom HTTP endpoints (e.g. /exploit, /payload) before wildcard catch-all. */
void profile_register_http_routes(void *httpd_handle) {
    (void)httpd_handle;
}
