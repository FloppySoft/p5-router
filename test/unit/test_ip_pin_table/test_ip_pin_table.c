#include <limits.h>
#include <unity.h>

#include "ip_pin_table.h"

void setUp(void) {}
void tearDown(void) {}

static void test_ip01_invalid_and_null(void) {
    ip_pin_table_t t;
    ip_pin_init(&t);
    ip_pin_add(NULL, 0x01020304u, 10u, 60u);
    ip_pin_add(&t, 0u, 10u, 60u);
    ip_pin_add(&t, 0x01020304u, 10u, 0u);
    TEST_ASSERT_FALSE(ip_pin_contains(NULL, 0x01020304u, 10u));
    TEST_ASSERT_FALSE(ip_pin_contains(&t, 0u, 10u));
    TEST_ASSERT_FALSE(ip_pin_contains(&t, 0x01020304u, 10u));
}

static void test_ip02_ttl_clamp_and_exact_expiry(void) {
    ip_pin_table_t t;
    ip_pin_init(&t);
    ip_pin_add(&t, 0xCB00710Au, 100u, IP_PIN_MAX_TTL_SEC + 500u);

    TEST_ASSERT_TRUE(ip_pin_contains(&t, 0xCB00710Au, 100u + IP_PIN_MAX_TTL_SEC - 1u));
    TEST_ASSERT_FALSE(ip_pin_contains(&t, 0xCB00710Au, 100u + IP_PIN_MAX_TTL_SEC));
}

static void test_ip03_refresh_updates_in_place(void) {
    ip_pin_table_t t;
    ip_pin_init(&t);
    ip_pin_add(&t, 0xCB00710Au, 10u, 30u);
    ip_pin_add(&t, 0xCB00710Au, 30u, 60u);

    uint32_t matches = 0;
    for (uint32_t i = 0; i < IP_PIN_TABLE_CAP; i++) {
        if (t.entries[i].valid && t.entries[i].ip == 0xCB00710Au) matches++;
    }
    TEST_ASSERT_EQUAL_UINT32(1u, matches);
    TEST_ASSERT_TRUE(ip_pin_contains(&t, 0xCB00710Au, 89u));
    TEST_ASSERT_FALSE(ip_pin_contains(&t, 0xCB00710Au, 90u));
}

static void test_ip04_evicts_earliest_expiry_when_full(void) {
    ip_pin_table_t t;
    ip_pin_init(&t);
    /* Slot 0 has shortest TTL (10s), slots 1..31 have 100s */
    ip_pin_add(&t, 0x0A000001u, 0u, 10u);
    for (uint32_t i = 1; i < IP_PIN_TABLE_CAP; i++) {
        ip_pin_add(&t, 0x0A000001u + i, 0u, 100u);
    }
    /* Adding 33rd IP at t=1 evicts slot 0 (remaining 9s < 99s) */
    ip_pin_add(&t, 0xCB0071FFu, 1u, 60u);
    TEST_ASSERT_FALSE(ip_pin_contains(&t, 0x0A000001u, 1u));
    TEST_ASSERT_TRUE(ip_pin_contains(&t, 0xCB0071FFu, 1u));
    TEST_ASSERT_TRUE(ip_pin_contains(&t, 0x0A000002u, 1u));
}

static void test_ip05_uint32_wraparound(void) {
    ip_pin_table_t t;
    ip_pin_init(&t);
    uint32_t start = UINT32_MAX - 5u;
    ip_pin_add(&t, 0x01010101u, start, 10u);
    TEST_ASSERT_TRUE(ip_pin_contains(&t, 0x01010101u, 3u));  /* 9s elapsed */
    TEST_ASSERT_FALSE(ip_pin_contains(&t, 0x01010101u, 4u)); /* 10s elapsed */
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ip01_invalid_and_null);
    RUN_TEST(test_ip02_ttl_clamp_and_exact_expiry);
    RUN_TEST(test_ip03_refresh_updates_in_place);
    RUN_TEST(test_ip04_evicts_earliest_expiry_when_full);
    RUN_TEST(test_ip05_uint32_wraparound);
    return UNITY_END();
}