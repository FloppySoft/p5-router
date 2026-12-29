#include "policy_format.h"
#include "domain_matcher.h"
#include "subnet_check.h"

#include <string.h>

uint16_t policy_read_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t policy_read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

void policy_write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

void policy_write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

uint32_t policy_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    if (!data && len > 0) {
        return 0u;
    }
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static bool validate_sorted_ips(const uint8_t *buf, uint16_t count) {
    uint32_t prev = 0;
    for (uint16_t i = 0; i < count; i++) {
        uint32_t ip = policy_read_u32_le(buf + (size_t)i * 4u);
        if (i > 0 && ip <= prev) {
            return false;
        }
        prev = ip;
    }
    return true;
}

static bool validate_cidrs(const uint8_t *buf, uint16_t count) {
    for (uint16_t i = 0; i < count; i++) {
        uint32_t net = policy_read_u32_le(buf + (size_t)i * 8u);
        uint32_t mask = policy_read_u32_le(buf + (size_t)i * 8u + 4u);
        if (!ipv4_is_valid_netmask(mask)) {
            return false;
        }
        if ((net & mask) != net) {
            return false;
        }
    }
    return true;
}

static bool validate_sorted_domain_table(const uint8_t *offsets,
                                         uint16_t expected_count,
                                         const uint8_t *buf,
                                         uint32_t bytes) {
    if (expected_count == 0u) {
        return bytes == 0u;
    }
    if (!offsets || !buf || bytes == 0u) {
        return false;
    }

    uint32_t expected_off = 0u;
    char prev[DOMAIN_MAX_LEN + 1];
    char raw[DOMAIN_MAX_LEN + 1];
    char norm[DOMAIN_MAX_LEN + 1];
    prev[0] = '\0';

    for (uint16_t i = 0; i < expected_count; i++) {
        uint32_t off = policy_read_u32_le(offsets + (size_t)i * 4u);
        if (off != expected_off || off >= bytes) {
            return false;
        }
        uint8_t dlen = buf[off];
        if (dlen == 0u || dlen > DOMAIN_MAX_LEN || off + 1u + dlen > bytes) {
            return false;
        }
        memcpy(raw, buf + off + 1u, dlen);
        raw[dlen] = '\0';
        if (!domain_normalize(raw, norm, sizeof(norm)) || strcmp(raw, norm) != 0) {
            return false;
        }
        /* Entries MUST be strictly sorted ascending for O(log N) binary search */
        if (i > 0u && strcmp(prev, raw) >= 0) {
            return false;
        }
        memcpy(prev, raw, (size_t)dlen + 1u);
        expected_off += 1u + (uint32_t)dlen;
    }
    return expected_off == bytes;
}

policy_error_t policy_parse_and_validate(const uint8_t *buf, size_t len, policy_view_t *out) {
    if (!buf || !out) {
        return POLICY_ERR_NULL;
    }
    memset(out, 0, sizeof(*out));

    if (len < POLICY_HEADER_SIZE) {
        return POLICY_ERR_TOO_SMALL;
    }
    if (len > POLICY_SLOT_SIZE) {
        return POLICY_ERR_TOO_LARGE;
    }

    uint32_t magic = policy_read_u32_le(buf + 0);
    if (magic != POLICY_MAGIC) {
        return POLICY_ERR_MAGIC;
    }
    uint16_t version = policy_read_u16_le(buf + 4);
    if (version != POLICY_VERSION) {
        return POLICY_ERR_VERSION;
    }
    uint32_t generation = policy_read_u32_le(buf + 8);
    uint32_t payload_len = policy_read_u32_le(buf + 12);
    uint32_t stored_crc = policy_read_u32_le(buf + 16);

    uint16_t block_ip_count = policy_read_u16_le(buf + 20);
    uint16_t block_cidr_count = policy_read_u16_le(buf + 22);
    uint16_t block_domain_count = policy_read_u16_le(buf + 24);
    uint16_t allow_ip_count = policy_read_u16_le(buf + 26);
    uint16_t allow_cidr_count = policy_read_u16_le(buf + 28);
    uint16_t allow_domain_count = policy_read_u16_le(buf + 30);
    uint32_t block_domain_bytes = policy_read_u32_le(buf + 32);
    uint32_t allow_domain_bytes = policy_read_u32_le(buf + 36);

    if (payload_len != len - POLICY_HEADER_SIZE) {
        return POLICY_ERR_LEN_MISMATCH;
    }

    size_t expected_payload =
        (size_t)block_ip_count * 4u +
        (size_t)block_cidr_count * 8u +
        (size_t)allow_ip_count * 4u +
        (size_t)allow_cidr_count * 8u +
        (size_t)block_domain_count * 4u +
        (size_t)block_domain_bytes +
        (size_t)allow_domain_count * 4u +
        (size_t)allow_domain_bytes;

    if (expected_payload != (size_t)payload_len) {
        return POLICY_ERR_LEN_MISMATCH;
    }

    const uint8_t *payload = buf + POLICY_HEADER_SIZE;
    if (policy_crc32(payload, payload_len) != stored_crc) {
        return POLICY_ERR_CRC;
    }

    size_t off = 0;
    const uint8_t *block_ips = payload + off;
    off += (size_t)block_ip_count * 4u;
    const uint8_t *block_cidrs = payload + off;
    off += (size_t)block_cidr_count * 8u;
    const uint8_t *allow_ips = payload + off;
    off += (size_t)allow_ip_count * 4u;
    const uint8_t *allow_cidrs = payload + off;
    off += (size_t)allow_cidr_count * 8u;
    const uint8_t *block_dom_offsets = payload + off;
    off += (size_t)block_domain_count * 4u;
    const uint8_t *block_domains = payload + off;
    off += (size_t)block_domain_bytes;
    const uint8_t *allow_dom_offsets = payload + off;
    off += (size_t)allow_domain_count * 4u;
    const uint8_t *allow_domains = payload + off;

    if (!validate_sorted_ips(block_ips, block_ip_count) ||
        !validate_sorted_ips(allow_ips, allow_ip_count)) {
        return POLICY_ERR_UNSORTED_IP;
    }
    if (!validate_cidrs(block_cidrs, block_cidr_count) ||
        !validate_cidrs(allow_cidrs, allow_cidr_count)) {
        return POLICY_ERR_BAD_MASK;
    }
    if (!validate_sorted_domain_table(block_dom_offsets, block_domain_count, block_domains, block_domain_bytes) ||
        !validate_sorted_domain_table(allow_dom_offsets, allow_domain_count, allow_domains, allow_domain_bytes)) {
        return POLICY_ERR_BAD_DOMAIN;
    }

    out->generation = generation;
    out->payload_len = payload_len;
    out->crc32 = stored_crc;
    out->block_ips = block_ips;
    out->block_ip_count = block_ip_count;
    out->block_cidrs = block_cidrs;
    out->block_cidr_count = block_cidr_count;
    out->allow_ips = allow_ips;
    out->allow_ip_count = allow_ip_count;
    out->allow_cidrs = allow_cidrs;
    out->allow_cidr_count = allow_cidr_count;
    out->block_dom_offsets = block_dom_offsets;
    out->block_domains = block_domains;
    out->block_domain_bytes = block_domain_bytes;
    out->block_domain_count = block_domain_count;
    out->allow_dom_offsets = allow_dom_offsets;
    out->allow_domains = allow_domains;
    out->allow_domain_bytes = allow_domain_bytes;
    out->allow_domain_count = allow_domain_count;
    return POLICY_OK;
}

policy_slot_t policy_select_active_slot(const uint8_t *slot_a, size_t len_a,
                                        const uint8_t *slot_b, size_t len_b,
                                        policy_view_t *out_view) {
    policy_view_t va, vb;
    bool ok_a = (slot_a != NULL) && (policy_parse_and_validate(slot_a, len_a, &va) == POLICY_OK);
    bool ok_b = (slot_b != NULL) && (policy_parse_and_validate(slot_b, len_b, &vb) == POLICY_OK);

    if (!ok_a && !ok_b) {
        if (out_view) memset(out_view, 0, sizeof(*out_view));
        return POLICY_SLOT_NONE;
    }
    if (ok_a && !ok_b) {
        if (out_view) *out_view = va;
        return POLICY_SLOT_A;
    }
    if (!ok_a && ok_b) {
        if (out_view) *out_view = vb;
        return POLICY_SLOT_B;
    }

    uint32_t diff = vb.generation - va.generation;
    if (diff != 0u && diff < 0x80000000u) {
        if (out_view) *out_view = vb;
        return POLICY_SLOT_B;
    }
    if (out_view) *out_view = va;
    return POLICY_SLOT_A;
}
