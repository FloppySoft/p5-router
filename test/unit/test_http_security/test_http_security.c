#include <limits.h>
#include <unity.h>

#include "http_security.h"

void setUp(void) {}
void tearDown(void) {}

static void test_hs01_host_allowlist(void) {
    TEST_ASSERT_TRUE(http_sec_host_allowed("192.168.77.1", "192.168.77.1", "router.local"));
    TEST_ASSERT_TRUE(http_sec_host_allowed("192.168.77.1:80", "192.168.77.1", "router.local"));
    TEST_ASSERT_TRUE(http_sec_host_allowed("ROUTER.LOCAL", "192.168.77.1", "router.local"));
    TEST_ASSERT_TRUE(http_sec_host_allowed("router.local:80", "192.168.77.1", "router.local"));

    TEST_ASSERT_FALSE(http_sec_host_allowed("192.168.77.1.evil.com", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_host_allowed("192.168.77.1:8080", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_host_allowed("[::1]", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_host_allowed("", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_host_allowed("evil.com", "192.168.77.1", "router.local"));
}

static void test_hs02_origin_allowlist(void) {
    TEST_ASSERT_TRUE(http_sec_origin_allowed("http://192.168.77.1", "192.168.77.1", "router.local"));
    TEST_ASSERT_TRUE(http_sec_origin_allowed("http://router.local:80", "192.168.77.1", "router.local"));

    TEST_ASSERT_FALSE(http_sec_origin_allowed("https://192.168.77.1", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_origin_allowed("http://192.168.77.1/path", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_origin_allowed("http://user@192.168.77.1", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_origin_allowed("http://evil.com", "192.168.77.1", "router.local"));
}

static void test_hs03_csrf_matching(void) {
    TEST_ASSERT_TRUE(http_sec_csrf_valid("abc123token", "abc123token"));
    TEST_ASSERT_FALSE(http_sec_csrf_valid("abc123token", "abc123"));
    TEST_ASSERT_FALSE(http_sec_csrf_valid("abc123token", "abc123tokeN"));
    TEST_ASSERT_FALSE(http_sec_csrf_valid("", ""));
    TEST_ASSERT_FALSE(http_sec_csrf_valid(NULL, "abc"));
    TEST_ASSERT_FALSE(http_sec_csrf_valid("abc", NULL));
}

static void test_hs04_session_expiry_and_wraparound(void) {
    TEST_ASSERT_TRUE(http_sec_session_valid("tok", "tok", 1000u, 5000u, 5999u));
    TEST_ASSERT_FALSE(http_sec_session_valid("tok", "tok", 1000u, 5000u, 6000u));
    TEST_ASSERT_FALSE(http_sec_session_valid("tok", "tok", 1000u, 0u, 1000u));

    /* Wrap across UINT32_MAX */
    uint32_t created = UINT32_MAX - 99u;
    TEST_ASSERT_TRUE(http_sec_session_valid("tok", "tok", created, 500u, 399u));
    TEST_ASSERT_FALSE(http_sec_session_valid("tok", "tok", created, 500u, 400u));
}

static void test_hs05_spoofed_host_and_origin_variants(void) {
    TEST_ASSERT_FALSE(http_sec_host_allowed("192.168.77.1:80.evil.com", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_host_allowed("192.168.77.1@evil.com", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_origin_allowed("null", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_origin_allowed("HTTP://192.168.77.1", "192.168.77.1", "router.local"));
    TEST_ASSERT_FALSE(http_sec_origin_allowed("http://192.168.77.1:8080", "192.168.77.1", "router.local"));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_hs01_host_allowlist);
    RUN_TEST(test_hs02_origin_allowlist);
    RUN_TEST(test_hs03_csrf_matching);
    RUN_TEST(test_hs04_session_expiry_and_wraparound);
    RUN_TEST(test_hs05_spoofed_host_and_origin_variants);
    return UNITY_END();
}
