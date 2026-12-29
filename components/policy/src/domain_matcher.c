#include "domain_matcher.h"

#include <ctype.h>
#include <string.h>

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

bool domain_normalize(const char *raw, char *out, size_t out_size) {
    if (!raw || !out || out_size == 0) {
        return false;
    }
    size_t len = strlen(raw);
    if (len == 0) {
        return false;
    }
    /* Strip single trailing root dot */
    if (raw[len - 1] == '.') {
        len--;
        if (len == 0) {
            return false;
        }
    }
    if (len > DOMAIN_MAX_LEN || len + 1 > out_size) {
        return false;
    }

    size_t label_len = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c == '.') {
            if (label_len == 0) {
                return false; /* leading or double dot */
            }
            out[i] = '.';
            label_len = 0;
        } else if (isalnum(c) || c == '-' || c == '_') {
            label_len++;
            if (label_len > DOMAIN_LABEL_MAX) {
                return false;
            }
            out[i] = (char)tolower(c);
        } else {
            return false;
        }
    }
    if (label_len == 0) {
        return false;
    }
    out[len] = '\0';
    return true;
}

bool domain_reverse_labels(const char *norm, char *out, size_t out_size) {
    if (!norm || !out || out_size == 0u) {
        return false;
    }
    size_t len = strlen(norm);
    if (len == 0u || len > DOMAIN_MAX_LEN || len + 1u > out_size) {
        return false;
    }

    size_t write_pos = 0u;
    size_t end = len;
    while (end > 0u) {
        size_t start = end;
        while (start > 0u && norm[start - 1u] != '.') {
            start--;
        }
        size_t lbl_len = end - start;
        if (lbl_len == 0u) {
            return false;
        }
        if (write_pos > 0u) {
            out[write_pos++] = '.';
        }
        memcpy(out + write_pos, norm + start, lbl_len);
        write_pos += lbl_len;
        if (start == 0u) {
            break;
        }
        end = start - 1u; /* skip '.' */
    }
    out[write_pos] = '\0';
    return true;
}

bool domain_suffix_matches(const char *norm_query, const char *norm_rule) {
    if (!norm_query || !norm_rule) {
        return false;
    }
    size_t qlen = strlen(norm_query);
    size_t rlen = strlen(norm_rule);
    if (qlen == 0 || rlen == 0 || rlen > qlen) {
        return false;
    }
    if (qlen == rlen) {
        return strcmp(norm_query, norm_rule) == 0;
    }
    /* Must match on a strict label boundary (preceding char is '.') */
    size_t offset = qlen - rlen;
    if (norm_query[offset - 1] != '.') {
        return false;
    }
    return strcmp(norm_query + offset, norm_rule) == 0;
}

uint16_t domain_table_longest_match(const uint8_t *blob, uint32_t blob_bytes, const char *norm_query) {
    if (!blob || blob_bytes == 0 || !norm_query) {
        return 0u;
    }
    uint32_t off = 0;
    uint16_t best_len = 0;
    char rule[DOMAIN_MAX_LEN + 1];

    while (off < blob_bytes) {
        uint8_t rlen = blob[off++];
        if (rlen == 0 || off + rlen > blob_bytes || rlen > DOMAIN_MAX_LEN) {
            return best_len; /* Stop safely on corrupted blob */
        }
        memcpy(rule, blob + off, rlen);
        rule[rlen] = '\0';
        if (rlen > best_len && domain_suffix_matches(norm_query, rule)) {
            best_len = rlen;
        }
        off += rlen;
    }
    return best_len;
}

bool domain_table_matches(const uint8_t *blob, uint32_t blob_bytes, const char *norm_query) {
    return domain_table_longest_match(blob, blob_bytes, norm_query) > 0u;
}

static int cmp_entry_to_key(const uint8_t *entry_bytes, uint8_t entry_len, const char *key, size_t key_len) {
    size_t min_len = (entry_len < key_len) ? (size_t)entry_len : key_len;
    int c = memcmp(entry_bytes, key, min_len);
    if (c != 0) {
        return c;
    }
    if ((size_t)entry_len < key_len) return -1;
    if ((size_t)entry_len > key_len) return 1;
    return 0;
}

static bool bsearch_exact_reversed(const uint8_t *offsets,
                                   uint16_t count,
                                   const uint8_t *blob,
                                   uint32_t blob_bytes,
                                   const char *rev_key,
                                   size_t rev_len) {
    int32_t lo = 0;
    int32_t hi = (int32_t)count - 1;
    while (lo <= hi) {
        int32_t mid = lo + ((hi - lo) / 2);
        uint32_t off = read_u32_le(offsets + (size_t)mid * 4u);
        if (off >= blob_bytes) {
            return false;
        }
        uint8_t elen = blob[off];
        if (elen == 0u || off + 1u + elen > blob_bytes) {
            return false;
        }
        int cmp = cmp_entry_to_key(blob + off + 1u, elen, rev_key, rev_len);
        if (cmp == 0) {
            return true;
        }
        if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return false;
}

uint16_t domain_index_longest_match(const uint8_t *offsets,
                                    uint16_t count,
                                    const uint8_t *blob,
                                    uint32_t blob_bytes,
                                    const char *norm_query) {
    if (!offsets || count == 0u || !blob || blob_bytes == 0u || !norm_query) {
        return 0u;
    }
    char rev[DOMAIN_MAX_LEN + 1];
    if (!domain_reverse_labels(norm_query, rev, sizeof(rev))) {
        return 0u;
    }
    /* Test label-boundary prefixes from longest (full domain) to shortest (TLD) */
    size_t len = strlen(rev);
    while (len > 0u) {
        if (bsearch_exact_reversed(offsets, count, blob, blob_bytes, rev, len)) {
            return (uint16_t)len;
        }
        while (len > 0u && rev[len - 1u] != '.') {
            len--;
        }
        if (len > 0u) {
            len--; /* drop '.' */
        }
    }
    return 0u;
}
