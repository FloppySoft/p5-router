#include "dns_codec.h"

#include <limits.h>
#include <string.h>

#define DNS_MAX_PTR_JUMPS 8u

static bool decode_name(const uint8_t *msg,
                        size_t len,
                        size_t start_off,
                        char *out,
                        size_t out_size,
                        size_t *after_off) {
    if (!msg || !out || out_size == 0 || start_off >= len) {
        return false;
    }

    size_t pos = start_off;
    size_t out_pos = 0;
    size_t jumps = 0;
    bool jumped = false;
    size_t end_pos = 0;

    while (pos < len) {
        uint8_t label_len = msg[pos];
        if (label_len == 0) {
            if (!jumped) {
                end_pos = pos + 1;
            }
            if (out_pos == 0) {
                return false; /* Reject empty root query name */
            }
            out[out_pos] = '\0';
            if (after_off) {
                *after_off = end_pos;
            }
            return true;
        }

        if ((label_len & 0xC0u) == 0xC0u) {
            if (pos + 1 >= len) {
                return false;
            }
            if (++jumps > DNS_MAX_PTR_JUMPS) {
                return false; /* Loop guard */
            }
            size_t target = ((size_t)(label_len & 0x3Fu) << 8) | (size_t)msg[pos + 1];
            if (target >= len || target >= pos) {
                return false; /* Only allow strictly backward pointers (loop safety) */
            }
            if (!jumped) {
                end_pos = pos + 2;
                jumped = true;
            }
            pos = target;
            continue;
        }

        if ((label_len & 0xC0u) != 0) {
            return false; /* Reserved label flags */
        }
        if (label_len > DOMAIN_LABEL_MAX) {
            return false;
        }
        if (pos + 1 + label_len > len) {
            return false;
        }
        if (out_pos > 0) {
            if (out_pos + 1 >= out_size) {
                return false;
            }
            out[out_pos++] = '.';
        }
        if (out_pos + label_len >= out_size || out_pos + label_len > DOMAIN_MAX_LEN) {
            return false;
        }
        memcpy(out + out_pos, msg + pos + 1, label_len);
        out_pos += label_len;
        pos += 1 + label_len;
    }

    return false;
}

bool dns_parse_query(const uint8_t *msg, size_t len, dns_query_t *out) {
    if (!msg || !out || len < DNS_HEADER_SIZE) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    uint16_t flags = dns_read_u16_be(msg + 2);
    if ((flags & 0x8000u) != 0) {
        return false; /* Not a query (QR=1) */
    }
    uint16_t qdcount = dns_read_u16_be(msg + 4);
    if (qdcount != 1u) {
        return false;
    }

    char raw_name[DOMAIN_MAX_LEN + 1];
    size_t after_name = 0;
    if (!decode_name(msg, len, DNS_HEADER_SIZE, raw_name, sizeof(raw_name), &after_name)) {
        return false;
    }
    if (after_name + 4u > len) {
        return false;
    }
    if (!domain_normalize(raw_name, out->qname, sizeof(out->qname))) {
        return false;
    }

    out->tx_id = dns_read_u16_be(msg + 0);
    out->qtype = dns_read_u16_be(msg + after_name);
    out->qclass = dns_read_u16_be(msg + after_name + 2u);
    out->question_end_offset = (uint16_t)(after_name + 4u);
    return true;
}

static bool name_equals_normalized(const char *qname, const char *target_raw) {
    if (!target_raw || *target_raw == '\0') {
        return false;
    }
    char norm[DOMAIN_MAX_LEN + 1];
    if (!domain_normalize(target_raw, norm, sizeof(norm))) {
        return false;
    }
    return strcmp(qname, norm) == 0;
}

static uint16_t match_block_len(const policy_view_t *policy, const char *norm_name) {
    if (!policy) return 0u;
    if (policy->block_dom_offsets) {
        return domain_index_longest_match(policy->block_dom_offsets, policy->block_domain_count,
                                          policy->block_domains, policy->block_domain_bytes, norm_name);
    }
    return domain_table_longest_match(policy->block_domains, policy->block_domain_bytes, norm_name);
}

static uint16_t match_allow_len(const policy_view_t *policy, const char *norm_name) {
    if (!policy) return 0u;
    if (policy->allow_dom_offsets) {
        return domain_index_longest_match(policy->allow_dom_offsets, policy->allow_domain_count,
                                          policy->allow_domains, policy->allow_domain_bytes, norm_name);
    }
    return domain_table_longest_match(policy->allow_domains, policy->allow_domain_bytes, norm_name);
}

static bool domain_violates_policy(const char *norm_name,
                                   firewall_mode_t mode,
                                   const policy_view_t *policy) {
    if (!policy) {
        return true; /* Fail-closed when policy missing */
    }
    if (mode == FIREWALL_MODE_ALLOWLIST) {
        return match_allow_len(policy, norm_name) == 0u;
    }
    uint16_t block_len = match_block_len(policy, norm_name);
    if (block_len == 0u) {
        return false;
    }
    uint16_t allow_len = match_allow_len(policy, norm_name);
    /* Longest-suffix allow exception overrides parent block; ties fail closed (block wins) */
    return allow_len <= block_len;
}

bool dns_is_training_blocked(const dns_policy_ctx_t *ctx, const char *norm_name) {
    if (!ctx || !norm_name || !ctx->online || !ctx->training_mode ||
        ctx->client_profile != CLIENT_PROFILE_TARGET ||
        ctx->mode != FIREWALL_MODE_BLOCKLIST) {
        return false;
    }
    if (!ctx->policy) {
        return false;
    }
    /* Already explicitly policy-blocked? Report as regular block, not training block. */
    if (domain_violates_policy(norm_name, ctx->mode, ctx->policy)) {
        return false;
    }
    /* Allowed explicitly via allowlist/exception? Let it pass. */
    if (match_allow_len(ctx->policy, norm_name) > 0u) {
        return false;
    }
    return true;
}

bool dns_is_parent_domain_blocked(const dns_policy_ctx_t *ctx, const char *norm_name) {
    if (!ctx || !norm_name || !ctx->policy || ctx->mode != FIREWALL_MODE_BLOCKLIST) {
        return false;
    }
    uint16_t block_len = match_block_len(ctx->policy, norm_name);
    if (block_len == 0u) {
        return false;
    }
    uint16_t allow_len = match_allow_len(ctx->policy, norm_name);
    if (allow_len > block_len) {
        return false;
    }
    return block_len < strlen(norm_name);
}

dns_action_t dns_decide_action(const dns_policy_ctx_t *ctx, const dns_query_t *q) {
    if (!ctx || !q || q->qclass != DNS_CLASS_IN) {
        return DNS_ACT_NXDOMAIN;
    }

    /* 1. Local authoritative names always win (recovery path) */
    if (name_equals_normalized(q->qname, ctx->admin_hostname)) {
        if (q->qtype == DNS_TYPE_A) {
            return DNS_ACT_LOCAL_A;
        }
        /* Never encode IPv4 into AAAA */
        return DNS_ACT_EMPTY_NOERROR;
    }

    /* 1b. Dynamic <target>.local alias resolves to pinned target's live IP */
    if (ctx->target_hostname && ctx->target_hostname[0] != '\0' &&
        name_equals_normalized(q->qname, ctx->target_hostname)) {
        if (ctx->target_ip == 0u) {
            return DNS_ACT_NXDOMAIN;
        }
        if (q->qtype == DNS_TYPE_A) {
            return DNS_ACT_TARGET_A;
        }
        return DNS_ACT_EMPTY_NOERROR;
    }

    /* 2. Reserved local namespaces never leak upstream (raw-IP PTR runs internally via dns_ptr_task) */
    if (domain_suffix_matches(q->qname, "local") ||
        domain_suffix_matches(q->qname, "localhost") ||
        domain_suffix_matches(q->qname, "arpa")) {
        return DNS_ACT_NXDOMAIN;
    }

    /* 3. Policy check ALWAYS takes precedence over portal/online forwarding */
    if (domain_violates_policy(q->qname, ctx->mode, ctx->policy)) {
        return DNS_ACT_NXDOMAIN;
    }

    /* 3b. Target Training Mode blocks unmatched domains for pinned target only */
    if (dns_is_training_blocked(ctx, q->qname)) {
        return DNS_ACT_NXDOMAIN;
    }

    /* 4. Offline behavior */
    if (!ctx->online) {
        if (ctx->client_profile == CLIENT_PROFILE_TARGET ||
            ctx->portal_mode == PORTAL_MODE_OFF) {
            return DNS_ACT_NXDOMAIN;
        }
        if (q->qtype == DNS_TYPE_A) {
            return DNS_ACT_PORTAL_A;
        }
        return DNS_ACT_EMPTY_NOERROR;
    }

    /* 5. Online eligible query */
    return DNS_ACT_FORWARD;
}

size_t dns_build_response(const uint8_t *req_msg,
                          size_t req_len,
                          const dns_query_t *q,
                          dns_action_t action,
                          uint32_t answer_ip,
                          uint32_t ttl_sec,
                          uint8_t *out,
                          size_t out_size) {
    if (!req_msg || !q || !out || q->question_end_offset > req_len) {
        return 0;
    }
    if (q->question_end_offset < DNS_HEADER_SIZE) {
        return 0;
    }

    bool has_a = (action == DNS_ACT_LOCAL_A || action == DNS_ACT_TARGET_A || action == DNS_ACT_PORTAL_A);
    size_t needed = (size_t)q->question_end_offset + (has_a ? 16u : 0u);
    if (needed > out_size) {
        return 0;
    }

    memcpy(out, req_msg, q->question_end_offset);
    dns_write_u16_be(out + 0, q->tx_id);

    /* QR=1, RD mirrored, RA=1, AD=0 (never claim DNSSEC validation), AA=1 for local/target */
    uint16_t req_flags = dns_read_u16_be(req_msg + 2);
    uint16_t rd = (uint16_t)(req_flags & 0x0100u);
    uint16_t aa = (action == DNS_ACT_LOCAL_A || action == DNS_ACT_TARGET_A) ? 0x0400u : 0u;
    uint16_t rcode = (action == DNS_ACT_NXDOMAIN)   ? DNS_RCODE_NXDOMAIN
                     : (action == DNS_ACT_SERVFAIL) ? DNS_RCODE_SERVFAIL
                                                    : DNS_RCODE_NOERROR;
    uint16_t resp_flags = (uint16_t)(0x8000u | aa | rd | 0x0080u | rcode);

    dns_write_u16_be(out + 2, resp_flags);
    dns_write_u16_be(out + 4, 1u);
    dns_write_u16_be(out + 6, has_a ? 1u : 0u);
    dns_write_u16_be(out + 8, 0u);
    dns_write_u16_be(out + 10, 0u);

    if (has_a) {
        uint8_t *ans = out + q->question_end_offset;
        dns_write_u16_be(ans + 0, 0xC00Cu); /* pointer to qname at offset 12 */
        dns_write_u16_be(ans + 2, DNS_TYPE_A);
        dns_write_u16_be(ans + 4, DNS_CLASS_IN);
        dns_write_u32_be(ans + 6, ttl_sec);
        dns_write_u16_be(ans + 10, 4u);
        dns_write_u32_be(ans + 12, answer_ip);
    }

    return needed;
}

bool dns_response_violates_policy(const uint8_t *msg,
                                  size_t len,
                                  firewall_mode_t mode,
                                  const policy_view_t *policy) {
    if (!msg || len < DNS_HEADER_SIZE) {
        return true;
    }
    if (!policy) {
        return true;
    }

    uint16_t qdcount = dns_read_u16_be(msg + 4);
    uint16_t ancount = dns_read_u16_be(msg + 6);
    size_t pos = DNS_HEADER_SIZE;
    char tmp[DOMAIN_MAX_LEN + 1];
    char norm[DOMAIN_MAX_LEN + 1];

    /* Skip question section */
    for (uint16_t i = 0; i < qdcount; i++) {
        size_t after = 0;
        if (!decode_name(msg, len, pos, tmp, sizeof(tmp), &after) || after + 4u > len) {
            return true; /* Malformed response: fail closed */
        }
        pos = after + 4u;
    }

    /* Inspect answer records */
    for (uint16_t i = 0; i < ancount; i++) {
        size_t after = 0;
        if (!decode_name(msg, len, pos, tmp, sizeof(tmp), &after) || after + 10u > len) {
            return true;
        }
        uint16_t rtype = dns_read_u16_be(msg + after);
        uint16_t rdlength = dns_read_u16_be(msg + after + 8u);
        size_t rdata_off = after + 10u;
        if (rdata_off + rdlength > len) {
            return true;
        }

        if (rtype == DNS_TYPE_CNAME) {
            if (!decode_name(msg, len, rdata_off, tmp, sizeof(tmp), NULL) ||
                !domain_normalize(tmp, norm, sizeof(norm))) {
                return true;
            }
            if (domain_violates_policy(norm, mode, policy)) {
                return true;
            }
        } else if (rtype == DNS_TYPE_SVCB || rtype == DNS_TYPE_HTTPS) {
            /* RFC 9460: 2-byte SvcPriority followed by TargetName ('.' means owner) */
            if (rdlength < 3u) {
                return true;
            }
            /* TargetName == single 0x00 root label means alias to query owner */
            if (msg[rdata_off + 2u] != 0u) {
                if (!decode_name(msg, len, rdata_off + 2u, tmp, sizeof(tmp), NULL) ||
                    !domain_normalize(tmp, norm, sizeof(norm))) {
                    return true;
                }
                if (domain_violates_policy(norm, mode, policy)) {
                    return true;
                }
            }
        }

        pos = rdata_off + rdlength;
    }

    return false;
}

bool dns_is_allow_exception(const char *norm_name, const policy_view_t *policy) {
    if (!norm_name || !policy) {
        return false;
    }
    uint16_t block_len = match_block_len(policy, norm_name);
    if (block_len == 0u) {
        return false;
    }
    uint16_t allow_len = match_allow_len(policy, norm_name);
    return allow_len > block_len;
}

static uint32_t read_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

size_t dns_extract_ipv4_answers(const uint8_t *msg,
                                size_t len,
                                uint32_t *out_ips,
                                size_t max_ips,
                                uint32_t *out_min_ttl) {
    if (out_min_ttl) {
        *out_min_ttl = 0u;
    }
    if (!msg || !out_ips || max_ips == 0u || len < DNS_HEADER_SIZE) {
        return 0u;
    }

    uint16_t qdcount = dns_read_u16_be(msg + 4);
    uint16_t ancount = dns_read_u16_be(msg + 6);
    size_t pos = DNS_HEADER_SIZE;
    char tmp[DOMAIN_MAX_LEN + 1];

    for (uint16_t i = 0; i < qdcount; i++) {
        size_t after = 0;
        if (!decode_name(msg, len, pos, tmp, sizeof(tmp), &after) || after + 4u > len) {
            return 0u;
        }
        pos = after + 4u;
    }

    size_t count = 0;
    uint32_t min_ttl = UINT32_MAX;
    for (uint16_t i = 0; i < ancount; i++) {
        size_t after = 0;
        if (!decode_name(msg, len, pos, tmp, sizeof(tmp), &after) || after + 10u > len) {
            break;
        }
        uint16_t rtype = dns_read_u16_be(msg + after);
        uint16_t rclass = dns_read_u16_be(msg + after + 2u);
        uint32_t ttl = read_u32_be(msg + after + 4u);
        uint16_t rdlength = dns_read_u16_be(msg + after + 8u);
        size_t rdata_off = after + 10u;
        if (rdata_off + rdlength > len) {
            break;
        }
        if (rtype == DNS_TYPE_A && rclass == DNS_CLASS_IN && rdlength == 4u) {
            if (count < max_ips) {
                out_ips[count++] = read_u32_be(msg + rdata_off);
                if (ttl < min_ttl) {
                    min_ttl = ttl;
                }
            } else {
                break;
            }
        }
        pos = rdata_off + rdlength;
    }

    if (out_min_ttl && count > 0u) {
        *out_min_ttl = min_ttl;
    }
    return count;
}

static size_t append_label_u8(uint8_t *out, size_t pos, size_t out_size, uint8_t v) {
    char digits[3];
    size_t n = 0;
    if (v >= 100u) {
        digits[n++] = (char)('0' + (v / 100u));
        digits[n++] = (char)('0' + ((v / 10u) % 10u));
        digits[n++] = (char)('0' + (v % 10u));
    } else if (v >= 10u) {
        digits[n++] = (char)('0' + (v / 10u));
        digits[n++] = (char)('0' + (v % 10u));
    } else {
        digits[n++] = (char)('0' + v);
    }
    if (pos + 1u + n > out_size) {
        return 0u;
    }
    out[pos++] = (uint8_t)n;
    memcpy(out + pos, digits, n);
    return pos + n;
}

size_t dns_build_ptr_query(uint32_t ip_host, uint16_t tx_id, uint8_t *out, size_t out_size) {
    if (!out || out_size < DNS_HEADER_SIZE + 32u) {
        return 0u;
    }
    memset(out, 0, DNS_HEADER_SIZE);
    dns_write_u16_be(out + 0, tx_id);
    dns_write_u16_be(out + 2, 0x0100u); /* RD=1 */
    dns_write_u16_be(out + 4, 1u);      /* QDCOUNT=1 */

    size_t pos = DNS_HEADER_SIZE;
    pos = append_label_u8(out, pos, out_size, (uint8_t)(ip_host & 0xFFu));
    if (pos == 0u) return 0u;
    pos = append_label_u8(out, pos, out_size, (uint8_t)((ip_host >> 8) & 0xFFu));
    if (pos == 0u) return 0u;
    pos = append_label_u8(out, pos, out_size, (uint8_t)((ip_host >> 16) & 0xFFu));
    if (pos == 0u) return 0u;
    pos = append_label_u8(out, pos, out_size, (uint8_t)((ip_host >> 24) & 0xFFu));
    if (pos == 0u) return 0u;

    static const uint8_t k_in_addr_arpa[] = {
        7, 'i', 'n', '-', 'a', 'd', 'd', 'r',
        4, 'a', 'r', 'p', 'a',
        0
    };
    if (pos + sizeof(k_in_addr_arpa) + 4u > out_size) {
        return 0u;
    }
    memcpy(out + pos, k_in_addr_arpa, sizeof(k_in_addr_arpa));
    pos += sizeof(k_in_addr_arpa);
    dns_write_u16_be(out + pos, DNS_TYPE_PTR);
    dns_write_u16_be(out + pos + 2u, DNS_CLASS_IN);
    return pos + 4u;
}

bool dns_extract_ptr_name(const uint8_t *msg,
                          size_t len,
                          char *out,
                          size_t out_size,
                          uint32_t *out_ttl) {
    if (out && out_size > 0u) {
        out[0] = '\0';
    }
    if (out_ttl) {
        *out_ttl = 0u;
    }
    if (!msg || !out || out_size == 0u || len < DNS_HEADER_SIZE) {
        return false;
    }
    uint16_t flags = dns_read_u16_be(msg + 2);
    if ((flags & 0x8000u) == 0u || (flags & 0x000Fu) != DNS_RCODE_NOERROR) {
        return false;
    }
    uint16_t qdcount = dns_read_u16_be(msg + 4);
    uint16_t ancount = dns_read_u16_be(msg + 6);
    size_t pos = DNS_HEADER_SIZE;
    char tmp[DOMAIN_MAX_LEN + 1];

    for (uint16_t i = 0; i < qdcount; i++) {
        size_t after = 0;
        if (!decode_name(msg, len, pos, tmp, sizeof(tmp), &after) || after + 4u > len) {
            return false;
        }
        pos = after + 4u;
    }

    for (uint16_t i = 0; i < ancount; i++) {
        size_t after = 0;
        if (!decode_name(msg, len, pos, tmp, sizeof(tmp), &after) || after + 10u > len) {
            return false;
        }
        uint16_t rtype = dns_read_u16_be(msg + after);
        uint16_t rclass = dns_read_u16_be(msg + after + 2u);
        uint32_t ttl = read_u32_be(msg + after + 4u);
        uint16_t rdlength = dns_read_u16_be(msg + after + 8u);
        size_t rdata_off = after + 10u;
        if (rdata_off + rdlength > len) {
            return false;
        }
        if (rtype == DNS_TYPE_PTR && rclass == DNS_CLASS_IN && rdlength > 0u) {
            size_t dummy = 0;
            if (decode_name(msg, len, rdata_off, tmp, sizeof(tmp), &dummy) &&
                domain_normalize(tmp, out, out_size)) {
                if (out_ttl) {
                    *out_ttl = ttl;
                }
                return true;
            }
        }
        pos = rdata_off + rdlength;
    }
    return false;
}
