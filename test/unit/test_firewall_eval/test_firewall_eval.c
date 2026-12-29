#include <string.h>
#include <unity.h>

#include "firewall_eval.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t g_block_ips[4];
static uint8_t g_allow_ips[4];
static policy_view_t g_policy;

static fw_context_t base_ctx(void) {
    policy_write_u32_le(g_block_ips, 0xC633640Au); /* 198.51.100.10 */
    policy_write_u32_le(g_allow_ips, 0xCB00710Au); /* 203.0.113.10 */
    memset(&g_policy, 0, sizeof(g_policy));
    g_policy.block_ips = g_block_ips;
    g_policy.block_ip_count = 1;
    g_policy.allow_ips = g_allow_ips;
    g_policy.allow_ip_count = 1;

    fw_context_t ctx = {
        .gate_open = true,
        .mode = FIREWALL_MODE_BLOCKLIST,
        .ap_ip = 0xC0A84D01u,   /* 192.168.77.1 */
        .ap_mask = 0xFFFFFF00u,
        .sta_subnet_valid = true,
        .sta_ip = 0x2D2D2D01u,  /* simulated non-RFC1918 uplink subnet 45.45.45.0/24 */
        .sta_mask = 0xFFFFFF00u,
        .policy = &g_policy,
    };
    return ctx;
}

static fw_packet_t base_pkt(void) {
    fw_packet_t pkt = {
        .direction = FW_DIR_DOWN_TO_UP,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = FW_PROTO_TCP,
        .src_ip = 0xC0A84D0Au, /* 192.168.77.10 (PS5) */
        .dst_ip = 0x01010101u, /* 1.1.1.1 */
        .dst_port = 443u,
    };
    return pkt;
}

static void test_fw01_local_traffic_survives_offline(void) {
    fw_context_t ctx = base_ctx();
    ctx.gate_open = false;
    fw_packet_t pkt = base_pkt();
    pkt.dst_ip = ctx.ap_ip;
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &pkt));
    TEST_ASSERT_FALSE(firewall_verdict_is_drop(FW_ALLOW_LOCAL));
}

static void test_fw02_gate_closed_and_null_policy_drop(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();

    ctx.gate_open = false;
    TEST_ASSERT_EQUAL(FW_DROP_GATE_CLOSED, firewall_eval_packet(&ctx, &pkt));

    ctx.gate_open = true;
    ctx.policy = NULL;
    TEST_ASSERT_EQUAL(FW_DROP_GATE_CLOSED, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw03_non_ipv4_and_ipv6_dropped(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();
    pkt.ethertype = FW_ETHERTYPE_IPV6;
    TEST_ASSERT_EQUAL(FW_DROP_NON_IPV4, firewall_eval_packet(&ctx, &pkt));
    pkt.ethertype = 0x0806u;
    TEST_ASSERT_EQUAL(FW_DROP_NON_IPV4, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw04_inbound_guard(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();
    pkt.direction = FW_DIR_UP_TO_DOWN;
    pkt.matches_established_napt = false;
    TEST_ASSERT_EQUAL(FW_DROP_INBOUND, firewall_eval_packet(&ctx, &pkt));

    pkt.matches_established_napt = true;
    TEST_ASSERT_EQUAL(FW_ALLOW, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw05_spoofed_source_dropped(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();
    pkt.src_ip = 0xC0A80132u;
    TEST_ASSERT_EQUAL(FW_DROP_SPOOFED_SRC, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw06_private_and_uplink_lan_dropped(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();
    const uint32_t bad[] = {
        0x0A000001u, 0xC0A80101u, 0xAC100505u, 0x64400001u,
        0xA9FE0101u, 0x7F000001u, 0xE00000FBu, 0x2D2D2D05u /* sta_subnet */
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        pkt.dst_ip = bad[i];
        TEST_ASSERT_EQUAL(FW_DROP_PRIVATE_DST, firewall_eval_packet(&ctx, &pkt));
    }
}

static void test_fw07_dot_doq_and_dns_redirect(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();

    pkt.dst_port = 853u;
    pkt.protocol = FW_PROTO_TCP;
    TEST_ASSERT_EQUAL(FW_DROP_DOT_DOQ, firewall_eval_packet(&ctx, &pkt));
    pkt.protocol = FW_PROTO_UDP;
    TEST_ASSERT_EQUAL(FW_DROP_DOT_DOQ, firewall_eval_packet(&ctx, &pkt));

    pkt.dst_port = 53u;
    pkt.protocol = FW_PROTO_UDP;
    TEST_ASSERT_EQUAL(FW_REDIRECT_DNS, firewall_eval_packet(&ctx, &pkt));
    pkt.protocol = FW_PROTO_TCP;
    TEST_ASSERT_EQUAL(FW_REDIRECT_DNS, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw08_non_initial_fragment_dropped(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();
    pkt.is_non_initial_fragment = true;
    TEST_ASSERT_EQUAL(FW_DROP_FRAGMENT, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw09_hybrid_blocklist_vs_allowlist(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();

    /* Blocklist mode */
    ctx.mode = FIREWALL_MODE_BLOCKLIST;
    pkt.dst_ip = 0xC633640Au; /* blocked */
    TEST_ASSERT_EQUAL(FW_DROP_BLOCKLIST, firewall_eval_packet(&ctx, &pkt));
    pkt.dst_ip = 0xCB00710Au; /* allowed */
    TEST_ASSERT_EQUAL(FW_ALLOW, firewall_eval_packet(&ctx, &pkt));
    pkt.dst_ip = 0x08080808u; /* unlisted */
    TEST_ASSERT_EQUAL(FW_ALLOW, firewall_eval_packet(&ctx, &pkt));

    /* Allowlist mode */
    ctx.mode = FIREWALL_MODE_ALLOWLIST;
    pkt.dst_ip = 0xC633640Au; /* blocked */
    TEST_ASSERT_EQUAL(FW_DROP_ALLOWLIST, firewall_eval_packet(&ctx, &pkt));
    pkt.dst_ip = 0xCB00710Au; /* allowed */
    TEST_ASSERT_EQUAL(FW_ALLOW, firewall_eval_packet(&ctx, &pkt));
    pkt.dst_ip = 0x08080808u; /* unlisted */
    TEST_ASSERT_EQUAL(FW_DROP_ALLOWLIST, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw10_dhcp_carveouts_ap_and_sta(void) {
    fw_context_t ctx = base_ctx();
    ctx.gate_open = false;

    /* AP DHCP Discover (0.0.0.0:68 -> 255.255.255.255:67) allowed offline & online */
    fw_packet_t ap_dhcp = {
        .direction = FW_DIR_DOWN_TO_UP,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = FW_PROTO_UDP,
        .src_ip = 0u,
        .dst_ip = 0xFFFFFFFFu,
        .src_port = 68u,
        .dst_port = 67u,
    };
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &ap_dhcp));
    ctx.gate_open = true;
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &ap_dhcp));

    /* Spoofed non-AP source trying to talk to DHCP server still blocked */
    ap_dhcp.src_ip = 0xC0A80150u;
    TEST_ASSERT_EQUAL(FW_DROP_SPOOFED_SRC, firewall_eval_packet(&ctx, &ap_dhcp));

    /* STA DHCP Offer/ACK (UDP 67 -> 68) allowed even while gate closed (CONNECTING) */
    ctx.gate_open = false;
    fw_packet_t sta_dhcp = {
        .direction = FW_DIR_UP_TO_DOWN,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = FW_PROTO_UDP,
        .src_ip = 0xC0A80101u,
        .dst_ip = 0xFFFFFFFFu,
        .src_port = 67u,
        .dst_port = 68u,
    };
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &sta_dhcp));
}

static void test_fw11_ap_to_ap_same_subnet_allowed_local(void) {
    fw_context_t ctx = base_ctx();
    ctx.gate_open = false;

    /* PS5 (192.168.77.2) -> laptop (192.168.77.3) allowed offline and online */
    fw_packet_t local_peer = {
        .direction = FW_DIR_DOWN_TO_UP,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = FW_PROTO_TCP,
        .src_ip = 0xC0A84D02u,
        .dst_ip = 0xC0A84D03u,
        .src_port = 10101u,
        .dst_port = 54321u,
    };
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &local_peer));
    ctx.gate_open = true;
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &local_peer));

    /* Spoofed source targeting AP subnet must still be dropped */
    local_peer.src_ip = 0xC0A80A05u;
    TEST_ASSERT_EQUAL(FW_DROP_SPOOFED_SRC, firewall_eval_packet(&ctx, &local_peer));

    /* Downstream AP client targeting upstream LAN must still be dropped */
    local_peer.src_ip = 0xC0A84D02u;
    local_peer.dst_ip = 0xC0A80101u;
    TEST_ASSERT_EQUAL(FW_DROP_PRIVATE_DST, firewall_eval_packet(&ctx, &local_peer));
}

static void test_fw12_ap_non_ipv4_and_non_dhcp_broadcast(void) {
    fw_context_t ctx = base_ctx();
    ctx.gate_open = false;

    /* Non-IPv4 (IPv6) between two AP IPs must still be dropped */
    fw_packet_t v6 = {
        .direction = FW_DIR_DOWN_TO_UP,
        .ethertype = 0x86DDu,
        .src_ip = 0xC0A84D02u,
        .dst_ip = 0xC0A84D03u,
    };
    TEST_ASSERT_EQUAL(FW_DROP_NON_IPV4, firewall_eval_packet(&ctx, &v6));

    /* Non-DHCP broadcast (UDP 9302) must be dropped offline and online */
    fw_packet_t bcast = {
        .direction = FW_DIR_DOWN_TO_UP,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = FW_PROTO_UDP,
        .src_ip = 0xC0A84D02u,
        .dst_ip = 0xFFFFFFFFu,
        .src_port = 9302u,
        .dst_port = 9302u,
    };
    TEST_ASSERT_EQUAL(FW_DROP_GATE_CLOSED, firewall_eval_packet(&ctx, &bcast));
    ctx.gate_open = true;
    TEST_ASSERT_EQUAL(FW_DROP_PRIVATE_DST, firewall_eval_packet(&ctx, &bcast));
}

static void test_fw13_pinned_allow_exception_integration(void) {
    ip_pin_table_t pins;
    ip_pin_init(&pins);

    fw_context_t ctx = base_ctx();
    ctx.allow_pins = &pins;
    ctx.now_sec = 100u;

    fw_packet_t pkt = base_pkt();
    pkt.dst_ip = 0xC633640Au; /* matches blocked IP 198.51.100.10 in base_ctx */

    /* Unpinned -> still dropped */
    TEST_ASSERT_EQUAL(FW_DROP_BLOCKLIST, firewall_eval_packet(&ctx, &pkt));

    /* Actively pinned -> allowed in BLOCKLIST mode */
    ip_pin_add(&pins, pkt.dst_ip, 100u, 30u);
    TEST_ASSERT_EQUAL(FW_ALLOW, firewall_eval_packet(&ctx, &pkt));

    /* Expired pin -> dropped again */
    ctx.now_sec = 130u;
    TEST_ASSERT_EQUAL(FW_DROP_BLOCKLIST, firewall_eval_packet(&ctx, &pkt));

    /* Gate closed and ALLOWLIST mode ignore pins (fail closed) */
    ctx.now_sec = 105u;
    ctx.gate_open = false;
    TEST_ASSERT_EQUAL(FW_DROP_GATE_CLOSED, firewall_eval_packet(&ctx, &pkt));
    ctx.gate_open = true;
    ctx.mode = FIREWALL_MODE_ALLOWLIST;
    TEST_ASSERT_EQUAL(FW_DROP_ALLOWLIST, firewall_eval_packet(&ctx, &pkt));
}

static void test_fw14_mdns_local_carveout(void) {
    fw_context_t ctx = base_ctx();
    fw_packet_t pkt = base_pkt();
    pkt.direction = FW_DIR_DOWN_TO_UP;
    pkt.protocol = FW_PROTO_UDP;
    pkt.src_ip = 0xC0A84D03u; /* 192.168.77.3 */
    pkt.dst_ip = 0xE00000FBu; /* 224.0.0.251 */
    pkt.src_port = 5353u;
    pkt.dst_port = 5353u;

    /* Allowed locally both offline (gate closed) and online */
    ctx.gate_open = false;
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &pkt));
    ctx.gate_open = true;
    TEST_ASSERT_EQUAL(FW_ALLOW_LOCAL, firewall_eval_packet(&ctx, &pkt));

    /* Other multicast address or non-5353 port still dropped */
    pkt.dst_ip = 0xE00000FCu; /* LLMNR 224.0.0.252 */
    TEST_ASSERT_EQUAL(FW_DROP_PRIVATE_DST, firewall_eval_packet(&ctx, &pkt));
    pkt.dst_ip = 0xE00000FBu;
    pkt.dst_port = 1234u;
    TEST_ASSERT_EQUAL(FW_DROP_PRIVATE_DST, firewall_eval_packet(&ctx, &pkt));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_fw01_local_traffic_survives_offline);
    RUN_TEST(test_fw02_gate_closed_and_null_policy_drop);
    RUN_TEST(test_fw03_non_ipv4_and_ipv6_dropped);
    RUN_TEST(test_fw04_inbound_guard);
    RUN_TEST(test_fw05_spoofed_source_dropped);
    RUN_TEST(test_fw06_private_and_uplink_lan_dropped);
    RUN_TEST(test_fw07_dot_doq_and_dns_redirect);
    RUN_TEST(test_fw08_non_initial_fragment_dropped);
    RUN_TEST(test_fw09_hybrid_blocklist_vs_allowlist);
    RUN_TEST(test_fw10_dhcp_carveouts_ap_and_sta);
    RUN_TEST(test_fw11_ap_to_ap_same_subnet_allowed_local);
    RUN_TEST(test_fw12_ap_non_ipv4_and_non_dhcp_broadcast);
    RUN_TEST(test_fw13_pinned_allow_exception_integration);
    RUN_TEST(test_fw14_mdns_local_carveout);
    return UNITY_END();
}
