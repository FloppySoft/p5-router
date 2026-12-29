#ifndef POLICY_DOMAIN_MATCHER_H
#define POLICY_DOMAIN_MATCHER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DOMAIN_MAX_LEN   253u
#define DOMAIN_LABEL_MAX 63u

bool domain_normalize(const char *raw, char *out, size_t out_size);

/* Reverses a normalized domain label-by-label (e.g. "a.b.com" <-> "com.b.a"). */
bool domain_reverse_labels(const char *norm, char *out, size_t out_size);

bool domain_suffix_matches(const char *norm_query, const char *norm_rule);

/* Linear-scan helpers for unindexed blobs (kept for unit/helper use). */
bool domain_table_matches(const uint8_t *blob, uint32_t blob_bytes, const char *norm_query);
uint16_t domain_table_longest_match(const uint8_t *blob, uint32_t blob_bytes, const char *norm_query);

/*
 * O(log N) binary-search longest-suffix match over a policy v2 sorted
 * label-reversed domain table and its uint32_t LE offset index.
 */
uint16_t domain_index_longest_match(const uint8_t *offsets,
                                    uint16_t count,
                                    const uint8_t *blob,
                                    uint32_t blob_bytes,
                                    const char *norm_query);

#endif /* POLICY_DOMAIN_MATCHER_H */
