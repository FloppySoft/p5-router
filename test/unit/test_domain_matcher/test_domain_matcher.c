#include <string.h>
#include <unity.h>

#include "domain_matcher.h"

void setUp(void) {}
void tearDown(void) {}

static void test_dm01_normalize_valid(void) {
    char out[DOMAIN_MAX_LEN + 1];
    TEST_ASSERT_TRUE(domain_normalize("Update.PlayStation.NET.", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("update.playstation.net", out);

    TEST_ASSERT_TRUE(domain_normalize("localhost", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("localhost", out);
}

static void test_dm02_normalize_invalid(void) {
    char out[DOMAIN_MAX_LEN + 1];
    TEST_ASSERT_FALSE(domain_normalize("", out, sizeof(out)));
    TEST_ASSERT_FALSE(domain_normalize(".", out, sizeof(out)));
    TEST_ASSERT_FALSE(domain_normalize("..a", out, sizeof(out)));
    TEST_ASSERT_FALSE(domain_normalize(".a.com", out, sizeof(out)));
    TEST_ASSERT_FALSE(domain_normalize("a..b.com", out, sizeof(out)));
    TEST_ASSERT_FALSE(domain_normalize("bad host.com", out, sizeof(out)));
    TEST_ASSERT_FALSE(domain_normalize("bad/path.com", out, sizeof(out)));

    /* 64-char label exceeds max 63 */
    char long_label[70];
    memset(long_label, 'a', 64);
    strcpy(long_label + 64, ".com");
    TEST_ASSERT_FALSE(domain_normalize(long_label, out, sizeof(out)));

    /* 63-char label allowed */
    long_label[63] = '.';
    strcpy(long_label + 64, "com");
    TEST_ASSERT_TRUE(domain_normalize(long_label, out, sizeof(out)));

    /* Total length > 253 rejected */
    char too_long[260];
    size_t pos = 0;
    for (int i = 0; i < 4; i++) {
        memset(too_long + pos, 'a', 60);
        pos += 60;
        too_long[pos++] = '.';
    }
    strcpy(too_long + pos, "abcdefghijklm"); /* total 257 */
    TEST_ASSERT_FALSE(domain_normalize(too_long, out, sizeof(out)));
}

static void test_dm03_label_boundary_suffix(void) {
    TEST_ASSERT_TRUE(domain_suffix_matches("playstation.net", "playstation.net"));
    TEST_ASSERT_TRUE(domain_suffix_matches("dl.playstation.net", "playstation.net"));
    TEST_ASSERT_TRUE(domain_suffix_matches("a.b.c.playstation.net", "playstation.net"));

    TEST_ASSERT_FALSE(domain_suffix_matches("notplaystation.net", "playstation.net"));
    TEST_ASSERT_FALSE(domain_suffix_matches("playstation.net.evil.com", "playstation.net"));
    TEST_ASSERT_FALSE(domain_suffix_matches("net", "playstation.net"));
}

static void test_dm04_blob_scan_safety(void) {
    const uint8_t blob[] = {
        8, 's', 'o', 'n', 'y', '.', 'c', 'o', 'm',
    };
    TEST_ASSERT_TRUE(domain_table_matches(blob, sizeof(blob), "a.sony.com"));
    TEST_ASSERT_FALSE(domain_table_matches(blob, sizeof(blob), "notsony.com"));

    /* Truncated length byte fails safely */
    const uint8_t bad_blob[] = { 10, 's', 'o', 'n', 'y' };
    TEST_ASSERT_FALSE(domain_table_matches(bad_blob, sizeof(bad_blob), "sony.com"));

    /* Longest-match picks most specific matching suffix */
    const uint8_t multi_blob[] = {
        15, 'p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
        22, 'u','p','d','a','t','e','.','p','l','a','y','s','t','a','t','i','o','n','.','n','e','t',
    };
    TEST_ASSERT_EQUAL_UINT16(15u, domain_table_longest_match(multi_blob, sizeof(multi_blob), "dl.playstation.net"));
    TEST_ASSERT_EQUAL_UINT16(22u, domain_table_longest_match(multi_blob, sizeof(multi_blob), "dus01.ps5.update.playstation.net"));
    TEST_ASSERT_EQUAL_UINT16(0u, domain_table_longest_match(multi_blob, sizeof(multi_blob), "notplaystation.net"));
}

static void test_dm05_reverse_labels_and_binary_search(void) {
    char rev[DOMAIN_MAX_LEN + 1];
    TEST_ASSERT_TRUE(domain_reverse_labels("update.playstation.net", rev, sizeof(rev)));
    TEST_ASSERT_EQUAL_STRING("net.playstation.update", rev);
    TEST_ASSERT_TRUE(domain_reverse_labels("localhost", rev, sizeof(rev)));
    TEST_ASSERT_EQUAL_STRING("localhost", rev);
    TEST_ASSERT_FALSE(domain_reverse_labels("", rev, sizeof(rev)));

    /* Strictly sorted reversed-label blob + uint32 LE offset index */
    static const char *const k_sorted[] = {
        "com.example",
        "com.google.ads",
        "net.playstation",
        "net.playstation.update",
    };
    uint8_t offsets[4 * 4];
    uint8_t blob[128];
    uint32_t rel = 0;
    for (int i = 0; i < 4; i++) {
        uint8_t l = (uint8_t)strlen(k_sorted[i]);
        offsets[i * 4 + 0] = (uint8_t)(rel & 0xFFu);
        offsets[i * 4 + 1] = (uint8_t)((rel >> 8) & 0xFFu);
        offsets[i * 4 + 2] = (uint8_t)((rel >> 16) & 0xFFu);
        offsets[i * 4 + 3] = (uint8_t)((rel >> 24) & 0xFFu);
        blob[rel++] = l;
        memcpy(blob + rel, k_sorted[i], l);
        rel += l;
    }

    TEST_ASSERT_EQUAL_UINT16(15u, domain_index_longest_match(offsets, 4u, blob, rel, "dl.playstation.net"));
    TEST_ASSERT_EQUAL_UINT16(22u, domain_index_longest_match(offsets, 4u, blob, rel, "dus01.ps5.update.playstation.net"));
    TEST_ASSERT_EQUAL_UINT16(14u, domain_index_longest_match(offsets, 4u, blob, rel, "ads.google.com"));
    TEST_ASSERT_EQUAL_UINT16(0u, domain_index_longest_match(offsets, 4u, blob, rel, "google.com"));
    TEST_ASSERT_EQUAL_UINT16(0u, domain_index_longest_match(offsets, 4u, blob, rel, "notplaystation.net"));
    TEST_ASSERT_EQUAL_UINT16(0u, domain_index_longest_match(offsets, 4u, blob, rel, "playstation.net.evil.com"));
}

static void test_dm06_binary_search_corrupt_offsets_fail_closed(void) {
    uint8_t blob[16] = { 3, 'c', 'o', 'm' };
    /* Offset pointing past blob_bytes */
    uint8_t bad_off[4] = { 99, 0, 0, 0 };
    TEST_ASSERT_EQUAL_UINT16(0u, domain_index_longest_match(bad_off, 1u, blob, 4u, "com"));
    /* Entry length extending past blob_bytes */
    uint8_t bad_len[4] = { 20, 'c', 'o', 'm' };
    uint8_t zero_off[4] = { 0, 0, 0, 0 };
    TEST_ASSERT_EQUAL_UINT16(0u, domain_index_longest_match(zero_off, 1u, bad_len, 4u, "com"));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_dm01_normalize_valid);
    RUN_TEST(test_dm02_normalize_invalid);
    RUN_TEST(test_dm03_label_boundary_suffix);
    RUN_TEST(test_dm04_blob_scan_safety);
    RUN_TEST(test_dm05_reverse_labels_and_binary_search);
    RUN_TEST(test_dm06_binary_search_corrupt_offsets_fail_closed);
    return UNITY_END();
}
