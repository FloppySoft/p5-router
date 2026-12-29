#include <string.h>
#include <unity.h>

#include "airtrap_profile.h"
#include "config_schema.h"
#include "policy_format.h"
#include "ps_logo_3d.h"

void setUp(void) {}
void tearDown(void) {}

static void test_pr01_active_profile_values(void) {
    TEST_ASSERT_EQUAL_STRING("ps5", PROFILE_NAME);
    TEST_ASSERT_EQUAL_STRING("P5R", PROFILE_AP_SSID);
    TEST_ASSERT_EQUAL_STRING("p5router", PROFILE_AP_PSK);
    TEST_ASSERT_EQUAL_STRING("p5r.local", PROFILE_ADMIN_HOSTNAME);
    TEST_ASSERT_EQUAL_STRING("ps5.local", PROFILE_DEFAULT_TARGET_ALIAS);
    TEST_ASSERT_EQUAL_STRING("ps5rtr", PROFILE_NVS_NAMESPACE);
    TEST_ASSERT_EQUAL_HEX32(0x50525441u, POLICY_MAGIC);
    TEST_ASSERT_EQUAL_UINT32(65536u, POLICY_SLOT_SIZE);
    TEST_ASSERT_EQUAL_UINT(0u, PROFILE_DEFAULT_PW_REQUIRED);
    TEST_ASSERT_EQUAL_UINT(0u, PROFILE_BOOT_SPLASH_REVEAL);
}

static void test_pr02_config_defaults_and_hooks(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);
    TEST_ASSERT_EQUAL_STRING(PROFILE_AP_SSID, cfg.ap_ssid);
    TEST_ASSERT_EQUAL_STRING(PROFILE_AP_PSK, cfg.ap_psk);
    TEST_ASSERT_EQUAL_STRING(PROFILE_ADMIN_HOSTNAME, cfg.admin_hostname);
    TEST_ASSERT_EQUAL_STRING(PROFILE_DEFAULT_TARGET_ALIAS, cfg.target_alias);
    TEST_ASSERT_EQUAL_UINT8(0u, cfg.link_count);

    uint8_t fb[AIRTRAP_OLED_FB_SIZE];
    memset(fb, 0, sizeof(fb));
    TEST_ASSERT_TRUE(profile_boot_splash_active(0u));
    TEST_ASSERT_TRUE(profile_boot_splash_render(1500u, fb));
    TEST_ASSERT_FALSE(profile_boot_splash_active(2000u));
    uint8_t fb_direct[AIRTRAP_OLED_FB_SIZE];
    memset(fb_direct, 0, sizeof(fb_direct));
    uint8_t angle = profile_idle_logo_start_angle();
    profile_idle_logo_render(angle, fb);
    ps_logo_3d_render(angle, fb_direct);
    TEST_ASSERT_EQUAL_MEMORY(fb_direct, fb, sizeof(fb));
    profile_on_boot(&cfg);
    profile_register_http_routes(NULL);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_pr01_active_profile_values);
    RUN_TEST(test_pr02_config_defaults_and_hooks);
    return UNITY_END();
}
