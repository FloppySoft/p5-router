#include <string.h>
#include <unity.h>

#include "dns_codec.h"
#include "ip_ptr_cache.h"

void setUp(void) {}
void tearDown(void) {}

static void test_ptr01_cache_states_ttl_and_eviction(void) {
    ip_ptr_cache_t cache;
    ip_ptr_cache_init(&cache);

    TEST_ASSERT_EQUAL(IP_PTR_NONE, ip_ptr_cache_get(&cache, 0x01020304u, 100u));
    TEST_ASSERT_EQUAL(IP_PTR_NONE, ip_ptr_cache_get(NULL, 0x01020304u, 100u));

    ip_ptr_cache_set(&cache, 0x01020304u, IP_PTR_PENDING, 100u, 10u);
    TEST_ASSERT_EQUAL(IP_PTR_PENDING, ip_ptr_cache_get(&cache, 0x01020304u, 109u));
    TEST_ASSERT_EQUAL(IP_PTR_NONE, ip_ptr_cache_get(&cache, 0x01020304u, 110u));

    /* Update in place */
    ip_ptr_cache_set(&cache, 0x01020304u, IP_PTR_BLOCK, 110u, 60u);
    TEST_ASSERT_EQUAL(IP_PTR_BLOCK, ip_ptr_cache_get(&cache, 0x01020304u, 169u));
    TEST_ASSERT_EQUAL(IP_PTR_NONE, ip_ptr_cache_get(&cache, 0x01020304u, 170u));

    /* Fill cache and verify shortest-remaining TTL entry gets evicted */
    ip_ptr_cache_clear(&cache);
    for (uint32_t i = 0; i < IP_PTR_CACHE_CAP; i++) {
        uint32_t ttl = (i == 5u) ? 5u : 600u;
        ip_ptr_cache_set(&cache, 0x08080000u + i + 1u, IP_PTR_ALLOW, 100u, ttl);
    }
    ip_ptr_cache_set(&cache, 0x01010101u, IP_PTR_BLOCK, 101u, 300u);
    TEST_ASSERT_EQUAL(IP_PTR_NONE, ip_ptr_cache_get(&cache, 0x08080006u, 101u));
    TEST_ASSERT_EQUAL(IP_PTR_BLOCK, ip_ptr_cache_get(&cache, 0x01010101u, 101u));
    TEST_ASSERT_EQUAL(IP_PTR_ALLOW, ip_ptr_cache_get(&cache, 0x08080001u, 101u));
}

static void test_ptr02_build_query_and_extract_name(void) {
    uint8_t q[128];
    size_t qlen = dns_build_ptr_query(0x01020304u, 0x1234u, q, sizeof(q));
    TEST_ASSERT_GREATER_THAN_UINT(DNS_HEADER_SIZE, qlen);

    dns_query_t parsed;
    TEST_ASSERT_TRUE(dns_parse_query(q, qlen, &parsed));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, parsed.tx_id);
    TEST_ASSERT_EQUAL_UINT16(DNS_TYPE_PTR, parsed.qtype);
    TEST_ASSERT_EQUAL_STRING("4.3.2.1.in-addr.arpa", parsed.qname);

    /* Append a synthetic IN PTR answer pointing to "Ads.Example.COM." (TTL 120) */
    uint8_t resp[256];
    memcpy(resp, q, qlen);
    resp[2] = 0x81u; /* QR=1, RD=1 */
    resp[3] = 0x80u; /* RA=1, NOERROR */
    resp[7] = 0x01u; /* ANCOUNT=1 */

    static const uint8_t ans_name[] = { 3, 'A', 'd', 's', 7, 'E', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'C', 'O', 'M', 0 };
    size_t pos = qlen;
    resp[pos++] = 0xC0u; resp[pos++] = 0x0Cu; /* ptr to question */
    resp[pos++] = 0x00u; resp[pos++] = 12u;   /* PTR */
    resp[pos++] = 0x00u; resp[pos++] = 1u;    /* IN */
    resp[pos++] = 0x00u; resp[pos++] = 0x00u; resp[pos++] = 0x00u; resp[pos++] = 120u;
    resp[pos++] = 0x00u; resp[pos++] = (uint8_t)sizeof(ans_name);
    memcpy(resp + pos, ans_name, sizeof(ans_name));
    pos += sizeof(ans_name);

    char name[128];
    uint32_t ttl = 0u;
    TEST_ASSERT_TRUE(dns_extract_ptr_name(resp, pos, name, sizeof(name), &ttl));
    TEST_ASSERT_EQUAL_STRING("ads.example.com", name);
    TEST_ASSERT_EQUAL_UINT32(120u, ttl);

    /* NXDOMAIN response returns false */
    resp[3] = 0x83u;
    TEST_ASSERT_FALSE(dns_extract_ptr_name(resp, pos, name, sizeof(name), &ttl));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ptr01_cache_states_ttl_and_eviction);
    RUN_TEST(test_ptr02_build_query_and_extract_name);
    return UNITY_END();
}
