#include <unity.h>

#include "ipv4_matcher.h"
#include "policy_format.h"

void setUp(void) {}
void tearDown(void) {}

static void test_im01_empty_and_null(void) {
    TEST_ASSERT_FALSE(ipv4_exact_table_contains(NULL, 4, 0x01010101u));
    uint8_t dummy[8] = { 0 };
    TEST_ASSERT_FALSE(ipv4_exact_table_contains(dummy, 0, 0x01010101u));
    TEST_ASSERT_FALSE(ipv4_cidr_table_contains(NULL, 2, 0x01010101u));
    TEST_ASSERT_FALSE(ipv4_cidr_table_contains(dummy, 0, 0x01010101u));
}

static void test_im02_exact_binary_search_boundaries(void) {
    const uint32_t ips[] = { 0x01010101u, 0x08080404u, 0x08080808u, 0xC633640Au };
    uint8_t table[sizeof(ips)];
    for (size_t i = 0; i < 4; i++) {
        policy_write_u32_le(table + i * 4, ips[i]);
    }
    TEST_ASSERT_TRUE(ipv4_exact_table_contains(table, 4, 0x01010101u));
    TEST_ASSERT_TRUE(ipv4_exact_table_contains(table, 4, 0x08080404u));
    TEST_ASSERT_TRUE(ipv4_exact_table_contains(table, 4, 0xC633640Au));

    TEST_ASSERT_FALSE(ipv4_exact_table_contains(table, 4, 0x01010100u));
    TEST_ASSERT_FALSE(ipv4_exact_table_contains(table, 4, 0x08080405u));
    TEST_ASSERT_FALSE(ipv4_exact_table_contains(table, 4, 0xC633640Bu));
}

static void test_im03_cidr_boundaries(void) {
    uint8_t cidrs[16];
    /* 198.51.100.0/24 */
    policy_write_u32_le(cidrs + 0, 0xC6336400u);
    policy_write_u32_le(cidrs + 4, 0xFFFFFF00u);
    /* 203.0.113.42/32 */
    policy_write_u32_le(cidrs + 8, 0xCB00712Au);
    policy_write_u32_le(cidrs + 12, 0xFFFFFFFFu);

    TEST_ASSERT_TRUE(ipv4_cidr_table_contains(cidrs, 2, 0xC6336400u));
    TEST_ASSERT_TRUE(ipv4_cidr_table_contains(cidrs, 2, 0xC63364FFu));
    TEST_ASSERT_FALSE(ipv4_cidr_table_contains(cidrs, 2, 0xC63363FFu));
    TEST_ASSERT_FALSE(ipv4_cidr_table_contains(cidrs, 2, 0xC6336500u));

    TEST_ASSERT_TRUE(ipv4_cidr_table_contains(cidrs, 2, 0xCB00712Au));
    TEST_ASSERT_FALSE(ipv4_cidr_table_contains(cidrs, 2, 0xCB00712Bu));

    /* /0 matches everything */
    uint8_t all[8];
    policy_write_u32_le(all + 0, 0u);
    policy_write_u32_le(all + 4, 0u);
    TEST_ASSERT_TRUE(ipv4_cidr_table_contains(all, 1, 0x12345678u));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_im01_empty_and_null);
    RUN_TEST(test_im02_exact_binary_search_boundaries);
    RUN_TEST(test_im03_cidr_boundaries);
    return UNITY_END();
}
