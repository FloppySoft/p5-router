#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <unity.h>

#include "dns_codec.h"
#include "mdns_responder.h"

void setUp(void) {}
void tearDown(void) {}

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t rd32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static size_t enc_name(uint8_t *out, const char *name) {
    size_t pos = 0;
    const char *p = name;
    while (*p) {
        const char *dot = strchr(p, '.');
        size_t l = dot ? (size_t)(dot - p) : strlen(p);
        out[pos++] = (uint8_t)l;
        memcpy(out + pos, p, l);
        pos += l;
        if (!dot) break;
        p = dot + 1;
    }
    out[pos++] = 0;
    return pos;
}

static size_t build_mdns_q(uint8_t *buf, const char *name, uint16_t qtype, uint16_t qclass) {
    memset(buf, 0, DNS_HEADER_SIZE);
    buf[5] = 1; /* QDCOUNT=1 */
    size_t off = DNS_HEADER_SIZE + enc_name(buf + DNS_HEADER_SIZE, name);
    buf[off++] = (uint8_t)(qtype >> 8);
    buf[off++] = (uint8_t)(qtype & 0xFF);
    buf[off++] = (uint8_t)(qclass >> 8);
    buf[off++] = (uint8_t)(qclass & 0xFF);
    return off;
}

static void test_md01_malformed_and_response_ignored(void) {
    uint8_t rx[64], tx[256];
    bool uni = false;
    TEST_ASSERT_EQUAL_UINT(0u, mdns_handle_query(NULL, 20, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni));
    TEST_ASSERT_EQUAL_UINT(0u, mdns_handle_query(rx, 5, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni));

    size_t n = build_mdns_q(rx, "router.local", DNS_TYPE_A, DNS_CLASS_IN);
    rx[2] = 0x80u; /* QR=1 response */
    TEST_ASSERT_EQUAL_UINT(0u, mdns_handle_query(rx, n, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni));
}

static void test_md02_router_local_a_record(void) {
    uint8_t rx[64], tx[256];
    bool uni = true;
    const uint32_t ap_ip = 0xC0A84D01u;
    size_t n = build_mdns_q(rx, "router.local", DNS_TYPE_A, DNS_CLASS_IN);
    size_t r = mdns_handle_query(rx, n, "router.local", "PS5-Router", ap_ip, 80, tx, sizeof(tx), &uni);
    TEST_ASSERT_GREATER_THAN_UINT(DNS_HEADER_SIZE, r);
    TEST_ASSERT_FALSE(uni);
    TEST_ASSERT_EQUAL_HEX16(0x8400u, rd16(tx + 2)); /* QR=1, AA=1 */
    TEST_ASSERT_EQUAL_UINT16(1u, rd16(tx + 6));     /* ANCOUNT=1 */
    /* RDATA IPv4 is the last 4 bytes of single A answer */
    TEST_ASSERT_EQUAL_HEX32(ap_ip, rd32(tx + r - 4));
    /* Class has cache-flush bit set (0x8001) */
    TEST_ASSERT_EQUAL_HEX16(0x8001u, rd16(tx + r - 12));
}

static void test_md03_aaaa_ignored(void) {
    uint8_t rx[64], tx[256];
    bool uni = false;
    size_t n = build_mdns_q(rx, "router.local", DNS_TYPE_AAAA, DNS_CLASS_IN);
    TEST_ASSERT_EQUAL_UINT(0u, mdns_handle_query(rx, n, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni));
}

static void test_md04_http_service_ptr_and_announcement(void) {
    uint8_t rx[64], tx[512];
    bool uni = false;
    size_t n = build_mdns_q(rx, "_http._tcp.local", 12u /* PTR */, DNS_CLASS_IN);
    size_t r = mdns_handle_query(rx, n, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni);
    TEST_ASSERT_GREATER_THAN_UINT(DNS_HEADER_SIZE, r);
    TEST_ASSERT_EQUAL_UINT16(1u, rd16(tx + 6));  /* ANCOUNT=1 (PTR) */
    TEST_ASSERT_EQUAL_UINT16(3u, rd16(tx + 10)); /* ARCOUNT=3 (SRV, TXT, A) */

    size_t a = mdns_build_announcement("router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx));
    TEST_ASSERT_GREATER_THAN_UINT(DNS_HEADER_SIZE, a);
    TEST_ASSERT_EQUAL_UINT16(4u, rd16(tx + 6));  /* A, PTR, SRV, TXT */
}

static void test_md05_foreign_local_ignored(void) {
    uint8_t rx[64], tx[256];
    bool uni = false;
    size_t n = build_mdns_q(rx, "other.local", DNS_TYPE_A, DNS_CLASS_IN);
    TEST_ASSERT_EQUAL_UINT(0u, mdns_handle_query(rx, n, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni));
}

static void test_md06_case_insensitive_and_qu_bit(void) {
    uint8_t rx[64], tx[256];
    bool uni = false;
    size_t n = build_mdns_q(rx, "ROUTER.LOCAL", DNS_TYPE_A, 0x8001u /* IN | QU */);
    size_t r = mdns_handle_query(rx, n, "router.local", "PS5-Router", 0xC0A84D01u, 80, tx, sizeof(tx), &uni);
    TEST_ASSERT_GREATER_THAN_UINT(DNS_HEADER_SIZE, r);
    TEST_ASSERT_TRUE(uni);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_md01_malformed_and_response_ignored);
    RUN_TEST(test_md02_router_local_a_record);
    RUN_TEST(test_md03_aaaa_ignored);
    RUN_TEST(test_md04_http_service_ptr_and_announcement);
    RUN_TEST(test_md05_foreign_local_ignored);
    RUN_TEST(test_md06_case_insensitive_and_qu_bit);
    return UNITY_END();
}
