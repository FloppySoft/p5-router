#include <stdbool.h>
#include <string.h>
#include <unity.h>

#include "at_logo_3d.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t get_px(const uint8_t fb[AT_LOGO_FB_SIZE], int x, int y) {
    return (uint8_t)((fb[(y >> 3) * (int)AT_LOGO_WIDTH + x] >> (y & 7)) & 1u);
}

static uint32_t count_lit(const uint8_t fb[AT_LOGO_FB_SIZE]) {
    uint32_t n = 0;
    for (size_t i = 0; i < AT_LOGO_FB_SIZE; i++) {
        uint8_t b = fb[i];
        while (b) {
            n += (uint32_t)(b & 1u);
            b >>= 1;
        }
    }
    return n;
}

static void test_at01_null_guard(void) {
    at_logo_3d_render(0u, NULL);
    TEST_PASS();
}

static void test_at02_all_angles_non_empty_and_bounded(void) {
    uint8_t fb[AT_LOGO_FB_SIZE];
    const uint32_t total_px = AT_LOGO_WIDTH * AT_LOGO_HEIGHT; /* 2880 */
    for (int ang = 0; ang < 256; ang += 16) {
        at_logo_3d_render((uint8_t)ang, fb);
        uint32_t lit = count_lit(fb);
        TEST_ASSERT_GREATER_THAN_UINT32(120u, lit);
        TEST_ASSERT_LESS_THAN_UINT32((total_px * 3u) / 4u, lit);
    }
}

static void test_at03_rotation_changes_frame(void) {
    uint8_t f0[AT_LOGO_FB_SIZE], f90[AT_LOGO_FB_SIZE], f180[AT_LOGO_FB_SIZE], f270[AT_LOGO_FB_SIZE];
    at_logo_3d_render(0u, f0);
    at_logo_3d_render(64u, f90);
    at_logo_3d_render(128u, f180);
    at_logo_3d_render(192u, f270);

    TEST_ASSERT_TRUE(memcmp(f0, f90, AT_LOGO_FB_SIZE) != 0);
    TEST_ASSERT_TRUE(memcmp(f90, f180, AT_LOGO_FB_SIZE) != 0);
    TEST_ASSERT_TRUE(memcmp(f180, f270, AT_LOGO_FB_SIZE) != 0);
}

static void test_at04_solid_a_and_stippled_t(void) {
    uint8_t fb[AT_LOGO_FB_SIZE];
    at_logo_3d_render(224u, fb);

    /* Solid upright 'A' yields at least one 3x3 solid white block in upper half */
    bool found_solid = false;
    for (int y = 2; y < 22 && !found_solid; y++) {
        for (int x = 2; x < (int)AT_LOGO_WIDTH - 2 && !found_solid; x++) {
            bool all_on = true;
            for (int dy = 0; dy < 3 && all_on; dy++) {
                for (int dx = 0; dx < 3 && all_on; dx++) {
                    if (!get_px(fb, x + dx, y + dy)) all_on = false;
                }
            }
            if (all_on) found_solid = true;
        }
    }
    TEST_ASSERT_TRUE(found_solid);

    /* Flat ground 'T' produces checkerboard stippling (alternating lit/unlit neighbors) */
    uint32_t transitions = 0;
    for (int y = 22; y < (int)AT_LOGO_HEIGHT - 1; y++) {
        for (int x = 1; x < (int)AT_LOGO_WIDTH - 1; x++) {
            if (get_px(fb, x, y) != get_px(fb, x + 1, y)) {
                transitions++;
            }
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT32(15u, transitions);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_at01_null_guard);
    RUN_TEST(test_at02_all_angles_non_empty_and_bounded);
    RUN_TEST(test_at03_rotation_changes_frame);
    RUN_TEST(test_at04_solid_a_and_stippled_t);
    return UNITY_END();
}
