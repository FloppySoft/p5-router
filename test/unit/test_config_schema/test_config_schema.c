#include <string.h>
#include <unity.h>

#include "config_schema.h"

void setUp(void) {}
void tearDown(void) {}

static void test_cf01_safe_defaults(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));
    TEST_ASSERT_FALSE(cfg.web_internet_enabled);
    TEST_ASSERT_FALSE(cfg.persist_internet_state);
    TEST_ASSERT_TRUE(cfg.require_hw_switch);
    TEST_ASSERT_FALSE(cfg.reverse_dns_filter);
    TEST_ASSERT_TRUE(cfg.oled_screensaver);
    TEST_ASSERT_FALSE(cfg.oled_traffic_only);
    TEST_ASSERT_FALSE(cfg.oled_show_allowed);
    TEST_ASSERT_EQUAL_STRING("", cfg.sta_ssid);
    TEST_ASSERT_EQUAL_UINT8(4, cfg.max_ap_clients);
    TEST_ASSERT_EQUAL(CFG_ERR_NULL, config_validate(NULL));
}

static void test_cf02_ap_ssid_and_psk_boundaries(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);

    cfg.ap_ssid[0] = '\0';
    TEST_ASSERT_EQUAL(CFG_ERR_SSID, config_validate(&cfg));

    memset(cfg.ap_ssid, 'A', CFG_SSID_MAX_LEN);
    cfg.ap_ssid[CFG_SSID_MAX_LEN] = '\0';
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    strcpy(cfg.ap_ssid, "Bad\nSSID");
    TEST_ASSERT_EQUAL(CFG_ERR_SSID, config_validate(&cfg));

    config_set_defaults(&cfg);
    strcpy(cfg.ap_psk, "1234567");
    TEST_ASSERT_EQUAL(CFG_ERR_PSK, config_validate(&cfg));
    strcpy(cfg.ap_psk, "12345678");
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));
    memset(cfg.ap_psk, 'P', CFG_PSK_MAX_LEN);
    cfg.ap_psk[CFG_PSK_MAX_LEN] = '\0';
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));
}

static void test_cf03_sta_open_vs_wpa2(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);

    /* Empty STA SSID ignores short PSK */
    strcpy(cfg.sta_psk, "123");
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    /* Non-empty STA SSID + empty PSK allowed (open AP) */
    strcpy(cfg.sta_ssid, "TestAP");
    cfg.sta_psk[0] = '\0';
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    /* Non-empty STA SSID + short PSK rejected */
    strcpy(cfg.sta_psk, "short");
    TEST_ASSERT_EQUAL(CFG_ERR_PSK, config_validate(&cfg));
}

static void test_cf04_max_clients_boundaries(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);
    cfg.max_ap_clients = 0;
    TEST_ASSERT_EQUAL(CFG_ERR_MAX_CLIENTS, config_validate(&cfg));
    cfg.max_ap_clients = 1;
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));
    cfg.max_ap_clients = 10;
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));
    cfg.max_ap_clients = 11;
    TEST_ASSERT_EQUAL(CFG_ERR_MAX_CLIENTS, config_validate(&cfg));
}

static void test_cf05_subnet_gateway_validity(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);

    cfg.ap_ip = 0xC0A84D00u; /* network address */
    TEST_ASSERT_EQUAL(CFG_ERR_SUBNET, config_validate(&cfg));

    cfg.ap_ip = 0xC0A84DFFu; /* broadcast address */
    TEST_ASSERT_EQUAL(CFG_ERR_SUBNET, config_validate(&cfg));

    cfg.ap_ip = 0xC0A84D01u;
    cfg.ap_mask = 0xFFFFFFFFu;
    TEST_ASSERT_EQUAL(CFG_ERR_SUBNET, config_validate(&cfg));

    cfg.ap_mask = 0xFF00FF00u;
    TEST_ASSERT_EQUAL(CFG_ERR_SUBNET, config_validate(&cfg));
}

static void test_cf06_hostname_validation(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);

    strcpy(cfg.admin_hostname, "airtrap.local");
    strcpy(cfg.target_alias, "target.local");
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    const char *bad[] = { "-bad.local", "bad-.local", "bad..local", "bad_host", "" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        strcpy(cfg.admin_hostname, bad[i]);
        TEST_ASSERT_EQUAL(CFG_ERR_HOSTNAME, config_validate(&cfg));
    }

    strcpy(cfg.admin_hostname, "airtrap.local");
    strcpy(cfg.target_alias, "-bad.local");
    TEST_ASSERT_EQUAL(CFG_ERR_HOSTNAME, config_validate(&cfg));
    cfg.target_alias[0] = '\0'; /* Empty alias allowed (disables target alias) */
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));
}

static void test_cf07_link_url_safety(void) {
    TEST_ASSERT_TRUE(config_is_safe_http_url("http://192.168.77.10:8080/payload"));
    TEST_ASSERT_TRUE(config_is_safe_http_url("https://console.local/index.html"));

    TEST_ASSERT_FALSE(config_is_safe_http_url("javascript:alert(1)"));
    TEST_ASSERT_FALSE(config_is_safe_http_url("data:text/html,hi"));
    TEST_ASSERT_FALSE(config_is_safe_http_url("http://"));
    TEST_ASSERT_FALSE(config_is_safe_http_url("http://host/<script>"));
    TEST_ASSERT_FALSE(config_is_safe_http_url("http://host/a b"));
}

static void test_cf08_reservations(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);
    cfg.reservation_count = 2;
    cfg.reservations[0].mac[0] = 0x02; cfg.reservations[0].mac[5] = 0x10;
    cfg.reservations[0].ip = 0xC0A84D0Au; /* .10 */
    cfg.reservations[0].profile = CLIENT_PROFILE_TARGET;
    cfg.reservations[1].mac[0] = 0x02; cfg.reservations[1].mac[5] = 0x11;
    cfg.reservations[1].ip = 0xC0A84D0Bu; /* .11 */
    cfg.reservations[1].profile = CLIENT_PROFILE_PHONE;
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    /* Duplicate MAC */
    cfg.reservations[1].mac[5] = 0x10;
    TEST_ASSERT_EQUAL(CFG_ERR_RESV_IP, config_validate(&cfg));
    cfg.reservations[1].mac[5] = 0x11;

    /* Multicast MAC */
    cfg.reservations[1].mac[0] = 0x01;
    TEST_ASSERT_EQUAL(CFG_ERR_RESV_IP, config_validate(&cfg));
    cfg.reservations[1].mac[0] = 0x02;

    /* Duplicate IP */
    cfg.reservations[1].ip = 0xC0A84D0Au;
    TEST_ASSERT_EQUAL(CFG_ERR_RESV_IP, config_validate(&cfg));

    /* Gateway IP */
    cfg.reservations[1].ip = 0xC0A84D01u;
    TEST_ASSERT_EQUAL(CFG_ERR_RESV_IP, config_validate(&cfg));

    /* Out of subnet */
    cfg.reservations[1].ip = 0xC0A8010Bu;
    TEST_ASSERT_EQUAL(CFG_ERR_RESV_IP, config_validate(&cfg));

    /* Invalid profile enum */
    cfg.reservations[1].ip = 0xC0A84D0Bu;
    cfg.reservations[1].profile = (client_profile_t)99;
    TEST_ASSERT_EQUAL(CFG_ERR_MODE, config_validate(&cfg));
}

static void test_cf09_parse_link_endpoint_valid(void) {
    char host[64];
    uint16_t port = 0;

    TEST_ASSERT_TRUE(config_parse_link_endpoint("http://192.168.77.7:10101/", host, sizeof(host), &port));
    TEST_ASSERT_EQUAL_STRING("192.168.77.7", host);
    TEST_ASSERT_EQUAL_UINT16(10101u, port);

    TEST_ASSERT_TRUE(config_parse_link_endpoint("http://192.168.77.7/path", host, sizeof(host), &port));
    TEST_ASSERT_EQUAL_STRING("192.168.77.7", host);
    TEST_ASSERT_EQUAL_UINT16(80u, port);

    TEST_ASSERT_TRUE(config_parse_link_endpoint("https://host.local/x", host, sizeof(host), &port));
    TEST_ASSERT_EQUAL_STRING("host.local", host);
    TEST_ASSERT_EQUAL_UINT16(443u, port);
}

static void test_cf10_parse_link_endpoint_invalid(void) {
    char host[64];
    uint16_t port = 0;
    const char *bad[] = {
        "", "javascript:alert(1)", "http://", "http://192.168.77.7:0/",
        "http://192.168.77.7:65536/", "http://192.168.77.7:abc/", "http://192.168.77.7:/"
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        TEST_ASSERT_FALSE(config_parse_link_endpoint(bad[i], host, sizeof(host), &port));
    }
    TEST_ASSERT_FALSE(config_parse_link_endpoint(NULL, host, sizeof(host), &port));
    TEST_ASSERT_FALSE(config_parse_link_endpoint("http://192.168.77.7:80/", NULL, sizeof(host), &port));
}

static void test_cf11_max_links_16(void) {
    TEST_ASSERT_EQUAL_UINT(16u, CFG_MAX_LINKS);
    router_config_t cfg;
    config_set_defaults(&cfg);
    cfg.link_count = CFG_MAX_LINKS;
    for (uint8_t i = 0; i < CFG_MAX_LINKS; i++) {
        strcpy(cfg.links[i].label, "Link");
        strcpy(cfg.links[i].url, "http://192.168.77.10:8080/");
    }
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    cfg.link_count = CFG_MAX_LINKS + 1u;
    TEST_ASSERT_EQUAL(CFG_ERR_LINK_COUNT, config_validate(&cfg));
}

static void test_cf12_switch_gpio_boundaries(void) {
    router_config_t cfg;
    config_set_defaults(&cfg);
    TEST_ASSERT_EQUAL_INT8(-1, cfg.switch_gpio);
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    cfg.switch_gpio = 0;
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    cfg.switch_gpio = 48;
    TEST_ASSERT_EQUAL(CFG_OK, config_validate(&cfg));

    cfg.switch_gpio = -2;
    TEST_ASSERT_EQUAL(CFG_ERR_MODE, config_validate(&cfg));

    cfg.switch_gpio = 49;
    TEST_ASSERT_EQUAL(CFG_ERR_MODE, config_validate(&cfg));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_cf01_safe_defaults);
    RUN_TEST(test_cf02_ap_ssid_and_psk_boundaries);
    RUN_TEST(test_cf03_sta_open_vs_wpa2);
    RUN_TEST(test_cf04_max_clients_boundaries);
    RUN_TEST(test_cf05_subnet_gateway_validity);
    RUN_TEST(test_cf06_hostname_validation);
    RUN_TEST(test_cf07_link_url_safety);
    RUN_TEST(test_cf08_reservations);
    RUN_TEST(test_cf09_parse_link_endpoint_valid);
    RUN_TEST(test_cf10_parse_link_endpoint_invalid);
    RUN_TEST(test_cf11_max_links_16);
    RUN_TEST(test_cf12_switch_gpio_boundaries);
    return UNITY_END();
}
