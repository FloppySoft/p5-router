#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "dns_codec.h"

void setUp(void) {}
void tearDown(void) {}

static const uint8_t g_block_doms[] = {
    15, 'p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
};
static const uint8_t g_allow_doms[] = {
    11, 'e','x','a','m','p','l','e','.','c','o','m',
};
static policy_view_t g_pol;

static void init_pol(void) {
    memset(&g_pol, 0, sizeof(g_pol));
    g_pol.block_domains = g_block_doms;
    g_pol.block_domain_bytes = sizeof(g_block_doms);
    g_pol.block_domain_count = 1;
    g_pol.allow_domains = g_allow_doms;
    g_pol.allow_domain_bytes = sizeof(g_allow_doms);
    g_pol.allow_domain_count = 1;
}

static size_t encode_qname(uint8_t *out, const char *name) {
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

static size_t build_query(uint8_t *buf, uint16_t tx_id, const char *name, uint16_t qtype) {
    memset(buf, 0, DNS_HEADER_SIZE);
    buf[0] = (uint8_t)(tx_id >> 8);
    buf[1] = (uint8_t)(tx_id & 0xFF);
    buf[2] = 0x01; /* RD=1 */
    buf[5] = 0x01; /* QDCOUNT=1 */
    size_t off = DNS_HEADER_SIZE + encode_qname(buf + DNS_HEADER_SIZE, name);
    buf[off++] = (uint8_t)(qtype >> 8);
    buf[off++] = (uint8_t)(qtype & 0xFF);
    buf[off++] = 0x00;
    buf[off++] = 0x01; /* IN */
    return off;
}

static void test_dn01_valid_query_parse(void) {
    uint8_t req[128];
    size_t len = build_query(req, 0x1234u, "Update.PlayStation.NET", DNS_TYPE_A);
    dns_query_t q;
    TEST_ASSERT_TRUE(dns_parse_query(req, len, &q));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, q.tx_id);
    TEST_ASSERT_EQUAL_UINT16(DNS_TYPE_A, q.qtype);
    TEST_ASSERT_EQUAL_UINT16(DNS_CLASS_IN, q.qclass);
    TEST_ASSERT_EQUAL_STRING("update.playstation.net", q.qname);
}

static void test_dn02_malformed_queries_rejected(void) {
    uint8_t buf[128] = { 0 };
    dns_query_t q;

    /* Too short */
    TEST_ASSERT_FALSE(dns_parse_query(buf, 11, &q));

    /* QR=1 (response packet) */
    size_t len = build_query(buf, 1, "example.com", DNS_TYPE_A);
    buf[2] |= 0x80u;
    TEST_ASSERT_FALSE(dns_parse_query(buf, len, &q));

    /* QDCOUNT=0 and QDCOUNT=2 */
    len = build_query(buf, 1, "example.com", DNS_TYPE_A);
    buf[5] = 0;
    TEST_ASSERT_FALSE(dns_parse_query(buf, len, &q));
    buf[5] = 2;
    TEST_ASSERT_FALSE(dns_parse_query(buf, len, &q));

    /* Self-referencing compression pointer loop at offset 12 */
    memset(buf, 0, 20);
    buf[5] = 1;
    buf[12] = 0xC0u;
    buf[13] = 0x0Cu;
    TEST_ASSERT_FALSE(dns_parse_query(buf, 20, &q));

    /* Forward compression pointer */
    buf[12] = 0xC0u;
    buf[13] = 0x10u;
    TEST_ASSERT_FALSE(dns_parse_query(buf, 20, &q));

    /* Label length 64 (> 63) */
    memset(buf, 0, 90);
    buf[5] = 1;
    buf[12] = 64;
    TEST_ASSERT_FALSE(dns_parse_query(buf, 90, &q));

    /* Empty root name */
    memset(buf, 0, 20);
    buf[5] = 1;
    buf[12] = 0;
    TEST_ASSERT_FALSE(dns_parse_query(buf, 20, &q));
}

static void test_dn03_precedence_rules(void) {
    init_pol();
    dns_policy_ctx_t ctx = {
        .online = false,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .portal_mode = PORTAL_MODE_AUTO_POPUP,
        .client_profile = CLIENT_PROFILE_PHONE,
        .admin_hostname = "router.local",
        .target_hostname = "target.local",
        .target_ip = 0xC0A84D0Au,
        .policy = &g_pol,
    };
    dns_query_t q;
    uint8_t buf[128] = { 0 };

    /* Local admin A vs AAAA */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "router.local", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_LOCAL_A, dns_decide_action(&ctx, &q));
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "router.local", DNS_TYPE_AAAA), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_EMPTY_NOERROR, dns_decide_action(&ctx, &q));

    /* Reserved local namespace */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "other.local", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    /* Blocked domain overrides offline portal even on phone */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "update.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));
}

static void test_dn04_offline_profiles(void) {
    init_pol();
    dns_query_t q;
    uint8_t buf[128] = { 0 };
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "example.com", DNS_TYPE_A), &q));

    dns_policy_ctx_t ctx = {
        .online = false,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .portal_mode = PORTAL_MODE_AUTO_POPUP,
        .client_profile = CLIENT_PROFILE_TARGET,
        .admin_hostname = "router.local",
        .policy = &g_pol,
    };
    /* Console never gets fake portal A */
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    /* Phone gets portal A when popup ON, NXDOMAIN when portal OFF */
    ctx.client_profile = CLIENT_PROFILE_PHONE;
    TEST_ASSERT_EQUAL(DNS_ACT_PORTAL_A, dns_decide_action(&ctx, &q));

    ctx.portal_mode = PORTAL_MODE_OFF;
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));
}

static void test_dn05_online_hybrid_mode(void) {
    init_pol();
    dns_query_t q;
    uint8_t buf[128] = { 0 };
    dns_policy_ctx_t ctx = {
        .online = true,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .portal_mode = PORTAL_MODE_AUTO_POPUP,
        .client_profile = CLIENT_PROFILE_TARGET,
        .admin_hostname = "router.local",
        .policy = &g_pol,
    };

    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "dl.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "example.com", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    ctx.mode = FIREWALL_MODE_ALLOWLIST;
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "other.org", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));
}

static void test_dn06_build_response(void) {
    uint8_t req[128], resp[128];
    size_t req_len = build_query(req, 0xBEEFu, "router.local", DNS_TYPE_A);
    dns_query_t q;
    TEST_ASSERT_TRUE(dns_parse_query(req, req_len, &q));

    size_t rlen = dns_build_response(req, req_len, &q, DNS_ACT_LOCAL_A, 0xC0A84D01u, 2u, resp, sizeof(resp));
    TEST_ASSERT_EQUAL_UINT(req_len + 16u, rlen);
    TEST_ASSERT_EQUAL_HEX8(0xBEu, resp[0]);
    TEST_ASSERT_EQUAL_HEX8(0xEFu, resp[1]);
    TEST_ASSERT_TRUE((resp[2] & 0x84u) == 0x84u); /* QR=1, AA=1 */
    TEST_ASSERT_FALSE((resp[3] & 0x20u) != 0);   /* AD=0 */
    TEST_ASSERT_EQUAL_UINT8(1u, resp[7]);        /* ANCOUNT=1 */

    /* Insufficient buffer rejected */
    TEST_ASSERT_EQUAL_UINT(0u, dns_build_response(req, req_len, &q, DNS_ACT_LOCAL_A, 0xC0A84D01u, 2u, resp, req_len + 4));

    /* NXDOMAIN */
    rlen = dns_build_response(req, req_len, &q, DNS_ACT_NXDOMAIN, 0u, 0u, resp, sizeof(resp));
    TEST_ASSERT_EQUAL_UINT(req_len, rlen);
    TEST_ASSERT_EQUAL_UINT8(DNS_RCODE_NXDOMAIN, resp[3] & 0x0Fu);
    TEST_ASSERT_EQUAL_UINT8(0u, resp[7]);

    /* SERVFAIL (transient upstream error) */
    rlen = dns_build_response(req, req_len, &q, DNS_ACT_SERVFAIL, 0u, 0u, resp, sizeof(resp));
    TEST_ASSERT_EQUAL_UINT(req_len, rlen);
    TEST_ASSERT_TRUE((resp[2] & 0x80u) != 0);
    TEST_ASSERT_FALSE((resp[3] & 0x20u) != 0);
    TEST_ASSERT_EQUAL_UINT8(DNS_RCODE_SERVFAIL, resp[3] & 0x0Fu);
    TEST_ASSERT_EQUAL_UINT8(0u, resp[7]);
}

static void test_dn07_cname_and_https_policy_inspection(void) {
    init_pol();
    uint8_t msg[256];
    memset(msg, 0, DNS_HEADER_SIZE);
    msg[2] = 0x80; /* QR=1 */
    msg[5] = 1;    /* QDCOUNT=1 */
    msg[7] = 1;    /* ANCOUNT=1 */

    size_t off = DNS_HEADER_SIZE + encode_qname(msg + DNS_HEADER_SIZE, "alias.example.com");
    msg[off++] = 0; msg[off++] = 1; /* A */
    msg[off++] = 0; msg[off++] = 1; /* IN */

    /* Answer: CNAME -> update.playstation.net (blocked) */
    msg[off++] = 0xC0; msg[off++] = 0x0C;
    size_t rtype_lo_off = off + 1;
    msg[off++] = 0; msg[off++] = DNS_TYPE_CNAME;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 0; msg[off++] = 60;
    size_t rdlen_off = off;
    off += 2;
    size_t rdata_len = encode_qname(msg + off, "update.playstation.net");
    msg[rdlen_off] = (uint8_t)(rdata_len >> 8);
    msg[rdlen_off + 1] = (uint8_t)(rdata_len & 0xFF);
    size_t total = off + rdata_len;

    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, total, FIREWALL_MODE_BLOCKLIST, &g_pol));

    /* Clean CNAME -> cdn.example.com */
    rdata_len = encode_qname(msg + off, "cdn.example.com");
    msg[rdlen_off] = (uint8_t)(rdata_len >> 8);
    msg[rdlen_off + 1] = (uint8_t)(rdata_len & 0xFF);
    total = off + rdata_len;
    TEST_ASSERT_FALSE(dns_response_violates_policy(msg, total, FIREWALL_MODE_BLOCKLIST, &g_pol));

    /* HTTPS record with root "." TargetName (owner alias) is clean */
    msg[rtype_lo_off] = DNS_TYPE_HTTPS;
    msg[off] = 0; msg[off + 1] = 1; /* SvcPriority=1 */
    msg[off + 2] = 0;               /* TargetName='.' */
    msg[rdlen_off] = 0; msg[rdlen_off + 1] = 3;
    TEST_ASSERT_FALSE(dns_response_violates_policy(msg, off + 3, FIREWALL_MODE_BLOCKLIST, &g_pol));

    /* HTTPS record with blocked TargetName is caught */
    msg[off] = 0; msg[off + 1] = 1;
    size_t target_len = encode_qname(msg + off + 2, "dl.playstation.net");
    msg[rdlen_off] = (uint8_t)((2 + target_len) >> 8);
    msg[rdlen_off + 1] = (uint8_t)((2 + target_len) & 0xFF);
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + 2 + target_len, FIREWALL_MODE_BLOCKLIST, &g_pol));

    /* Malformed truncated answer fails closed */
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + 1, FIREWALL_MODE_BLOCKLIST, &g_pol));
}

static void test_dn08_allowlist_mode_response_inspection(void) {
    init_pol();
    uint8_t msg[256];
    memset(msg, 0, DNS_HEADER_SIZE);
    msg[2] = 0x80; /* QR=1 */
    msg[5] = 1;
    msg[7] = 1;

    size_t off = DNS_HEADER_SIZE + encode_qname(msg + DNS_HEADER_SIZE, "alias.example.com");
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 1;

    msg[off++] = 0xC0; msg[off++] = 0x0C;
    size_t rtype_lo_off = off + 1;
    msg[off++] = 0; msg[off++] = DNS_TYPE_CNAME;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 0; msg[off++] = 60;
    size_t rdlen_off = off;
    off += 2;

    /* Allowlisted CNAME target -> clean */
    size_t rdata_len = encode_qname(msg + off, "cdn.example.com");
    msg[rdlen_off] = (uint8_t)(rdata_len >> 8);
    msg[rdlen_off + 1] = (uint8_t)(rdata_len & 0xFF);
    TEST_ASSERT_FALSE(dns_response_violates_policy(msg, off + rdata_len, FIREWALL_MODE_ALLOWLIST, &g_pol));

    /* Unlisted CNAME target -> rejected in Allowlist mode */
    rdata_len = encode_qname(msg + off, "other.org");
    msg[rdlen_off] = (uint8_t)(rdata_len >> 8);
    msg[rdlen_off + 1] = (uint8_t)(rdata_len & 0xFF);
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + rdata_len, FIREWALL_MODE_ALLOWLIST, &g_pol));

    /* Unlisted HTTPS TargetName -> rejected in Allowlist mode */
    msg[rtype_lo_off] = DNS_TYPE_HTTPS;
    msg[off] = 0; msg[off + 1] = 1;
    size_t tlen = encode_qname(msg + off + 2, "unlisted.net");
    msg[rdlen_off] = (uint8_t)((2 + tlen) >> 8);
    msg[rdlen_off + 1] = (uint8_t)((2 + tlen) & 0xFF);
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + 2 + tlen, FIREWALL_MODE_ALLOWLIST, &g_pol));

    /* NULL policy fails closed */
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + 2 + tlen, FIREWALL_MODE_ALLOWLIST, NULL));
}

static void test_dn09_multi_rr_svcb_and_ptr_loop(void) {
    init_pol();
    uint8_t msg[300];
    memset(msg, 0, DNS_HEADER_SIZE);
    msg[2] = 0x80;
    msg[5] = 1;
    msg[7] = 2; /* ANCOUNT=2 */

    size_t off = DNS_HEADER_SIZE + encode_qname(msg + DNS_HEADER_SIZE, "example.com");
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 1;

    /* RR #1: benign A record (1.2.3.4) */
    msg[off++] = 0xC0; msg[off++] = 0x0C;
    msg[off++] = 0; msg[off++] = DNS_TYPE_A;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 0; msg[off++] = 60;
    msg[off++] = 0; msg[off++] = 4;
    msg[off++] = 1; msg[off++] = 2; msg[off++] = 3; msg[off++] = 4;

    /* RR #2: SVCB pointing to blocked target */
    msg[off++] = 0xC0; msg[off++] = 0x0C;
    msg[off++] = 0; msg[off++] = DNS_TYPE_SVCB;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 0; msg[off++] = 60;
    size_t rdlen_off = off;
    off += 2;
    msg[off] = 0; msg[off + 1] = 1;
    size_t tlen = encode_qname(msg + off + 2, "dl.playstation.net");
    msg[rdlen_off] = (uint8_t)((2 + tlen) >> 8);
    msg[rdlen_off + 1] = (uint8_t)((2 + tlen) & 0xFF);
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + 2 + tlen, FIREWALL_MODE_BLOCKLIST, &g_pol));

    /* RR #2 with self-referencing compression pointer loop -> fails closed */
    msg[off + 2] = 0xC0u;
    msg[off + 3] = (uint8_t)(off + 2);
    msg[rdlen_off] = 0; msg[rdlen_off + 1] = 4;
    TEST_ASSERT_TRUE(dns_response_violates_policy(msg, off + 4, FIREWALL_MODE_BLOCKLIST, &g_pol));
}

static void test_dn10_ps5_local_exp204_and_aaaa_policy(void) {
    init_pol();
    dns_policy_ctx_t ctx = {
        .online = false,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .portal_mode = PORTAL_MODE_EXP_204,
        .client_profile = CLIENT_PROFILE_PHONE,
        .admin_hostname = "router.local",
        .target_hostname = "target.local",
        .target_ip = 0xC0A84D0Au,
        .policy = &g_pol,
    };
    dns_query_t q;
    uint8_t buf[128] = { 0 };

    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "target.local", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_TARGET_A, dns_decide_action(&ctx, &q));
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "target.local", DNS_TYPE_AAAA), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_EMPTY_NOERROR, dns_decide_action(&ctx, &q));
    ctx.target_ip = 0u;
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "target.local", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));
    ctx.target_ip = 0xC0A84D0Au;

    /* Offline EXP_204 phone gets portal A for non-blocked domain */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "example.com", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_PORTAL_A, dns_decide_action(&ctx, &q));
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "example.com", DNS_TYPE_AAAA), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_EMPTY_NOERROR, dns_decide_action(&ctx, &q));

    /* Blocked AAAA returns NXDOMAIN, not EMPTY_NOERROR */
    ctx.online = true;
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "update.playstation.net", DNS_TYPE_AAAA), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    /* Allowlist unlisted AAAA returns NXDOMAIN */
    ctx.mode = FIREWALL_MODE_ALLOWLIST;
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "other.org", DNS_TYPE_AAAA), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));
}

static void test_dn11_build_empty_noerror_and_portal_a(void) {
    uint8_t req[128], resp[128];
    size_t req_len = build_query(req, 0xCAFEu, "example.com", DNS_TYPE_AAAA);
    dns_query_t q;
    TEST_ASSERT_TRUE(dns_parse_query(req, req_len, &q));

    size_t rlen = dns_build_response(req, req_len, &q, DNS_ACT_EMPTY_NOERROR, 0u, 0u, resp, sizeof(resp));
    TEST_ASSERT_EQUAL_UINT(req_len, rlen);
    TEST_ASSERT_TRUE((resp[2] & 0x80u) != 0);
    TEST_ASSERT_EQUAL_UINT8(DNS_RCODE_NOERROR, resp[3] & 0x0Fu);
    TEST_ASSERT_EQUAL_UINT8(0u, resp[7]);

    req_len = build_query(req, 0x1337u, "connectivitycheck.gstatic.com", DNS_TYPE_A);
    TEST_ASSERT_TRUE(dns_parse_query(req, req_len, &q));
    rlen = dns_build_response(req, req_len, &q, DNS_ACT_PORTAL_A, 0xC0A84D01u, 1u, resp, sizeof(resp));
    TEST_ASSERT_EQUAL_UINT(req_len + 16u, rlen);
    TEST_ASSERT_EQUAL_UINT8(DNS_RCODE_NOERROR, resp[3] & 0x0Fu);
    TEST_ASSERT_EQUAL_UINT8(1u, resp[7]);
    TEST_ASSERT_EQUAL_UINT8(192u, resp[req_len + 12u]);
    TEST_ASSERT_EQUAL_UINT8(168u, resp[req_len + 13u]);
    TEST_ASSERT_EQUAL_UINT8(77u, resp[req_len + 14u]);
    TEST_ASSERT_EQUAL_UINT8(1u, resp[req_len + 15u]);
}

static void test_dn12_blocklist_exceptions_longest_suffix(void) {
    /* Block playstation.net (15), except allow gs2.ww.prod.dl.playstation.net (30) */
    const uint8_t blk[] = {
        15, 'p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
        22, 'u','p','d','a','t','e','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
    };
    const uint8_t alw[] = {
        30, 'g','s','2','.','w','w','.','p','r','o','d','.','d','l','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
        22, 'u','p','d','a','t','e','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
    };
    policy_view_t pol;
    memset(&pol, 0, sizeof(pol));
    pol.block_domains = blk;
    pol.block_domain_bytes = sizeof(blk);
    pol.block_domain_count = 2;
    pol.allow_domains = alw;
    pol.allow_domain_bytes = sizeof(alw);
    pol.allow_domain_count = 2;

    dns_policy_ctx_t ctx = {
        .online = true,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .portal_mode = PORTAL_MODE_AUTO_POPUP,
        .client_profile = CLIENT_PROFILE_TARGET,
        .admin_hostname = "router.local",
        .policy = &pol,
    };
    dns_query_t q;
    uint8_t buf[128] = { 0 };

    /* Longer allow exception overrides parent blocklist rule */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "gs2.ww.prod.dl.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    /* Subdomain of allowed exception stays allowed */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "cdn.gs2.ww.prod.dl.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    /* Other playstation.net host stays blocked */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "telemetry.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    /* Exact tie (22 vs 22 on update.playstation.net) fails closed -> BLOCKED */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "dus01.ps5.update.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));
}

static void test_dn13_is_allow_exception_partitions(void) {
    const uint8_t blk[] = {
        15, 'p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
        22, 'u','p','d','a','t','e','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
    };
    const uint8_t alw[] = {
        30, 'g','s','2','.','w','w','.','p','r','o','d','.','d','l','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
        22, 'u','p','d','a','t','e','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
    };
    policy_view_t pol;
    memset(&pol, 0, sizeof(pol));
    pol.block_domains = blk; pol.block_domain_bytes = sizeof(blk); pol.block_domain_count = 2;
    pol.allow_domains = alw; pol.allow_domain_bytes = sizeof(alw); pol.allow_domain_count = 2;

    TEST_ASSERT_FALSE(dns_is_allow_exception("example.com", &pol));
    TEST_ASSERT_FALSE(dns_is_allow_exception("playstation.net", &pol));
    TEST_ASSERT_FALSE(dns_is_allow_exception("update.playstation.net", &pol)); /* tie */
    TEST_ASSERT_TRUE(dns_is_allow_exception("gs2.ww.prod.dl.playstation.net", &pol));
}

static void test_dn14_extract_ipv4_answers(void) {
    uint8_t msg[256];
    memset(msg, 0, DNS_HEADER_SIZE);
    msg[2] = 0x80;
    msg[5] = 1; /* QDCOUNT=1 */
    msg[7] = 3; /* ANCOUNT=3: CNAME, A (ttl=120), A (ttl=45) */

    size_t off = DNS_HEADER_SIZE + encode_qname(msg + DNS_HEADER_SIZE, "gs2.ww.prod.dl.playstation.net");
    msg[off++] = 0; msg[off++] = 1; msg[off++] = 0; msg[off++] = 1;

    /* RR #1: CNAME (skipped) */
    msg[off++] = 0xC0; msg[off++] = 0x0C;
    msg[off++] = 0; msg[off++] = DNS_TYPE_CNAME;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 1; msg[off++] = 44; /* TTL=300 */
    size_t rd_off = off; off += 2;
    size_t clen = encode_qname(msg + off, "cdn.example.com");
    msg[rd_off] = (uint8_t)(clen >> 8); msg[rd_off + 1] = (uint8_t)(clen & 0xFF);
    off += clen;

    /* RR #2: A 198.51.100.10 TTL=120 */
    msg[off++] = 0xC0; msg[off++] = 0x0C;
    msg[off++] = 0; msg[off++] = DNS_TYPE_A;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 0; msg[off++] = 120;
    msg[off++] = 0; msg[off++] = 4;
    msg[off++] = 198; msg[off++] = 51; msg[off++] = 100; msg[off++] = 10;

    /* RR #3: A 203.0.113.20 TTL=45 */
    msg[off++] = 0xC0; msg[off++] = 0x0C;
    msg[off++] = 0; msg[off++] = DNS_TYPE_A;
    msg[off++] = 0; msg[off++] = 1;
    msg[off++] = 0; msg[off++] = 0; msg[off++] = 0; msg[off++] = 45;
    msg[off++] = 0; msg[off++] = 4;
    msg[off++] = 203; msg[off++] = 0; msg[off++] = 113; msg[off++] = 20;

    uint32_t ips[4] = { 0 };
    uint32_t min_ttl = 0;
    size_t n = dns_extract_ipv4_answers(msg, off, ips, 4, &min_ttl);
    TEST_ASSERT_EQUAL_UINT(2u, n);
    TEST_ASSERT_EQUAL_HEX32(0xC633640Au, ips[0]);
    TEST_ASSERT_EQUAL_HEX32(0xCB007114u, ips[1]);
    TEST_ASSERT_EQUAL_UINT32(45u, min_ttl);

    /* Output cap smaller than RR count stops safely */
    TEST_ASSERT_EQUAL_UINT(1u, dns_extract_ipv4_answers(msg, off, ips, 1, &min_ttl));
    TEST_ASSERT_EQUAL_UINT32(120u, min_ttl);

    /* Truncated answer stops safely */
    TEST_ASSERT_EQUAL_UINT(1u, dns_extract_ipv4_answers(msg, off - 2, ips, 4, &min_ttl));
}

static void test_dn15_console_training_mode(void) {
    static const uint8_t exc_allow[] = {
        11, 'e','x','a','m','p','l','e','.','c','o','m',
        20, 'g','a','m','e','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
    };
    init_pol();
    g_pol.allow_domains = exc_allow;
    g_pol.allow_domain_bytes = sizeof(exc_allow);
    g_pol.allow_domain_count = 2;

    dns_policy_ctx_t ctx = {
        .online = true,
        .training_mode = true,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .portal_mode = PORTAL_MODE_AUTO_POPUP,
        .client_profile = CLIENT_PROFILE_TARGET,
        .admin_hostname = "router.local",
        .target_hostname = "target.local",
        .target_ip = 0xC0A84D0Au,
        .policy = &g_pol,
    };
    dns_query_t q;
    uint8_t buf[128] = { 0 };

    /* DN-T1: unmatched domain blocked as training block on console */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 1, "random.org", DNS_TYPE_A), &q));
    TEST_ASSERT_TRUE(dns_is_training_blocked(&ctx, q.qname));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    /* DN-T2: explicit allowlist and allow-exception both forward */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 2, "example.com", DNS_TYPE_A), &q));
    TEST_ASSERT_FALSE(dns_is_training_blocked(&ctx, q.qname));
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 3, "game.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_FALSE(dns_is_training_blocked(&ctx, q.qname));
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    /* DN-T3: explicit policy block stays regular block, not training block */
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 4, "update.playstation.net", DNS_TYPE_A), &q));
    TEST_ASSERT_FALSE(dns_is_training_blocked(&ctx, q.qname));
    TEST_ASSERT_EQUAL(DNS_ACT_NXDOMAIN, dns_decide_action(&ctx, &q));

    /* DN-T4: phone client is unaffected by target Training Mode */
    ctx.client_profile = CLIENT_PROFILE_PHONE;
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 5, "random.org", DNS_TYPE_A), &q));
    TEST_ASSERT_FALSE(dns_is_training_blocked(&ctx, q.qname));
    TEST_ASSERT_EQUAL(DNS_ACT_FORWARD, dns_decide_action(&ctx, &q));

    /* DN-T5: local recovery names always resolve even during Training Mode */
    ctx.client_profile = CLIENT_PROFILE_TARGET;
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 6, "router.local", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_LOCAL_A, dns_decide_action(&ctx, &q));
    TEST_ASSERT_TRUE(dns_parse_query(buf, build_query(buf, 7, "target.local", DNS_TYPE_A), &q));
    TEST_ASSERT_EQUAL(DNS_ACT_TARGET_A, dns_decide_action(&ctx, &q));
}

static void test_dn16_parent_domain_vs_exact_block(void) {
    const uint8_t blk[] = {
        8, 's','o','n','y','.','c','o','m',
        25, 'b','l','o','c','k','e','.','s','u','b','d','o','m','a','i','n','.','s','o','n','y','.','c','o','m',
    };
    const uint8_t alw[] = {
        11, 'o','k','.','s','o','n','y','.','c','o','m',
    };
    policy_view_t pol;
    memset(&pol, 0, sizeof(pol));
    pol.block_domains = blk; pol.block_domain_bytes = sizeof(blk); pol.block_domain_count = 2;
    pol.allow_domains = alw; pol.allow_domain_bytes = sizeof(alw); pol.allow_domain_count = 1;

    dns_policy_ctx_t ctx = {
        .online = true,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .policy = &pol,
    };

    /* Exact rule hits -> false (reported as BLOCKED) */
    TEST_ASSERT_FALSE(dns_is_parent_domain_blocked(&ctx, "sony.com"));
    TEST_ASSERT_FALSE(dns_is_parent_domain_blocked(&ctx, "blocke.subdomain.sony.com"));

    /* Broader parent rule hits -> true (reported as DOMAIN) */
    TEST_ASSERT_TRUE(dns_is_parent_domain_blocked(&ctx, "foo.sony.com"));

    /* Allow exception overriding parent block -> false */
    TEST_ASSERT_FALSE(dns_is_parent_domain_blocked(&ctx, "ok.sony.com"));

    /* Unmatched domain -> false */
    TEST_ASSERT_FALSE(dns_is_parent_domain_blocked(&ctx, "example.com"));

    /* Allowlist mode -> false */
    ctx.mode = FIREWALL_MODE_ALLOWLIST;
    TEST_ASSERT_FALSE(dns_is_parent_domain_blocked(&ctx, "foo.sony.com"));
}

static void test_dn17_ptr_query_and_extract_name(void) {
    uint8_t q[128];
    size_t qlen = dns_build_ptr_query(0xC0A84D0Au, 0x1234u, q, sizeof(q));
    TEST_ASSERT_GREATER_THAN_UINT(DNS_HEADER_SIZE, qlen);
    TEST_ASSERT_EQUAL_UINT8(0x12u, q[0]);
    TEST_ASSERT_EQUAL_UINT8(0x34u, q[1]);

    dns_query_t parsed;
    TEST_ASSERT_TRUE(dns_parse_query(q, qlen, &parsed));
    TEST_ASSERT_EQUAL_UINT16(DNS_TYPE_PTR, parsed.qtype);
    TEST_ASSERT_EQUAL_STRING("10.77.168.192.in-addr.arpa", parsed.qname);

    /* Build a PTR response pointing back to "ads.example.com" */
    uint8_t resp[256];
    memcpy(resp, q, qlen);
    resp[2] = 0x81u; /* QR=1, RD=1 */
    resp[3] = 0x80u; /* RA=1, NOERROR */
    resp[7] = 1u;    /* ANCOUNT=1 */
    size_t off = qlen;
    resp[off++] = 0xC0u; resp[off++] = 0x0Cu;
    resp[off++] = 0x00u; resp[off++] = DNS_TYPE_PTR;
    resp[off++] = 0x00u; resp[off++] = DNS_CLASS_IN;
    resp[off++] = 0x00u; resp[off++] = 0x00u; resp[off++] = 0x01u; resp[off++] = 0x2Cu; /* TTL=300 */
    size_t rdlen_off = off;
    off += 2u;
    size_t rdata_len = encode_qname(resp + off, "ADS.Example.COM");
    resp[rdlen_off] = (uint8_t)(rdata_len >> 8);
    resp[rdlen_off + 1u] = (uint8_t)(rdata_len & 0xFFu);
    off += rdata_len;

    char name[DOMAIN_MAX_LEN + 1];
    uint32_t ttl = 0u;
    TEST_ASSERT_TRUE(dns_extract_ptr_name(resp, off, name, sizeof(name), &ttl));
    TEST_ASSERT_EQUAL_STRING("ads.example.com", name);
    TEST_ASSERT_EQUAL_UINT32(300u, ttl);

    /* Too-small buffer and missing ANCOUNT fail closed */
    TEST_ASSERT_EQUAL_UINT(0u, dns_build_ptr_query(0x01020304u, 1u, q, 10u));
    resp[7] = 0u;
    TEST_ASSERT_FALSE(dns_extract_ptr_name(resp, off, name, sizeof(name), &ttl));
}

static void test_dn18_decode_name_compressed_and_boundaries(void) {
    /* Valid compressed RR name using backward pointer to question qname (0xC00C) */
    uint8_t msg[256];
    memset(msg, 0, sizeof(msg));
    msg[5] = 1u; /* QDCOUNT=1 */
    msg[7] = 1u; /* ANCOUNT=1 */
    size_t off = DNS_HEADER_SIZE + encode_qname(msg + DNS_HEADER_SIZE, "example.com");
    msg[off++] = 0x00u; msg[off++] = DNS_TYPE_A;
    msg[off++] = 0x00u; msg[off++] = DNS_CLASS_IN;
    msg[off++] = 0xC0u; msg[off++] = 0x0Cu; /* compressed owner name */
    msg[off++] = 0x00u; msg[off++] = DNS_TYPE_A;
    msg[off++] = 0x00u; msg[off++] = DNS_CLASS_IN;
    msg[off++] = 0x00u; msg[off++] = 0x00u; msg[off++] = 0x00u; msg[off++] = 60u;
    msg[off++] = 0x00u; msg[off++] = 4u;
    msg[off++] = 93u; msg[off++] = 184u; msg[off++] = 216u; msg[off++] = 34u;

    uint32_t ips[2] = { 0 };
    uint32_t ttl = 0u;
    TEST_ASSERT_EQUAL_UINT(1u, dns_extract_ipv4_answers(msg, off, ips, 2u, &ttl));
    TEST_ASSERT_EQUAL_HEX32(0x5DB8D822u, ips[0]);

    /* Exact 63-char label query parses cleanly */
    char long_lbl[64];
    memset(long_lbl, 'a', 63);
    long_lbl[63] = '\0';
    char fqdn[80];
    snprintf(fqdn, sizeof(fqdn), "%s.com", long_lbl);
    uint8_t q[160];
    memset(q, 0, DNS_HEADER_SIZE);
    q[5] = 1u;
    size_t qoff = DNS_HEADER_SIZE + encode_qname(q + DNS_HEADER_SIZE, fqdn);
    q[qoff++] = 0x00u; q[qoff++] = DNS_TYPE_A;
    q[qoff++] = 0x00u; q[qoff++] = DNS_CLASS_IN;
    dns_query_t pq;
    TEST_ASSERT_TRUE(dns_parse_query(q, qoff, &pq));
    TEST_ASSERT_EQUAL_STRING(fqdn, pq.qname);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_dn01_valid_query_parse);
    RUN_TEST(test_dn02_malformed_queries_rejected);
    RUN_TEST(test_dn03_precedence_rules);
    RUN_TEST(test_dn04_offline_profiles);
    RUN_TEST(test_dn05_online_hybrid_mode);
    RUN_TEST(test_dn06_build_response);
    RUN_TEST(test_dn07_cname_and_https_policy_inspection);
    RUN_TEST(test_dn08_allowlist_mode_response_inspection);
    RUN_TEST(test_dn09_multi_rr_svcb_and_ptr_loop);
    RUN_TEST(test_dn10_ps5_local_exp204_and_aaaa_policy);
    RUN_TEST(test_dn11_build_empty_noerror_and_portal_a);
    RUN_TEST(test_dn12_blocklist_exceptions_longest_suffix);
    RUN_TEST(test_dn13_is_allow_exception_partitions);
    RUN_TEST(test_dn14_extract_ipv4_answers);
    RUN_TEST(test_dn15_console_training_mode);
    RUN_TEST(test_dn16_parent_domain_vs_exact_block);
    RUN_TEST(test_dn17_ptr_query_and_extract_name);
    RUN_TEST(test_dn18_decode_name_compressed_and_boundaries);
    return UNITY_END();
}
