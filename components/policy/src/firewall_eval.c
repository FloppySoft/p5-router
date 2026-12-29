#include "firewall_eval.h"
#include "ipv4_matcher.h"
#include "subnet_check.h"

bool firewall_verdict_is_drop(fw_verdict_t v) {
    return v != FW_ALLOW && v != FW_ALLOW_LOCAL && v != FW_REDIRECT_DNS;
}

fw_verdict_t firewall_eval_packet(const fw_context_t *ctx, const fw_packet_t *pkt) {
    if (!ctx || !pkt) {
        return FW_DROP_GATE_CLOSED;
    }

    /* Drop non-IPv4 frames (including IPv6 0x86DD) on any checked path */
    if (pkt->ethertype != FW_ETHERTYPE_IPV4) {
        return FW_DROP_NON_IPV4;
    }

    /* Downstream traffic addressed to the router itself stays alive even offline */
    if (pkt->direction == FW_DIR_DOWN_TO_UP && pkt->dst_ip == ctx->ap_ip) {
        return FW_ALLOW_LOCAL;
    }

    /* Same-subnet AP-to-AP traffic (e.g. target <-> phone/laptop) stays local even offline */
    if (pkt->direction == FW_DIR_DOWN_TO_UP &&
        ipv4_in_cidr(pkt->src_ip, ctx->ap_ip, ctx->ap_mask) &&
        ipv4_in_cidr(pkt->dst_ip, ctx->ap_ip, ctx->ap_mask)) {
        return FW_ALLOW_LOCAL;
    }

    /* AP DHCP Discover/Request (UDP 68->67 to broadcast or AP IP, src 0.0.0.0 or AP subnet) */
    if (pkt->direction == FW_DIR_DOWN_TO_UP &&
        !pkt->is_non_initial_fragment &&
        pkt->protocol == FW_PROTO_UDP &&
        pkt->src_port == 68u && pkt->dst_port == 67u &&
        (pkt->dst_ip == 0xFFFFFFFFu || pkt->dst_ip == ctx->ap_ip) &&
        (pkt->src_ip == 0u || ipv4_in_cidr(pkt->src_ip, ctx->ap_ip, ctx->ap_mask))) {
        return FW_ALLOW_LOCAL;
    }

    /* AP mDNS (UDP -> 224.0.0.251:5353) stays local so router.local resolves offline & online */
    if (pkt->direction == FW_DIR_DOWN_TO_UP &&
        !pkt->is_non_initial_fragment &&
        pkt->protocol == FW_PROTO_UDP &&
        pkt->dst_ip == 0xE00000FBu &&
        pkt->dst_port == 5353u &&
        ipv4_in_cidr(pkt->src_ip, ctx->ap_ip, ctx->ap_mask)) {
        return FW_ALLOW_LOCAL;
    }

    /* STA DHCP Offer/ACK (UDP 67->68) must be allowed even while CONNECTING (gate closed) */
    if (pkt->direction == FW_DIR_UP_TO_DOWN &&
        !pkt->is_non_initial_fragment &&
        pkt->protocol == FW_PROTO_UDP &&
        pkt->src_port == 67u && pkt->dst_port == 68u) {
        return FW_ALLOW_LOCAL;
    }

    /* Independent fail-closed forwarding gate */
    if (!ctx->gate_open || !ctx->policy) {
        return FW_DROP_GATE_CLOSED;
    }

    /* Upstream -> downstream: only established NAPT return traffic permitted */
    if (pkt->direction == FW_DIR_UP_TO_DOWN) {
        if (!pkt->matches_established_napt) {
            return FW_DROP_INBOUND;
        }
        return FW_ALLOW;
    }

    /* Spoofed source check on downstream -> upstream traffic */
    if (!ipv4_in_cidr(pkt->src_ip, ctx->ap_ip, ctx->ap_mask)) {
        return FW_DROP_SPOOFED_SRC;
    }

    /* Isolate upstream home LAN & special IPv4 ranges */
    if (ipv4_is_private_or_special(pkt->dst_ip)) {
        return FW_DROP_PRIVATE_DST;
    }
    if (ctx->sta_subnet_valid &&
        ipv4_in_cidr(pkt->dst_ip, ctx->sta_ip, ctx->sta_mask)) {
        return FW_DROP_PRIVATE_DST;
    }

    /* Non-initial fragments lack transport headers — fail closed */
    if (pkt->is_non_initial_fragment) {
        return FW_DROP_FRAGMENT;
    }

    bool is_tcp_or_udp = (pkt->protocol == FW_PROTO_TCP || pkt->protocol == FW_PROTO_UDP);

    /* Block DoT (TCP/853) and DoQ (UDP/853) */
    if (is_tcp_or_udp && pkt->dst_port == 853u) {
        return FW_DROP_DOT_DOQ;
    }

    /* Redirect external DNS (UDP/TCP 53) to local resolver */
    if (is_tcp_or_udp && pkt->dst_port == 53u) {
        return FW_REDIRECT_DNS;
    }

    /* Hybrid profile rule matching */
    if (ctx->mode == FIREWALL_MODE_ALLOWLIST) {
        if (ipv4_exact_table_contains(ctx->policy->allow_ips, ctx->policy->allow_ip_count, pkt->dst_ip) ||
            ipv4_cidr_table_contains(ctx->policy->allow_cidrs, ctx->policy->allow_cidr_count, pkt->dst_ip)) {
            return FW_ALLOW;
        }
        return FW_DROP_ALLOWLIST;
    }

    /* Default: FIREWALL_MODE_BLOCKLIST */
    if (ipv4_exact_table_contains(ctx->policy->block_ips, ctx->policy->block_ip_count, pkt->dst_ip) ||
        ipv4_cidr_table_contains(ctx->policy->block_cidrs, ctx->policy->block_cidr_count, pkt->dst_ip)) {
        if (ctx->allow_pins && ip_pin_contains(ctx->allow_pins, pkt->dst_ip, ctx->now_sec)) {
            return FW_ALLOW;
        }
        return FW_DROP_BLOCKLIST;
    }
    return FW_ALLOW;
}
