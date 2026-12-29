#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unity.h>

#include "domain_matcher.h"
#include "policy_format.h"

void setUp(void) {}
void tearDown(void) {}

static size_t build_policy(uint8_t *buf,
                           uint32_t generation,
                           const uint32_t *block_ips, uint16_t block_ip_count,
                           const uint32_t *block_cidrs, uint16_t block_cidr_count,
                           const char *const *block_domains, uint16_t block_domain_count) {
    size_t off = POLICY_HEADER_SIZE;
    for (uint16_t i = 0; i < block_ip_count; i++) {
        policy_write_u32_le(buf + off, block_ips[i]);
        off += 4;
    }
    for (uint16_t i = 0; i < block_cidr_count; i++) {
        policy_write_u32_le(buf + off, block_cidrs[i * 2]);
        policy_write_u32_le(buf + off + 4, block_cidrs[i * 2 + 1]);
        off += 8;
    }
    size_t idx_off = off;
    off += (size_t)block_domain_count * 4u;
    size_t dom_start = off;
    uint32_t rel = 0u;
    for (uint16_t i = 0; i < block_domain_count; i++) {
        size_t l = strlen(block_domains[i]);
        policy_write_u32_le(buf + idx_off + (size_t)i * 4u, rel);
        buf[off++] = (uint8_t)l;
        memcpy(buf + off, block_domains[i], l);
        off += l;
        rel += 1u + (uint32_t)l;
    }
    uint32_t dom_bytes = (uint32_t)(off - dom_start);
    uint32_t payload_len = (uint32_t)(off - POLICY_HEADER_SIZE);
    uint32_t crc = policy_crc32(buf + POLICY_HEADER_SIZE, payload_len);

    memset(buf, 0, POLICY_HEADER_SIZE);
    policy_write_u32_le(buf + 0, POLICY_MAGIC);
    policy_write_u16_le(buf + 4, POLICY_VERSION);
    policy_write_u32_le(buf + 8, generation);
    policy_write_u32_le(buf + 12, payload_len);
    policy_write_u32_le(buf + 16, crc);
    policy_write_u16_le(buf + 20, block_ip_count);
    policy_write_u16_le(buf + 22, block_cidr_count);
    policy_write_u16_le(buf + 24, block_domain_count);
    policy_write_u32_le(buf + 32, dom_bytes);
    return off;
}

static void test_pf01_crc32_known_vector(void) {
    const char *vec = "123456789";
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, policy_crc32((const uint8_t *)vec, 9));
}

static void test_pf02_valid_empty_policy(void) {
    uint8_t buf[POLICY_HEADER_SIZE];
    size_t len = build_policy(buf, 1, NULL, 0, NULL, 0, NULL, 0);
    policy_view_t view;
    TEST_ASSERT_EQUAL(POLICY_OK, policy_parse_and_validate(buf, len, &view));
    TEST_ASSERT_EQUAL_UINT32(1u, view.generation);
}

static void test_pf03_header_and_size_rejections(void) {
    uint8_t buf[POLICY_HEADER_SIZE];
    policy_view_t view;
    TEST_ASSERT_EQUAL(POLICY_ERR_NULL, policy_parse_and_validate(NULL, 40, &view));
    TEST_ASSERT_EQUAL(POLICY_ERR_TOO_SMALL, policy_parse_and_validate(buf, 39, &view));
    TEST_ASSERT_EQUAL(POLICY_ERR_TOO_LARGE, policy_parse_and_validate(buf, POLICY_SLOT_SIZE + 1, &view));

    size_t len = build_policy(buf, 1, NULL, 0, NULL, 0, NULL, 0);
    buf[0] ^= 0xFF;
    TEST_ASSERT_EQUAL(POLICY_ERR_MAGIC, policy_parse_and_validate(buf, len, &view));

    len = build_policy(buf, 1, NULL, 0, NULL, 0, NULL, 0);
    policy_write_u16_le(buf + 4, 99);
    TEST_ASSERT_EQUAL(POLICY_ERR_VERSION, policy_parse_and_validate(buf, len, &view));

    len = build_policy(buf, 1, NULL, 0, NULL, 0, NULL, 0);
    policy_write_u32_le(buf + 12, 4);
    TEST_ASSERT_EQUAL(POLICY_ERR_LEN_MISMATCH, policy_parse_and_validate(buf, len, &view));
}

static void test_pf04_crc_bitflip_rejected(void) {
    uint8_t buf[128];
    const uint32_t ips[] = { 0x01020304u };
    size_t len = build_policy(buf, 1, ips, 1, NULL, 0, NULL, 0);
    buf[POLICY_HEADER_SIZE + 1] ^= 0x01u;
    policy_view_t view;
    TEST_ASSERT_EQUAL(POLICY_ERR_CRC, policy_parse_and_validate(buf, len, &view));
}

static void test_pf05_semantic_validation(void) {
    uint8_t buf[256];
    policy_view_t view;

    const uint32_t unsorted[] = { 0x02020202u, 0x01010101u };
    size_t len = build_policy(buf, 1, unsorted, 2, NULL, 0, NULL, 0);
    TEST_ASSERT_EQUAL(POLICY_ERR_UNSORTED_IP, policy_parse_and_validate(buf, len, &view));

    const uint32_t dup_ips[] = { 0x01010101u, 0x01010101u };
    len = build_policy(buf, 1, dup_ips, 2, NULL, 0, NULL, 0);
    TEST_ASSERT_EQUAL(POLICY_ERR_UNSORTED_IP, policy_parse_and_validate(buf, len, &view));

    /* Unmasked host bit in CIDR */
    const uint32_t bad_cidr[] = { 0x01020305u, 0xFFFFFF00u };
    len = build_policy(buf, 1, NULL, 0, bad_cidr, 1, NULL, 0);
    TEST_ASSERT_EQUAL(POLICY_ERR_BAD_MASK, policy_parse_and_validate(buf, len, &view));

    /* Unsorted reversed domains rejected */
    const char *unsorted_dom[] = { "net.z", "com.a" };
    len = build_policy(buf, 1, NULL, 0, NULL, 0, unsorted_dom, 2);
    TEST_ASSERT_EQUAL(POLICY_ERR_BAD_DOMAIN, policy_parse_and_validate(buf, len, &view));

    /* Uppercase (unnormalized) domain */
    const char *bad_dom[] = { "Sony.COM" };
    len = build_policy(buf, 1, NULL, 0, NULL, 0, bad_dom, 1);
    TEST_ASSERT_EQUAL(POLICY_ERR_BAD_DOMAIN, policy_parse_and_validate(buf, len, &view));
}

static void test_pf06_ab_slot_selection_and_wraparound(void) {
    uint8_t a[64], b[64];
    policy_view_t view;

    memset(a, 0xFF, sizeof(a));
    memset(b, 0xFF, sizeof(b));
    TEST_ASSERT_EQUAL(POLICY_SLOT_NONE, policy_select_active_slot(a, sizeof(a), b, sizeof(b), &view));

    size_t la = build_policy(a, 5, NULL, 0, NULL, 0, NULL, 0);
    TEST_ASSERT_EQUAL(POLICY_SLOT_A, policy_select_active_slot(a, la, b, sizeof(b), &view));
    TEST_ASSERT_EQUAL_UINT32(5u, view.generation);

    size_t lb = build_policy(b, 6, NULL, 0, NULL, 0, NULL, 0);
    TEST_ASSERT_EQUAL(POLICY_SLOT_B, policy_select_active_slot(a, la, b, lb, &view));
    TEST_ASSERT_EQUAL_UINT32(6u, view.generation);

    /* Wraparound: UINT32_MAX -> 1 should choose slot B (gen 1) */
    la = build_policy(a, UINT32_MAX, NULL, 0, NULL, 0, NULL, 0);
    lb = build_policy(b, 1u, NULL, 0, NULL, 0, NULL, 0);
    TEST_ASSERT_EQUAL(POLICY_SLOT_B, policy_select_active_slot(a, la, b, lb, &view));
    TEST_ASSERT_EQUAL_UINT32(1u, view.generation);
}

static void test_pf07_node_compiled_binary_roundtrip(void) {
#ifdef PROJECT_ROOT_DIR
    char path[512];
    snprintf(path, sizeof(path), "%s/generated/policy.bin", PROJECT_ROOT_DIR);
#else
    const char *path = "generated/policy.bin";
#endif
    FILE *f = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "Run `npm run build:policy` before `npm run test:unit`");

    uint8_t *buf = (uint8_t *)malloc(POLICY_SLOT_SIZE);
    TEST_ASSERT_NOT_NULL(buf);
    size_t n = fread(buf, 1, POLICY_SLOT_SIZE, f);
    fclose(f);

    policy_view_t view;
    TEST_ASSERT_EQUAL(POLICY_OK, policy_parse_and_validate(buf, n, &view));
    if (strcmp(PROFILE_NAME, "airtrap") == 0) {
        TEST_ASSERT_EQUAL_UINT16(0, view.block_domain_count);
        TEST_ASSERT_EQUAL_UINT16(0, view.allow_domain_count);
    }
    free(buf);
}

static size_t build_allow_policy(uint8_t *buf,
                                 uint32_t generation,
                                 const uint32_t *allow_ips, uint16_t allow_ip_count,
                                 const uint32_t *allow_cidrs, uint16_t allow_cidr_count,
                                 const uint8_t *allow_dom_raw, uint32_t allow_dom_bytes,
                                 uint16_t allow_dom_count) {
    size_t off = POLICY_HEADER_SIZE;
    for (uint16_t i = 0; i < allow_ip_count; i++) {
        policy_write_u32_le(buf + off, allow_ips[i]);
        off += 4;
    }
    for (uint16_t i = 0; i < allow_cidr_count; i++) {
        policy_write_u32_le(buf + off, allow_cidrs[i * 2]);
        policy_write_u32_le(buf + off + 4, allow_cidrs[i * 2 + 1]);
        off += 8;
    }
    if (allow_dom_raw && allow_dom_bytes > 0) {
        policy_write_u32_le(buf + off, 0u);
        off += 4u;
        memcpy(buf + off, allow_dom_raw, allow_dom_bytes);
        off += allow_dom_bytes;
    }
    uint32_t payload_len = (uint32_t)(off - POLICY_HEADER_SIZE);
    uint32_t crc = policy_crc32(buf + POLICY_HEADER_SIZE, payload_len);
    memset(buf, 0, POLICY_HEADER_SIZE);
    policy_write_u32_le(buf + 0, POLICY_MAGIC);
    policy_write_u16_le(buf + 4, POLICY_VERSION);
    policy_write_u32_le(buf + 8, generation);
    policy_write_u32_le(buf + 12, payload_len);
    policy_write_u32_le(buf + 16, crc);
    policy_write_u16_le(buf + 26, allow_ip_count);
    policy_write_u16_le(buf + 28, allow_cidr_count);
    policy_write_u16_le(buf + 30, allow_dom_count);
    policy_write_u32_le(buf + 36, allow_dom_bytes);
    return off;
}

static void test_pf08_allow_section_semantic_validation(void) {
    uint8_t buf[128];
    policy_view_t view;

    const uint32_t unsorted[] = { 0x08080808u, 0x01010101u };
    size_t len = build_allow_policy(buf, 1, unsorted, 2, NULL, 0, NULL, 0, 0);
    TEST_ASSERT_EQUAL(POLICY_ERR_UNSORTED_IP, policy_parse_and_validate(buf, len, &view));

    const uint32_t bad_mask[] = { 0x0A000000u, 0xFF00FF00u };
    len = build_allow_policy(buf, 1, NULL, 0, bad_mask, 1, NULL, 0, 0);
    TEST_ASSERT_EQUAL(POLICY_ERR_BAD_MASK, policy_parse_and_validate(buf, len, &view));

    const uint8_t trunc_dom[] = { 12, 'a', '.', 'c', 'o', 'm' };
    len = build_allow_policy(buf, 1, NULL, 0, NULL, 0, trunc_dom, sizeof(trunc_dom), 1);
    TEST_ASSERT_EQUAL(POLICY_ERR_BAD_DOMAIN, policy_parse_and_validate(buf, len, &view));
}

static void test_pf09_ab_rollback_corrupt_newer_and_ties(void) {
    uint8_t a[64], b[64];
    policy_view_t view;
    const uint32_t ip_a[] = { 0x01010101u };
    const uint32_t ip_b[] = { 0x08080808u };

    size_t la = build_policy(a, 5, ip_a, 1, NULL, 0, NULL, 0);
    size_t lb = build_policy(b, 6, ip_b, 1, NULL, 0, NULL, 0);
    /* Corrupt newer slot B -> MUST roll back to valid slot A */
    b[POLICY_HEADER_SIZE] ^= 0x01u;
    TEST_ASSERT_EQUAL(POLICY_SLOT_A, policy_select_active_slot(a, la, b, lb, &view));
    TEST_ASSERT_EQUAL_UINT32(5u, view.generation);

    /* Corrupt slot A, valid slot B -> MUST pick slot B */
    lb = build_policy(b, 6, ip_b, 1, NULL, 0, NULL, 0);
    a[POLICY_HEADER_SIZE] ^= 0x01u;
    TEST_ASSERT_EQUAL(POLICY_SLOT_B, policy_select_active_slot(a, la, b, lb, &view));
    TEST_ASSERT_EQUAL_UINT32(6u, view.generation);

    /* Equal valid generations -> deterministic valid slot */
    la = build_policy(a, 5, ip_a, 1, NULL, 0, NULL, 0);
    lb = build_policy(b, 5, ip_b, 1, NULL, 0, NULL, 0);
    policy_slot_t picked = policy_select_active_slot(a, la, b, lb, &view);
    TEST_ASSERT_TRUE(picked == POLICY_SLOT_A || picked == POLICY_SLOT_B);
    TEST_ASSERT_EQUAL_UINT32(5u, view.generation);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_pf01_crc32_known_vector);
    RUN_TEST(test_pf02_valid_empty_policy);
    RUN_TEST(test_pf03_header_and_size_rejections);
    RUN_TEST(test_pf04_crc_bitflip_rejected);
    RUN_TEST(test_pf05_semantic_validation);
    RUN_TEST(test_pf06_ab_slot_selection_and_wraparound);
    RUN_TEST(test_pf07_node_compiled_binary_roundtrip);
    RUN_TEST(test_pf08_allow_section_semantic_validation);
    RUN_TEST(test_pf09_ab_rollback_corrupt_newer_and_ties);
    return UNITY_END();
}
