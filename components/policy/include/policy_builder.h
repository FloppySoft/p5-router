#ifndef POLICY_BUILDER_H
#define POLICY_BUILDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "policy_format.h"

#define POLICY_BUILD_MAX_IPS          256u
#define POLICY_BUILD_MAX_CIDRS        128u
#define POLICY_BUILD_MAX_DOMAINS      1024u
#define POLICY_BUILD_DOMAIN_POOL_SIZE 16384u

typedef struct {
    uint32_t net;
    uint32_t mask;
} policy_cidr_t;

typedef struct {
    uint32_t ips[POLICY_BUILD_MAX_IPS];
    uint16_t ip_count;
    policy_cidr_t cidrs[POLICY_BUILD_MAX_CIDRS];
    uint16_t cidr_count;
    char domain_pool[POLICY_BUILD_DOMAIN_POOL_SIZE];
    uint16_t domain_offsets[POLICY_BUILD_MAX_DOMAINS];
    uint16_t domain_pool_used;
    uint16_t domain_count;
} policy_section_input_t;

typedef enum {
    POLICY_BUILD_OK = 0,
    POLICY_BUILD_ERR_NULL,
    POLICY_BUILD_ERR_CAPACITY,
    POLICY_BUILD_ERR_INVALID_IP,
    POLICY_BUILD_ERR_INVALID_CIDR,
    POLICY_BUILD_ERR_INVALID_DOMAIN,
    POLICY_BUILD_ERR_OVERFLOW,
} policy_build_error_t;

void policy_section_init(policy_section_input_t *sec);
policy_build_error_t policy_section_add_ip_str(policy_section_input_t *sec, const char *ip_str);
policy_build_error_t policy_section_add_cidr_str(policy_section_input_t *sec, const char *cidr_str);
policy_build_error_t policy_section_add_domain_str(policy_section_input_t *sec, const char *domain_str);

policy_build_error_t policy_build_binary(uint32_t generation,
                                         const policy_section_input_t *block,
                                         const policy_section_input_t *allow,
                                         uint8_t *out_buf,
                                         size_t out_cap,
                                         size_t *out_len);

/* Parses "1.2.3.0/24" into host-order masked network & mask. */
bool policy_parse_cidr(const char *str, uint32_t *out_net, uint32_t *out_mask);

#endif /* POLICY_BUILDER_H */
