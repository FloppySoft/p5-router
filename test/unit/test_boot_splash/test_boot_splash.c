#include <string.h>
#include <unity.h>

#include "boot_splash.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t get_px(const uint8_t fb[BOOT_SPLASH_FB_SIZE], uint32_t x, uint32_t y) {
    return (uint8_t)((fb[(y / 8u) * BOOT_SPLASH_WIDTH + x] >> (y % 8u)) & 0x01u);
}

static uint32_t count_region(const uint8_t fb[BOOT_SPLASH_FB_SIZE],
                             uint32_t x0, uint32_t x1,
                             uint32_t y0, uint32_t y1) {
    uint32_t n = 0;
    for (uint32_t y = y0; y <= y1; y++) {
        for (uint32_t x = x0; x <= x1; x++) {
            n += get_px(fb, x, y);
        }
    }
    return n;
}

static void test_bs01_timing_boundaries(void) {
    TEST_ASSERT_EQUAL_UINT32(2000u, BOOT_SPLASH_PHASE1_MS);
#if PROFILE_BOOT_SPLASH_REVEAL
    TEST_ASSERT_EQUAL_UINT32(1000u, BOOT_SPLASH_REVEAL_MS);
    TEST_ASSERT_EQUAL_UINT32(3000u, BOOT_SPLASH_TOTAL_MS);
#else
    TEST_ASSERT_EQUAL_UINT32(0u, BOOT_SPLASH_REVEAL_MS);
    TEST_ASSERT_EQUAL_UINT32(2000u, BOOT_SPLASH_TOTAL_MS);
#endif

    /* Slide-in phase (0..499 ms) */
    TEST_ASSERT_TRUE(boot_splash_active(0u));
    TEST_ASSERT_FALSE(boot_splash_in_reveal(0u));
    TEST_ASSERT_EQUAL_UINT8(0u, boot_splash_visible_cols(0u));
    TEST_ASSERT_EQUAL_UINT8(20u, boot_splash_visible_cols(250u));
    TEST_ASSERT_EQUAL_UINT8(BOOT_SPLASH_SPRITE_W, boot_splash_visible_cols(500u));

    /* Word reveal phase */
    TEST_ASSERT_EQUAL_UINT8(0u, boot_splash_word_count(999u));
    TEST_ASSERT_EQUAL_UINT8(1u, boot_splash_word_count(1000u));
    TEST_ASSERT_EQUAL_UINT8(2u, boot_splash_word_count(1250u));
    TEST_ASSERT_EQUAL_UINT8(3u, boot_splash_word_count(1500u));
    TEST_ASSERT_FALSE(boot_splash_in_reveal(1999u));

#if PROFILE_BOOT_SPLASH_REVEAL
    /* Phase 2: 1000 ms "airtrap" reveal */
    TEST_ASSERT_TRUE(boot_splash_in_reveal(2000u));
    TEST_ASSERT_TRUE(boot_splash_in_reveal(2500u));
    TEST_ASSERT_TRUE(boot_splash_in_reveal(2999u));
    TEST_ASSERT_TRUE(boot_splash_active(2999u));

    TEST_ASSERT_FALSE(boot_splash_in_reveal(3000u));
    TEST_ASSERT_FALSE(boot_splash_active(3000u));
    TEST_ASSERT_FALSE(boot_splash_active(5000u));
#else
    TEST_ASSERT_FALSE(boot_splash_in_reveal(2000u));
    TEST_ASSERT_FALSE(boot_splash_active(2000u));
#endif
}

static void test_bs02_null_and_finished_guards(void) {
    uint8_t fb[BOOT_SPLASH_FB_SIZE];
    TEST_ASSERT_FALSE(boot_splash_render(0u, NULL));
    TEST_ASSERT_FALSE(boot_splash_render(BOOT_SPLASH_TOTAL_MS, fb));
    TEST_ASSERT_FALSE(boot_splash_render(BOOT_SPLASH_TOTAL_MS + 100u, fb));
}

static void test_bs03_slide_mouth_sequence_and_right_words(void) {
    uint8_t f_start[BOOT_SPLASH_FB_SIZE];
    uint8_t f_mid[BOOT_SPLASH_FB_SIZE];
    uint8_t f0[BOOT_SPLASH_FB_SIZE];
    uint8_t f1[BOOT_SPLASH_FB_SIZE];
    uint8_t f2[BOOT_SPLASH_FB_SIZE];
    uint8_t f3[BOOT_SPLASH_FB_SIZE];

    TEST_ASSERT_TRUE(boot_splash_render(0u, f_start));
    TEST_ASSERT_TRUE(boot_splash_render(250u, f_mid));
    TEST_ASSERT_TRUE(boot_splash_render(500u, f0));
    TEST_ASSERT_TRUE(boot_splash_render(1000u, f1));
    TEST_ASSERT_TRUE(boot_splash_render(1250u, f2));
    TEST_ASSERT_TRUE(boot_splash_render(1500u, f3));

    TEST_ASSERT_EQUAL_UINT32(0u, count_region(f_start, 0u, 71u, 0u, 39u));
    TEST_ASSERT_TRUE(count_region(f_mid, 0u, 19u, 0u, 39u) > 50u);
    TEST_ASSERT_EQUAL_UINT32(0u, count_region(f_mid, 20u, 71u, 0u, 39u));
    TEST_ASSERT_TRUE(count_region(f0, 0u, 39u, 0u, 39u) > 400u);
    TEST_ASSERT_EQUAL_UINT32(0u, count_region(f0, 40u, 71u, 0u, 39u));

    const uint32_t p2 = 2u * BOOT_SPLASH_WIDTH;
    TEST_ASSERT_NOT_EQUAL(0, memcmp(&f0[p2], &f1[p2], 40u));
    TEST_ASSERT_EQUAL_MEMORY(&f0[p2], &f2[p2], 40u);
    TEST_ASSERT_EQUAL_MEMORY(&f1[p2], &f3[p2], 40u);
}

static void test_bs04_airtrap_reveal_sweeps_left_to_right_with_black_text(void) {
    uint8_t f_start[BOOT_SPLASH_FB_SIZE];
    uint8_t f_left[BOOT_SPLASH_FB_SIZE];
    uint8_t f_mid[BOOT_SPLASH_FB_SIZE];
    uint8_t f_right[BOOT_SPLASH_FB_SIZE];
    uint8_t f_end[BOOT_SPLASH_FB_SIZE];

#if !PROFILE_BOOT_SPLASH_REVEAL
    TEST_ASSERT_FALSE(boot_splash_render(BOOT_SPLASH_PHASE1_MS, f_start));
    return;
#endif
    TEST_ASSERT_TRUE(boot_splash_render(BOOT_SPLASH_PHASE1_MS, f_start));
    TEST_ASSERT_TRUE(boot_splash_render(BOOT_SPLASH_PHASE1_MS + 250u, f_left));
    TEST_ASSERT_TRUE(boot_splash_render(BOOT_SPLASH_PHASE1_MS + 500u, f_mid));
    TEST_ASSERT_TRUE(boot_splash_render(BOOT_SPLASH_PHASE1_MS + 750u, f_right));
    TEST_ASSERT_TRUE(boot_splash_render(BOOT_SPLASH_PHASE1_MS + 999u, f_end));

    /* Starts and ends dark (spotlight off-screen) */
    TEST_ASSERT_EQUAL_UINT32(0u, count_region(f_start, 0u, 71u, 0u, 39u));
    TEST_ASSERT_EQUAL_UINT32(0u, count_region(f_end, 0u, 71u, 0u, 39u));

    /* Left-to-right spotlight progression */
    uint32_t left_early = count_region(f_left, 0u, 23u, 0u, 39u);
    uint32_t right_early = count_region(f_left, 48u, 71u, 0u, 39u);
    TEST_ASSERT_GREATER_THAN_UINT32(right_early, left_early);

    uint32_t left_late = count_region(f_right, 0u, 23u, 0u, 39u);
    uint32_t right_late = count_region(f_right, 48u, 71u, 0u, 39u);
    TEST_ASSERT_GREATER_THAN_UINT32(left_late, right_late);

    /* Center band has both lit diffuse pixels AND carved unlit black letter pixels */
    uint32_t mid_lit = count_region(f_mid, 20u, 52u, 8u, 31u);
    uint32_t mid_total = 33u * 24u;
    TEST_ASSERT_GREATER_THAN_UINT32(100u, mid_lit);
    TEST_ASSERT_LESS_THAN_UINT32(mid_total - 80u, mid_lit);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_bs01_timing_boundaries);
    RUN_TEST(test_bs02_null_and_finished_guards);
    RUN_TEST(test_bs03_slide_mouth_sequence_and_right_words);
    RUN_TEST(test_bs04_airtrap_reveal_sweeps_left_to_right_with_black_text);
    return UNITY_END();
}
