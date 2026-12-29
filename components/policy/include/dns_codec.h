#ifndef POLICY_DNS_CODEC_H
#define POLICY_DNS_CODEC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config_schema.h"
#include "domain_matcher.h"
#include "policy_format.h"

#define DNS_HEADER_SIZE   12u
#define DNS_TYPE_A        1u
#define DNS_TYPE_CNAME    5u
#define DNS_TYPE_PTR      12u
#define DNS_TYPE_AAAA     28u
#define DNS_TYPE_SVCB     64u
#define DNS_TYPE_HTTPS    65u
#define DNS_CLASS_IN      1u

#define DNS_RCODE_NOERROR  0u
#define DNS_RCODE_SERVFAIL 2u
#define DNS_RCODE_NXDOMAIN 3u
#define DNS_SYNTH_TTL_SEC  2u

typedef struct {
    uint16_t tx_id;
    uint16_t qtype;
    uint16_t qclass;
    uint16_t question_end_offset;
    char qname[DOMAIN_MAX_LEN + 1]; /* normalized lowercase, no trailing dot */
} dns_query_t;

typedef enum {
    DNS_ACT_FORWARD = 0,
    DNS_ACT_LOCAL_A,
    DNS_ACT_TARGET_A,
    DNS_ACT_PORTAL_A,
    DNS_ACT_EMPTY_NOERROR,
    DNS_ACT_NXDOMAIN,
    DNS_ACT_SERVFAIL,
} dns_action_t;

typedef struct {
    bool online;
    bool training_mode;
    firewall_mode_t mode;
    portal_mode_t portal_mode;
    client_profile_t client_profile;
    const char *admin_hostname;
    const char *target_hostname;
    uint32_t target_ip; /* host byte order; 0 if no target pinned/known */
    const policy_view_t *policy;
} dns_policy_ctx_t;

bool dns_parse_query(const uint8_t *msg, size_t len, dns_query_t *out);
dns_action_t dns_decide_action(const dns_policy_ctx_t *ctx, const dns_query_t *q);
size_t dns_build_response(const uint8_t *req_msg,
                          size_t req_len,
                          const dns_query_t *q,
                          dns_action_t action,
                          uint32_t answer_ip,
                          uint32_t ttl_sec,
                          uint8_t *out,
                          size_t out_size);

/* Inspects CNAME/HTTPS/SVCB answers in a DNS response for blocked/disallowed targets. */
bool dns_response_violates_policy(const uint8_t *msg,
                                  size_t len,
                                  firewall_mode_t mode,
                                  const policy_view_t *policy);

/* Returns true when norm_name matches both a block rule and a strictly longer allow exception. */
bool dns_is_allow_exception(const char *norm_name, const policy_view_t *policy);

/* Returns true when norm_name would be blocked solely by target Training Mode (not already blocked). */
bool dns_is_training_blocked(const dns_policy_ctx_t *ctx, const char *norm_name);

/* Returns true when norm_name is blocked in Blocklist mode by a shorter parent domain (not exact rule). */
bool dns_is_parent_domain_blocked(const dns_policy_ctx_t *ctx, const char *norm_name);

/* Extracts IPv4 A records (host byte order) and minimum TTL from a DNS response. */
size_t dns_extract_ipv4_answers(const uint8_t *msg,
                                size_t len,
                                uint32_t *out_ips,
                                size_t max_ips,
                                uint32_t *out_min_ttl);

/* Builds a standard reverse-DNS PTR query for `<d>.<c>.<b>.<a>.in-addr.arpa`. */
size_t dns_build_ptr_query(uint32_t ip_host, uint16_t tx_id, uint8_t *out, size_t out_size);

/* Extracts and normalizes the first IN PTR hostname and TTL from a DNS response. */
bool dns_extract_ptr_name(const uint8_t *msg,
                          size_t len,
                          char *out,
                          size_t out_size,
                          uint32_t *out_ttl);

/* Shared big-endian wire helpers for DNS & mDNS codecs. */
static inline uint16_t dns_read_u16_be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline void dns_write_u16_be(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFu);
    p[1] = (uint8_t)(v & 0xFFu);
}

static inline void dns_write_u32_be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

#endif /* POLICY_DNS_CODEC_H */
