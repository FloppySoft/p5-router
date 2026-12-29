#ifndef AIRTRAP_PROFILE_CONFIG_H
#define AIRTRAP_PROFILE_CONFIG_H

#define PROFILE_NAME                  "ps5"
#define PROFILE_AP_SSID               "P5R"
#define PROFILE_AP_PSK                "p5router"
#define PROFILE_ADMIN_HOSTNAME        "p5r.local"
#define PROFILE_DEFAULT_TARGET_ALIAS  "ps5.local"
#define PROFILE_NVS_NAMESPACE         "ps5rtr"
#define PROFILE_POLICY_MAGIC          0x50525441u /* Shared "ATRP" little-endian */
#define PROFILE_POLICY_SLOT_SIZE      65536u /* 64 KiB A/B slot (128 KiB policy partition) */
#define PROFILE_MDNS_INSTANCE         "P5R"
#define PROFILE_DEFAULT_PW_REQUIRED   0u
#define PROFILE_HAS_BOOT_SPLASH       1u
#define PROFILE_BOOT_SPLASH_REVEAL    0u /* 2s Ackbar "IT'S A TRAP" only */
#define PROFILE_HAS_IDLE_LOGO         1u
#define PROFILE_IDLE_LOGO_START_ANGLE 224u
#define PROFILE_IDLE_LOGO_TIMEOUT_MS  3000u

#endif /* AIRTRAP_PROFILE_CONFIG_H */
