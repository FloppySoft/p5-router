#ifndef AIRTRAP_PROFILE_H
#define AIRTRAP_PROFILE_H

#include <stdbool.h>
#include <stdint.h>

#if __has_include("profile_config.h")
#include "profile_config.h"
#endif

/* Fallback defaults (overridden by profiles/<name>/profile_config.h) */
#ifndef PROFILE_NAME
#define PROFILE_NAME                  "airtrap"
#endif

#ifndef PROFILE_AP_SSID
#define PROFILE_AP_SSID               "airtrap"
#endif

#ifndef PROFILE_AP_PSK
#define PROFILE_AP_PSK                "airtrap!"
#endif

#ifndef PROFILE_ADMIN_HOSTNAME
#define PROFILE_ADMIN_HOSTNAME        "airtrap.local"
#endif

#ifndef PROFILE_DEFAULT_TARGET_ALIAS
#define PROFILE_DEFAULT_TARGET_ALIAS  "target.local"
#endif

#ifndef PROFILE_NVS_NAMESPACE
#define PROFILE_NVS_NAMESPACE         "airtrap"
#endif

#ifndef PROFILE_POLICY_MAGIC
#define PROFILE_POLICY_MAGIC          0x50525441u /* "ATRP" little-endian */
#endif

#ifndef PROFILE_POLICY_SLOT_SIZE
#define PROFILE_POLICY_SLOT_SIZE      524288u /* 512 KiB A/B slot (1 MiB policy partition) */
#endif

#ifndef PROFILE_MDNS_INSTANCE
#define PROFILE_MDNS_INSTANCE         "airtrap"
#endif

#ifndef PROFILE_DEFAULT_PW_REQUIRED
#define PROFILE_DEFAULT_PW_REQUIRED   0u
#endif

#ifndef PROFILE_HAS_BOOT_SPLASH
#define PROFILE_HAS_BOOT_SPLASH       1u
#endif

#ifndef PROFILE_BOOT_SPLASH_REVEAL
#define PROFILE_BOOT_SPLASH_REVEAL    1u
#endif

#ifndef PROFILE_HAS_IDLE_LOGO
#define PROFILE_HAS_IDLE_LOGO         1u
#endif

#ifndef PROFILE_IDLE_LOGO_START_ANGLE
#define PROFILE_IDLE_LOGO_START_ANGLE 224u
#endif

#ifndef PROFILE_IDLE_LOGO_TIMEOUT_MS
#define PROFILE_IDLE_LOGO_TIMEOUT_MS  3000u
#endif

#define AIRTRAP_OLED_WIDTH            72u
#define AIRTRAP_OLED_HEIGHT           40u
#define AIRTRAP_OLED_PAGES            (AIRTRAP_OLED_HEIGHT / 8u)
#define AIRTRAP_OLED_FB_SIZE          (AIRTRAP_OLED_WIDTH * AIRTRAP_OLED_PAGES)

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Overridable visual & extension hooks for downstream forks (e.g. ps5-router).
 * Default weak implementations live in components/core/src/profile_defaults.c
 * and delegate to the built-in airtrap boot splash and 3D AT logo.
 */
bool profile_boot_splash_active(uint32_t elapsed_ms);
bool profile_boot_splash_render(uint32_t elapsed_ms, uint8_t fb[AIRTRAP_OLED_FB_SIZE]);
uint8_t profile_idle_logo_start_angle(void);
void profile_idle_logo_render(uint8_t angle, uint8_t fb[AIRTRAP_OLED_FB_SIZE]);

/* Optional firmware-only lifecycle & HTTP endpoint hooks (opaque pointers keep core portable). */
void profile_on_boot(const void *router_cfg);
void profile_register_http_routes(void *httpd_handle);

#ifdef __cplusplus
}
#endif

#endif /* AIRTRAP_PROFILE_H */
