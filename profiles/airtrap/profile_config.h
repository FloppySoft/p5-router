#ifndef AIRTRAP_PROFILE_CONFIG_H
#define AIRTRAP_PROFILE_CONFIG_H

#define PROFILE_NAME                  "airtrap"
#define PROFILE_AP_SSID               "airtrap"
#define PROFILE_AP_PSK                "airtrap!"
#define PROFILE_ADMIN_HOSTNAME        "airtrap.local"
#define PROFILE_DEFAULT_TARGET_ALIAS  "target.local"
#define PROFILE_NVS_NAMESPACE         "airtrap"
#define PROFILE_POLICY_MAGIC          0x50525441u /* "ATRP" little-endian */
#define PROFILE_MDNS_INSTANCE         "airtrap"
#define PROFILE_DEFAULT_PW_REQUIRED   0u
#define PROFILE_HAS_BOOT_SPLASH       1u
#define PROFILE_HAS_IDLE_LOGO         1u
#define PROFILE_IDLE_LOGO_START_ANGLE 224u
#define PROFILE_IDLE_LOGO_TIMEOUT_MS  3000u

#endif /* AIRTRAP_PROFILE_CONFIG_H */
