#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "domain_matcher.h"
#include "firewall_eval.h"
#include "policy_builder.h"

void setUp(void) {}
void tearDown(void) {}

static void test_pb01_cidr_parser_boundaries(void) {
    uint32_t net = 0, mask = 0;

    TEST_ASSERT_TRUE(policy_parse_cidr("0.0.0.0/0", &net, &mask));
    TEST_ASSERT_EQUAL_HEX32(0u, net);
    TEST_ASSERT_EQUAL_HEX32(0u, mask);

    TEST_ASSERT_TRUE(policy_parse_cidr("198.51.100.5/24", &net, &mask));
    TEST_ASSERT_EQUAL_HEX32(0xC6336400u, net); /* host bits masked */
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFF00u, mask);

    TEST_ASSERT_TRUE(policy_parse_cidr("203.0.113.7/32", &net, &mask));
    TEST_ASSERT_EQUAL_HEX32(0xCB007107u, net);
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFFu, mask);

    const char *bad[] = { "1.2.3.4", "1.2.3.4/33", "1.2.3.4/01", "999.0.0.0/24", "1.2.3.4/", "" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        TEST_ASSERT_FALSE(policy_parse_cidr(bad[i], &net, &mask));
    }
    TEST_ASSERT_FALSE(policy_parse_cidr(NULL, &net, &mask));
}

static void test_pb02_sorting_and_deduplication(void) {
    policy_section_input_t blk, alw;
    policy_section_init(&blk);
    policy_section_init(&alw);

    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_ip_str(&blk, "8.8.8.8"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_ip_str(&blk, "1.1.1.1"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_ip_str(&blk, "8.8.8.8"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&blk, "Update.PlayStation.NET."));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&blk, "sony.com"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&blk, "SONY.COM"));

    uint8_t buf[512];
    size_t len = 0;
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_build_binary(7u, &blk, &alw, buf, sizeof(buf), &len));

    policy_view_t view;
    TEST_ASSERT_EQUAL(POLICY_OK, policy_parse_and_validate(buf, len, &view));
    TEST_ASSERT_EQUAL_UINT32(7u, view.generation);
    TEST_ASSERT_EQUAL_UINT16(2u, view.block_ip_count);
    TEST_ASSERT_EQUAL_UINT16(2u, view.block_domain_count);
    TEST_ASSERT_EQUAL_UINT16(22u, domain_index_longest_match(view.block_dom_offsets, view.block_domain_count, view.block_domains, view.block_domain_bytes, "dl.update.playstation.net"));
    TEST_ASSERT_EQUAL_UINT16(8u, domain_index_longest_match(view.block_dom_offsets, view.block_domain_count, view.block_domains, view.block_domain_bytes, "api.sony.com"));
}

static void test_pb03_invalid_entry_rejection(void) {
    policy_section_input_t sec;
    policy_section_init(&sec);

    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_INVALID_IP, policy_section_add_ip_str(&sec, "not-an-ip"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_INVALID_CIDR, policy_section_add_cidr_str(&sec, "10.0.0.1/40"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_INVALID_DOMAIN, policy_section_add_domain_str(&sec, "bad..com"));

    /* 64-char single label rejected (RFC label max 63) */
    char too_long_label[66];
    memset(too_long_label, 'a', 64);
    too_long_label[64] = '\0';
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_INVALID_DOMAIN, policy_section_add_domain_str(&sec, too_long_label));

    /* Full multi-label domain > 63 chars (valid RFC <= 253) accepted via arena pool */
    const char *long_valid = "sub1.sub2.sub3.sub4.sub5.sub6.sub7.sub8.sub9.sub10.sub11.sub12.playstation.net";
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&sec, long_valid));
}

static void test_pb06_dedup_when_at_capacity(void) {
    policy_section_input_t sec;
    policy_section_init(&sec);
    for (uint16_t i = 0; i < POLICY_BUILD_MAX_IPS; i++) {
        char buf[16];
        snprintf(buf, sizeof(buf), "198.51.100.%u", (unsigned)(i % 256u));
        if (i < 256) {
            TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_ip_str(&sec, buf));
        }
    }
    TEST_ASSERT_EQUAL_UINT16(POLICY_BUILD_MAX_IPS, sec.ip_count);
    /* Duplicate of existing IP must still succeed even when full */
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_ip_str(&sec, "198.51.100.10"));
    /* New distinct IP must fail with CAPACITY */
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_CAPACITY, policy_section_add_ip_str(&sec, "203.0.113.1"));
}

static void test_pb04_pipeline_firewall_parity(void) {
    policy_section_input_t blk, alw;
    policy_section_init(&blk);
    policy_section_init(&alw);

    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_cidr_str(&blk, "198.51.100.0/24"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_ip_str(&alw, "203.0.113.10"));

    uint8_t buf[512];
    size_t len = 0;
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_build_binary(2u, &blk, &alw, buf, sizeof(buf), &len));

    policy_view_t view;
    TEST_ASSERT_EQUAL(POLICY_OK, policy_parse_and_validate(buf, len, &view));

    fw_context_t ctx = {
        .gate_open = true,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .ap_ip = 0xC0A84D01u,
        .ap_mask = 0xFFFFFF00u,
        .policy = &view,
    };
    fw_packet_t pkt = {
        .direction = FW_DIR_DOWN_TO_UP,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = FW_PROTO_TCP,
        .src_ip = 0xC0A84D0Au,
        .dst_ip = 0xC6336420u, /* 198.51.100.32 */
        .dst_port = 443u,
    };
    TEST_ASSERT_EQUAL(FW_DROP_BLOCKLIST, firewall_eval_packet(&ctx, &pkt));

    ctx.mode = FIREWALL_MODE_ALLOWLIST;
    pkt.dst_ip = 0xCB00710Au; /* 203.0.113.10 */
    TEST_ASSERT_EQUAL(FW_ALLOW, firewall_eval_packet(&ctx, &pkt));
    pkt.dst_ip = 0x01010101u;
    TEST_ASSERT_EQUAL(FW_DROP_ALLOWLIST, firewall_eval_packet(&ctx, &pkt));
}

static void test_pb05_overflow_and_null_guards(void) {
    policy_section_input_t blk, alw;
    policy_section_init(&blk);
    policy_section_init(&alw);
    uint8_t tiny[32];
    size_t len = 0;

    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_OVERFLOW, policy_build_binary(1u, &blk, &alw, tiny, sizeof(tiny), &len));
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_NULL, policy_build_binary(1u, NULL, &alw, tiny, sizeof(tiny), &len));
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_NULL, policy_build_binary(1u, &blk, &alw, tiny, sizeof(tiny), NULL));
}

static void test_pb07_cidr_masking_dedup(void) {
    policy_section_input_t sec;
    policy_section_init(&sec);
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_cidr_str(&sec, "198.51.100.5/24"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_cidr_str(&sec, "198.51.100.99/24"));
    TEST_ASSERT_EQUAL_UINT16(1u, sec.cidr_count);
    TEST_ASSERT_EQUAL_HEX32(0xC6336400u, sec.cidrs[0].net);
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFF00u, sec.cidrs[0].mask);
}

static void test_pb08_domain_capacity_dedup_and_arena_overflow(void) {
    policy_section_input_t sec;
    policy_section_init(&sec);
    for (uint16_t i = 0; i < POLICY_BUILD_MAX_DOMAINS; i++) {
        char d[24];
        snprintf(d, sizeof(d), "d%u.test", (unsigned)i);
        TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&sec, d));
    }
    TEST_ASSERT_EQUAL_UINT16(POLICY_BUILD_MAX_DOMAINS, sec.domain_count);
    /* Existing duplicate still succeeds when at capacity */
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&sec, "D10.TEST."));
    /* Distinct (MAX+1)th domain hits CAPACITY */
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_CAPACITY, policy_section_add_domain_str(&sec, "extra.test"));

    /* Long domains exhaust the 16 KiB arena before hitting count cap */
    policy_section_init(&sec);
    policy_build_error_t last = POLICY_BUILD_OK;
    for (uint16_t i = 0; i < POLICY_BUILD_MAX_DOMAINS; i++) {
        char d[128];
        memset(d, 'a', 60);
        snprintf(d + 60, sizeof(d) - 60, ".b%03u.target.test", (unsigned)i);
        last = policy_section_add_domain_str(&sec, d);
        if (last != POLICY_BUILD_OK) break;
    }
    TEST_ASSERT_EQUAL(POLICY_BUILD_ERR_OVERFLOW, last);
}

static void test_pb09_empty_and_allow_domain_roundtrip(void) {
    policy_section_input_t blk, alw;
    policy_section_init(&blk);
    policy_section_init(&alw);
    uint8_t buf[256];
    size_t len = 0;
    policy_view_t view;

    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_build_binary(1u, &blk, &alw, buf, sizeof(buf), &len));
    TEST_ASSERT_EQUAL(POLICY_OK, policy_parse_and_validate(buf, len, &view));
    TEST_ASSERT_EQUAL_UINT16(0u, view.block_domain_count);
    TEST_ASSERT_EQUAL_UINT16(0u, view.allow_domain_count);

    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_section_add_domain_str(&alw, "Example.COM"));
    TEST_ASSERT_EQUAL(POLICY_BUILD_OK, policy_build_binary(2u, &blk, &alw, buf, sizeof(buf), &len));
    TEST_ASSERT_EQUAL(POLICY_OK, policy_parse_and_validate(buf, len, &view));
    TEST_ASSERT_EQUAL_UINT16(11u, domain_index_longest_match(view.allow_dom_offsets, view.allow_domain_count, view.allow_domains, view.allow_domain_bytes, "www.example.com"));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_pb01_cidr_parser_boundaries);
    RUN_TEST(test_pb02_sorting_and_deduplication);
    RUN_TEST(test_pb03_invalid_entry_rejection);
    RUN_TEST(test_pb04_pipeline_firewall_parity);
    RUN_TEST(test_pb05_overflow_and_null_guards);
    RUN_TEST(test_pb06_dedup_when_at_capacity);
    RUN_TEST(test_pb07_cidr_masking_dedup);
    RUN_TEST(test_pb08_domain_capacity_dedup_and_arena_overflow);
    RUN_TEST(test_pb09_empty_and_allow_domain_roundtrip);
    return UNITY_END();
}
