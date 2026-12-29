#include <string.h>
#include <unity.h>

#include "oled_viewmodel.h"

void setUp(void) {}
void tearDown(void) {}

static void assert_lines_fit(const oled_viewmodel_t *vm) {
    for (int i = 0; i < OLED_LINE_COUNT; i++) {
        TEST_ASSERT_LESS_OR_EQUAL_UINT(OLED_LINE_MAX_CHARS, strlen(vm->lines[i]));
    }
}

static void test_ov01_all_states_fit_and_identify_mode(void) {
    oled_telemetry_t t = {
        .wifi_channel = 6,
        .client_count = 2,
        .max_clients = 4,
        .min_free_heap_bytes = 98304u,
    };
    oled_viewmodel_t vm;

    TEST_ASSERT_EQUAL_INT(5, OLED_LINE_COUNT);

    t.state = ROUTER_STATE_BOOT_LOCKED;
    t.switch_on = false;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("BOOT", vm.lines[0]);

    t.state = ROUTER_STATE_OFFLINE_LOCAL;
    t.firewall_mode = FIREWALL_MODE_BLOCKLIST;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("OFF BLOCKL", vm.lines[0]);

    t.firewall_mode = FIREWALL_MODE_ALLOWLIST;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("OFF ALLOWL", vm.lines[0]);

    t.training_mode = true;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("OFF TRAINING", vm.lines[0]);
    t.training_mode = false;

    t.state = ROUTER_STATE_CONNECTING;
    t.switch_on = true;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("CONNECTING..", vm.lines[0]);

    t.state = ROUTER_STATE_ONLINE_FILTERED;
    t.firewall_mode = FIREWALL_MODE_BLOCKLIST;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("ON BLOCKL", vm.lines[0]);

    t.firewall_mode = FIREWALL_MODE_ALLOWLIST;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("ON ALLOWL", vm.lines[0]);

    t.training_mode = true;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("ON TRAINING", vm.lines[0]);
    t.training_mode = false;

    t.state = ROUTER_STATE_FAULT_LOCKED;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("FAULT", vm.lines[0]);
    TEST_ASSERT_EQUAL_HEX8(0x03u, vm.invert_mask);
}

static void test_ov02_line2_rotation_pages(void) {
    oled_telemetry_t t = {
        .state = ROUTER_STATE_OFFLINE_LOCAL,
        .wifi_channel = 99,
        .client_count = 120,
        .max_clients = 120,
        .sta_connected = false,
        .sta_rssi = -65,
        .drop_count = 2500000u,
        .min_free_heap_bytes = 2000000u,
    };
    oled_viewmodel_t vm;

    t.info_page = 0u;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("CH:0  99/99", vm.lines[1]);

    t.info_page = 1u;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("192.168.77.1", vm.lines[1]);

    t.state = ROUTER_STATE_ONLINE_FILTERED;
    t.sta_connected = true;
    t.sta_rssi = -100;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("STA:-100dBm", vm.lines[1]);

    t.info_page = 2u;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("D:2M  H:999K", vm.lines[1]);

    t.info_page = 5u;
    t.drop_count = 1500u;
    t.min_free_heap_bytes = 98304u;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("D:1k  H:96K", vm.lines[1]);
}

static void test_ov03_boilerplate_stripping(void) {
    char out[OLED_URL_RAW_MAX_CHARS + 1];

    oled_strip_domain_boilerplate("www.example.com", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("example.com", out);

    oled_strip_domain_boilerplate("https://www2.playstation.net.", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("playstation.net", out);

    oled_strip_domain_boilerplate("m.youtube.com", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("youtube.com", out);

    /* Never strip down to a bare TLD with no dot */
    oled_strip_domain_boilerplate("www.com", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("www.com", out);

    oled_strip_domain_boilerplate("m.io", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("m.io", out);
}

static void test_ov04_synced_url_scrolling(void) {
    oled_telemetry_t t = {
        .state = ROUTER_STATE_ONLINE_FILTERED,
        .training_mode = true,
        .firewall_mode = FIREWALL_MODE_BLOCKLIST,
    };
    strcpy(t.recent_urls[0], "www.example.com");        /* -> "example.com" (11, off=0) */
    strcpy(t.recent_urls[1], "www.alpha.beta.com");     /* -> "alpha.beta.com" (14, off=2) */
    strcpy(t.recent_urls[2], "0123456789ABCDEF");       /* (16, off=4) -> max_off=4 */
    /* cycle = 1000 + 4*100 + 500 = 1900 ms */

    oled_viewmodel_t vm;

    /* Start hold (0..999 ms): all show beginnings */
    t.scroll_elapsed_ms = 0u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("example.com", vm.lines[2]);
    TEST_ASSERT_EQUAL_STRING("alpha.beta.c", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("0123456789AB", vm.lines[4]);

    t.scroll_elapsed_ms = 999u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("alpha.beta.c", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("0123456789AB", vm.lines[4]);

    /* Step 1 (1000 ms): both overflowing lines advance 1 char together */
    t.scroll_elapsed_ms = 1000u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("lpha.beta.co", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("123456789ABC", vm.lines[4]);

    /* Step 2 (1100 ms): line 3 reaches end; line 4 continues */
    t.scroll_elapsed_ms = 1100u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("pha.beta.com", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("23456789ABCD", vm.lines[4]);

    /* End hold (1400..1899 ms): all stay at their end */
    t.scroll_elapsed_ms = 1400u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("pha.beta.com", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("456789ABCDEF", vm.lines[4]);

    t.scroll_elapsed_ms = 1899u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("456789ABCDEF", vm.lines[4]);

    /* Cycle wrap (1900 ms): all snap back to offset 0 together */
    t.scroll_elapsed_ms = 1900u;
    oled_viewmodel_format(&t, &vm);
    TEST_ASSERT_EQUAL_STRING("example.com", vm.lines[2]);
    TEST_ASSERT_EQUAL_STRING("alpha.beta.c", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("0123456789AB", vm.lines[4]);
}

static void test_ov05_null_telemetry(void) {
    oled_viewmodel_t vm;
    oled_viewmodel_format(NULL, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("FAULT", vm.lines[0]);
    TEST_ASSERT_EQUAL_STRING("NO TELEMETRY", vm.lines[1]);
}

static void test_ov06_traffic_only_5_lines(void) {
    oled_telemetry_t t = {
        .state = ROUTER_STATE_ONLINE_FILTERED,
        .traffic_only = true,
        .firewall_mode = FIREWALL_MODE_BLOCKLIST,
    };
    strcpy(t.recent_urls[0], "A:one.test");
    strcpy(t.recent_urls[1], "two.test");
    strcpy(t.recent_urls[2], "three.test");
    strcpy(t.recent_urls[3], "four.test");
    strcpy(t.recent_urls[4], "five.test");
    oled_viewmodel_t vm;
    oled_viewmodel_format(&t, &vm);
    assert_lines_fit(&vm);
    TEST_ASSERT_EQUAL_STRING("A:one.test", vm.lines[0]);
    TEST_ASSERT_EQUAL_STRING("two.test", vm.lines[1]);
    TEST_ASSERT_EQUAL_STRING("three.test", vm.lines[2]);
    TEST_ASSERT_EQUAL_STRING("four.test", vm.lines[3]);
    TEST_ASSERT_EQUAL_STRING("five.test", vm.lines[4]);
    TEST_ASSERT_EQUAL_HEX8(0x00u, vm.invert_mask);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ov01_all_states_fit_and_identify_mode);
    RUN_TEST(test_ov02_line2_rotation_pages);
    RUN_TEST(test_ov03_boilerplate_stripping);
    RUN_TEST(test_ov04_synced_url_scrolling);
    RUN_TEST(test_ov05_null_telemetry);
    RUN_TEST(test_ov06_traffic_only_5_lines);
    return UNITY_END();
}
