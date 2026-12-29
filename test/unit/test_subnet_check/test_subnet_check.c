#include <unity.h>

#include "subnet_check.h"

void setUp(void) {}
void tearDown(void) {}

static void test_sn01_valid_ipv4_boundaries(void) {
    uint32_t ip = 0;
    TEST_ASSERT_TRUE(ipv4_parse("0.0.0.0", &ip));
    TEST_ASSERT_EQUAL_HEX32(0x00000000u, ip);

    TEST_ASSERT_TRUE(ipv4_parse("192.168.77.1", &ip));
    TEST_ASSERT_EQUAL_HEX32(0xC0A84D01u, ip);

    TEST_ASSERT_TRUE(ipv4_parse("255.255.255.255", &ip));
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFFu, ip);
}

static void test_sn02_malformed_ipv4_rejected(void) {
    uint32_t ip = 0;
    TEST_ASSERT_FALSE(ipv4_parse(NULL, &ip));
    TEST_ASSERT_FALSE(ipv4_parse("1.2.3.4", NULL));
    TEST_ASSERT_FALSE(ipv4_parse("", &ip));
    TEST_ASSERT_FALSE(ipv4_parse("192.168.77", &ip));
    TEST_ASSERT_FALSE(ipv4_parse("192.168.77.1.2", &ip));
    TEST_ASSERT_FALSE(ipv4_parse("192.168.256.1", &ip));
    TEST_ASSERT_FALSE(ipv4_parse("192.168.01.1", &ip));
    TEST_ASSERT_FALSE(ipv4_parse("192.168.77.1 ", &ip));
    TEST_ASSERT_FALSE(ipv4_parse("1.2.3.a", &ip));
}

static void test_sn03_netmask_contiguity(void) {
    TEST_ASSERT_TRUE(ipv4_is_valid_netmask(0x00000000u)); /* /0 */
    TEST_ASSERT_TRUE(ipv4_is_valid_netmask(0xFF000000u)); /* /8 */
    TEST_ASSERT_TRUE(ipv4_is_valid_netmask(0xFFF00000u)); /* /12 */
    TEST_ASSERT_TRUE(ipv4_is_valid_netmask(0xFFFFFF00u)); /* /24 */
    TEST_ASSERT_TRUE(ipv4_is_valid_netmask(0xFFFFFFFEu)); /* /31 */
    TEST_ASSERT_TRUE(ipv4_is_valid_netmask(0xFFFFFFFFu)); /* /32 */

    TEST_ASSERT_FALSE(ipv4_is_valid_netmask(0xFF00FF00u));
    TEST_ASSERT_FALSE(ipv4_is_valid_netmask(0x7F000000u));
    TEST_ASSERT_FALSE(ipv4_is_valid_netmask(0xFFFF00FFu));
}

static void test_sn04_overlap_partitions(void) {
    /* Disjoint */
    TEST_ASSERT_FALSE(ipv4_subnets_overlap(0xC0A84D01u, 0xFFFFFF00u, 0xC0A80101u, 0xFFFFFF00u));
    /* Adjacent non-overlapping */
    TEST_ASSERT_FALSE(ipv4_subnets_overlap(0xC0A84D01u, 0xFFFFFF00u, 0xC0A84E01u, 0xFFFFFF00u));
    /* Identical */
    TEST_ASSERT_TRUE(ipv4_subnets_overlap(0xC0A84D01u, 0xFFFFFF00u, 0xC0A84D20u, 0xFFFFFF00u));
    /* Upstream supernet contains downstream */
    TEST_ASSERT_TRUE(ipv4_subnets_overlap(0xC0A84D01u, 0xFFFFFF00u, 0xC0A80101u, 0xFFFF0000u));
    /* Downstream supernet contains upstream */
    TEST_ASSERT_TRUE(ipv4_subnets_overlap(0xC0A80101u, 0xFFFF0000u, 0xC0A80A01u, 0xFFFFFF00u));
}

static void test_sn05_invalid_mask_fails_closed(void) {
    TEST_ASSERT_TRUE(ipv4_subnets_overlap(0xC0A84D01u, 0xFF00FF00u, 0x0A000001u, 0xFFFFFF00u));
}

static void test_sn06_private_and_special_boundaries(void) {
    /* 172.16.0.0/12 boundaries */
    TEST_ASSERT_FALSE(ipv4_is_private_or_special(0xAC0FFFFFu)); /* 172.15.255.255 */
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0xAC100000u));  /* 172.16.0.0 */
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0xAC1FFFFFu));  /* 172.31.255.255 */
    TEST_ASSERT_FALSE(ipv4_is_private_or_special(0xAC200000u)); /* 172.32.0.0 */

    /* 100.64.0.0/10 CGNAT boundaries */
    TEST_ASSERT_FALSE(ipv4_is_private_or_special(0x643FFFFFu)); /* 100.63.255.255 */
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0x64400000u));  /* 100.64.0.0 */
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0x647FFFFFu));  /* 100.127.255.255 */
    TEST_ASSERT_FALSE(ipv4_is_private_or_special(0x64800000u)); /* 100.128.0.0 */

    /* RFC1918 / loopback / link-local / multicast / reserved */
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0x00000000u));
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0x0A010203u));
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0x7F000001u));
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0xA9FE0101u));
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0xC0A80101u));
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0xE00000FBu));
    TEST_ASSERT_TRUE(ipv4_is_private_or_special(0xFFFFFFFFu));

    /* Public IPs */
    TEST_ASSERT_FALSE(ipv4_is_private_or_special(0x01010101u));
    TEST_ASSERT_FALSE(ipv4_is_private_or_special(0x08080808u));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_sn01_valid_ipv4_boundaries);
    RUN_TEST(test_sn02_malformed_ipv4_rejected);
    RUN_TEST(test_sn03_netmask_contiguity);
    RUN_TEST(test_sn04_overlap_partitions);
    RUN_TEST(test_sn05_invalid_mask_fails_closed);
    RUN_TEST(test_sn06_private_and_special_boundaries);
    return UNITY_END();
}
