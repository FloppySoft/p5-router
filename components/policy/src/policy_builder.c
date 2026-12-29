#include "policy_builder.h"
#include "domain_matcher.h"
#include "subnet_check.h"

#include <string.h>

void policy_section_init(policy_section_input_t *sec) {
    if (sec) {
        memset(sec, 0, sizeof(*sec));
    }
}

bool policy_parse_cidr(const char *str, uint32_t *out_net, uint32_t *out_mask) {
    if (!str || !out_net || !out_mask) {
        return false;
    }
    const char *slash = strchr(str, '/');
    if (!slash || slash == str || slash[1] == '\0') {
        return false;
    }
    size_t ip_len = (size_t)(slash - str);
    if (ip_len >= 16) {
        return false;
    }
    char ip_buf[16];
    memcpy(ip_buf, str, ip_len);
    ip_buf[ip_len] = '\0';

    uint32_t ip = 0;
    if (!ipv4_parse(ip_buf, &ip)) {
        return false;
    }

    const char *p = slash + 1;
    if (*p == '0' && p[1] != '\0') {
        return false;
    }
    uint32_t prefix = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
        prefix = prefix * 10u + (uint32_t)(*p - '0');
        digits++;
        if (digits > 2 || prefix > 32u) {
            return false;
        }
        p++;
    }
    if (digits == 0 || *p != '\0') {
        return false;
    }

    uint32_t mask = (prefix == 0u) ? 0u : (0xFFFFFFFFu << (32u - prefix));
    *out_net = ip & mask;
    *out_mask = mask;
    return true;
}

static const char *sec_domain_at(const policy_section_input_t *sec, uint16_t i) {
    return &sec->domain_pool[sec->domain_offsets[i]];
}

policy_build_error_t policy_section_add_ip_str(policy_section_input_t *sec, const char *ip_str) {
    if (!sec || !ip_str) {
        return POLICY_BUILD_ERR_NULL;
    }
    uint32_t ip = 0;
    if (!ipv4_parse(ip_str, &ip)) {
        return POLICY_BUILD_ERR_INVALID_IP;
    }
    for (uint16_t i = 0; i < sec->ip_count; i++) {
        if (sec->ips[i] == ip) {
            return POLICY_BUILD_OK;
        }
    }
    if (sec->ip_count >= POLICY_BUILD_MAX_IPS) {
        return POLICY_BUILD_ERR_CAPACITY;
    }
    sec->ips[sec->ip_count++] = ip;
    return POLICY_BUILD_OK;
}

policy_build_error_t policy_section_add_cidr_str(policy_section_input_t *sec, const char *cidr_str) {
    if (!sec || !cidr_str) {
        return POLICY_BUILD_ERR_NULL;
    }
    uint32_t net = 0;
    uint32_t mask = 0;
    if (!policy_parse_cidr(cidr_str, &net, &mask)) {
        return POLICY_BUILD_ERR_INVALID_CIDR;
    }
    for (uint16_t i = 0; i < sec->cidr_count; i++) {
        if (sec->cidrs[i].net == net && sec->cidrs[i].mask == mask) {
            return POLICY_BUILD_OK;
        }
    }
    if (sec->cidr_count >= POLICY_BUILD_MAX_CIDRS) {
        return POLICY_BUILD_ERR_CAPACITY;
    }
    sec->cidrs[sec->cidr_count].net = net;
    sec->cidrs[sec->cidr_count].mask = mask;
    sec->cidr_count++;
    return POLICY_BUILD_OK;
}

policy_build_error_t policy_section_add_domain_str(policy_section_input_t *sec, const char *domain_str) {
    if (!sec || !domain_str) {
        return POLICY_BUILD_ERR_NULL;
    }
    char norm[DOMAIN_MAX_LEN + 1];
    char rev[DOMAIN_MAX_LEN + 1];
    if (!domain_normalize(domain_str, norm, sizeof(norm)) ||
        !domain_reverse_labels(norm, rev, sizeof(rev))) {
        return POLICY_BUILD_ERR_INVALID_DOMAIN;
    }
    size_t len = strlen(rev);
    for (uint16_t i = 0; i < sec->domain_count; i++) {
        if (strcmp(sec_domain_at(sec, i), rev) == 0) {
            return POLICY_BUILD_OK;
        }
    }
    if (sec->domain_count >= POLICY_BUILD_MAX_DOMAINS) {
        return POLICY_BUILD_ERR_CAPACITY;
    }
    if ((size_t)sec->domain_pool_used + len + 1u > POLICY_BUILD_DOMAIN_POOL_SIZE) {
        return POLICY_BUILD_ERR_OVERFLOW;
    }
    sec->domain_offsets[sec->domain_count] = sec->domain_pool_used;
    memcpy(&sec->domain_pool[sec->domain_pool_used], rev, len + 1u);
    sec->domain_pool_used = (uint16_t)(sec->domain_pool_used + len + 1u);
    sec->domain_count++;
    return POLICY_BUILD_OK;
}

static void sort_u32_indices(const uint32_t *vals, uint16_t *idx, uint16_t count) {
    for (uint16_t i = 0; i < count; i++) {
        idx[i] = i;
    }
    for (uint16_t i = 1; i < count; i++) {
        uint16_t key = idx[i];
        uint32_t kv = vals[key];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && vals[idx[j]] > kv) {
            idx[j + 1] = idx[j];
            j--;
        }
        idx[j + 1] = key;
    }
}

static void sort_dom_indices(const policy_section_input_t *sec, uint16_t *idx, uint16_t count) {
    for (uint16_t i = 0; i < count; i++) {
        idx[i] = i;
    }
    for (uint16_t i = 1; i < count; i++) {
        uint16_t key = idx[i];
        const char *kd = sec_domain_at(sec, key);
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && strcmp(sec_domain_at(sec, idx[j]), kd) > 0) {
            idx[j + 1] = idx[j];
            j--;
        }
        idx[j + 1] = key;
    }
}

static uint32_t domain_blob_bytes(const policy_section_input_t *sec) {
    uint32_t total = 0;
    for (uint16_t i = 0; i < sec->domain_count; i++) {
        total += 1u + (uint32_t)strlen(sec_domain_at(sec, i));
    }
    return total;
}

policy_build_error_t policy_build_binary(uint32_t generation,
                                         const policy_section_input_t *block,
                                         const policy_section_input_t *allow,
                                         uint8_t *out_buf,
                                         size_t out_cap,
                                         size_t *out_len) {
    if (!block || !allow || !out_buf || !out_len) {
        return POLICY_BUILD_ERR_NULL;
    }

    uint32_t b_dom_bytes = domain_blob_bytes(block);
    uint32_t a_dom_bytes = domain_blob_bytes(allow);
    size_t payload_len =
        (size_t)block->ip_count * 4u +
        (size_t)block->cidr_count * 8u +
        (size_t)allow->ip_count * 4u +
        (size_t)allow->cidr_count * 8u +
        (size_t)block->domain_count * 4u +
        (size_t)b_dom_bytes +
        (size_t)allow->domain_count * 4u +
        (size_t)a_dom_bytes;

    size_t total_len = (size_t)POLICY_HEADER_SIZE + payload_len;
    if (total_len > POLICY_SLOT_SIZE || total_len > out_cap) {
        return POLICY_BUILD_ERR_OVERFLOW;
    }

    uint16_t idx[POLICY_BUILD_MAX_DOMAINS];
    size_t off = POLICY_HEADER_SIZE;

    sort_u32_indices(block->ips, idx, block->ip_count);
    for (uint16_t i = 0; i < block->ip_count; i++) {
        policy_write_u32_le(out_buf + off, block->ips[idx[i]]);
        off += 4;
    }
    for (uint16_t i = 0; i < block->cidr_count; i++) {
        policy_write_u32_le(out_buf + off, block->cidrs[i].net & block->cidrs[i].mask);
        policy_write_u32_le(out_buf + off + 4, block->cidrs[i].mask);
        off += 8;
    }
    sort_u32_indices(allow->ips, idx, allow->ip_count);
    for (uint16_t i = 0; i < allow->ip_count; i++) {
        policy_write_u32_le(out_buf + off, allow->ips[idx[i]]);
        off += 4;
    }
    for (uint16_t i = 0; i < allow->cidr_count; i++) {
        policy_write_u32_le(out_buf + off, allow->cidrs[i].net & allow->cidrs[i].mask);
        policy_write_u32_le(out_buf + off + 4, allow->cidrs[i].mask);
        off += 8;
    }

    /* Block domains: uint32 LE offset index + sorted label-reversed blob */
    sort_dom_indices(block, idx, block->domain_count);
    size_t b_idx_off = off;
    off += (size_t)block->domain_count * 4u;
    uint32_t rel = 0u;
    for (uint16_t i = 0; i < block->domain_count; i++) {
        const char *d = sec_domain_at(block, idx[i]);
        uint8_t l = (uint8_t)strlen(d);
        policy_write_u32_le(out_buf + b_idx_off + (size_t)i * 4u, rel);
        out_buf[off++] = l;
        memcpy(out_buf + off, d, l);
        off += l;
        rel += 1u + (uint32_t)l;
    }

    /* Allow domains: uint32 LE offset index + sorted label-reversed blob */
    sort_dom_indices(allow, idx, allow->domain_count);
    size_t a_idx_off = off;
    off += (size_t)allow->domain_count * 4u;
    rel = 0u;
    for (uint16_t i = 0; i < allow->domain_count; i++) {
        const char *d = sec_domain_at(allow, idx[i]);
        uint8_t l = (uint8_t)strlen(d);
        policy_write_u32_le(out_buf + a_idx_off + (size_t)i * 4u, rel);
        out_buf[off++] = l;
        memcpy(out_buf + off, d, l);
        off += l;
        rel += 1u + (uint32_t)l;
    }

    uint32_t crc = policy_crc32(out_buf + POLICY_HEADER_SIZE, payload_len);
    memset(out_buf, 0, POLICY_HEADER_SIZE);
    policy_write_u32_le(out_buf + 0, POLICY_MAGIC);
    policy_write_u16_le(out_buf + 4, POLICY_VERSION);
    policy_write_u16_le(out_buf + 6, 0u);
    policy_write_u32_le(out_buf + 8, generation);
    policy_write_u32_le(out_buf + 12, (uint32_t)payload_len);
    policy_write_u32_le(out_buf + 16, crc);
    policy_write_u16_le(out_buf + 20, block->ip_count);
    policy_write_u16_le(out_buf + 22, block->cidr_count);
    policy_write_u16_le(out_buf + 24, block->domain_count);
    policy_write_u16_le(out_buf + 26, allow->ip_count);
    policy_write_u16_le(out_buf + 28, allow->cidr_count);
    policy_write_u16_le(out_buf + 30, allow->domain_count);
    policy_write_u32_le(out_buf + 32, b_dom_bytes);
    policy_write_u32_le(out_buf + 36, a_dom_bytes);

    *out_len = total_len;
    return POLICY_BUILD_OK;
}
