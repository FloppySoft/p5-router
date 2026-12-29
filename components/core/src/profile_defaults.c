#include "airtrap_profile.h"
#include "at_logo_3d.h"
#include "boot_splash.h"

#if defined(__GNUC__) || defined(__clang__)
#define AIRTRAP_WEAK __attribute__((weak))
#else
#define AIRTRAP_WEAK
#endif

AIRTRAP_WEAK bool profile_boot_splash_active(uint32_t elapsed_ms) {
#if PROFILE_HAS_BOOT_SPLASH
    return boot_splash_active(elapsed_ms);
#else
    (void)elapsed_ms;
    return false;
#endif
}

AIRTRAP_WEAK bool profile_boot_splash_render(uint32_t elapsed_ms, uint8_t fb[AIRTRAP_OLED_FB_SIZE]) {
#if PROFILE_HAS_BOOT_SPLASH
    return boot_splash_render(elapsed_ms, fb);
#else
    (void)elapsed_ms;
    (void)fb;
    return false;
#endif
}

AIRTRAP_WEAK uint8_t profile_idle_logo_start_angle(void) {
    return (uint8_t)PROFILE_IDLE_LOGO_START_ANGLE;
}

AIRTRAP_WEAK void profile_idle_logo_render(uint8_t angle, uint8_t fb[AIRTRAP_OLED_FB_SIZE]) {
#if PROFILE_HAS_IDLE_LOGO
    at_logo_3d_render(angle, fb);
#else
    (void)angle;
    (void)fb;
#endif
}

AIRTRAP_WEAK void profile_on_boot(const void *router_cfg) {
    (void)router_cfg;
}

AIRTRAP_WEAK void profile_register_http_routes(void *httpd_handle) {
    (void)httpd_handle;
}
