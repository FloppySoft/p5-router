#ifndef POLICY_FORMAT_H
#define POLICY_FORMAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "airtrap_profile.h"

#define POLICY_MAGIC        PROFILE_POLICY_MAGIC
#define POLICY_VERSION      2u
#define POLICY_HEADER_SIZE  40u
#define POLICY_SLOT_SIZE    524288u     /* 512 KiB A/B slot (1 MiB policy partition) */

typedef enum {
    POLICY_OK = 0,
    POLICY_ERR_NULL,
    POLICY_ERR_TOO_SMALL,
    POLICY_ERR_TOO_LARGE,
    POLICY_ERR_MAGIC,
    POLICY_ERR_VERSION,
    POLICY_ERR_LEN_MISMATCH,
    POLICY_ERR_CRC,
    POLICY_ERR_UNSORTED_IP,
    POLICY_ERR_BAD_MASK,
    POLICY_ERR_BAD_DOMAIN,
} policy_error_t;

typedef struct {
    uint32_t generation;
    uint32_t payload_len;
    uint32_t crc32;

    const uint8_t *block_ips;
    uint16_t block_ip_count;

    const uint8_t *block_cidrs;
    uint16_t block_cidr_count;

    const uint8_t *allow_ips;
    uint16_t allow_ip_count;

    const uint8_t *allow_cidrs;
    uint16_t allow_cidr_count;

    const uint8_t *block_dom_offsets; /* count * uint32_t LE offsets into block_domains */
    const uint8_t *block_domains;     /* sorted label-reversed [len][bytes] blob */
    uint32_t block_domain_bytes;
    uint16_t block_domain_count;

    const uint8_t *allow_dom_offsets; /* count * uint32_t LE offsets into allow_domains */
    const uint8_t *allow_domains;     /* sorted label-reversed [len][bytes] blob */
    uint32_t allow_domain_bytes;
    uint16_t allow_domain_count;
} policy_view_t;

typedef enum {
    POLICY_SLOT_NONE = 0,
    POLICY_SLOT_A = 1,
    POLICY_SLOT_B = 2,
} policy_slot_t;

uint32_t policy_crc32(const uint8_t *data, size_t len);
policy_error_t policy_parse_and_validate(const uint8_t *buf, size_t len, policy_view_t *out);
policy_slot_t policy_select_active_slot(const uint8_t *slot_a, size_t len_a,
                                        const uint8_t *slot_b, size_t len_b,
                                        policy_view_t *out_view);

uint16_t policy_read_u16_le(const uint8_t *p);
uint32_t policy_read_u32_le(const uint8_t *p);
void policy_write_u16_le(uint8_t *p, uint16_t v);
void policy_write_u32_le(uint8_t *p, uint32_t v);

#endif /* POLICY_FORMAT_H */
