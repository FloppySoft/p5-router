#include <stdbool.h>
#include <string.h>
#include <unity.h>

#include "ps_logo_3d.h"

void setUp(void) {}
void tearDown(void) {}

static uint32_t count_lit(const uint8_t fb[PS_LOGO_FB_SIZE]) {
    uint32_t n = 0;
    for (size_t i = 0; i < PS_LOGO_FB_SIZE; i++) {
        uint8_t b = fb[i];
        while (b) {
            n += (b & 1u);
            b >>= 1;
        }
    }
    return n;
}

static uint8_t get_px(const uint8_t fb[PS_LOGO_FB_SIZE], int x, int y) {
    return (uint8_t)((fb[(y >> 3) * PS_LOGO_WIDTH + x] >> (y & 7)) & 1u);
}

static void test_pl01_null_guard(void) {
    ps_logo_3d_render(0u, NULL);
    TEST_PASS();
}

static void test_pl02_deterministic_render(void) {
    uint8_t a[PS_LOGO_FB_SIZE], b[PS_LOGO_FB_SIZE];
    ps_logo_3d_render(42u, a);
    ps_logo_3d_render(42u, b);
    TEST_ASSERT_EQUAL_MEMORY(a, b, PS_LOGO_FB_SIZE);
}

static void test_pl03_full_display_pixel_budget(void) {
    uint8_t fb[PS_LOGO_FB_SIZE];
    const uint32_t total_px = PS_LOGO_WIDTH * PS_LOGO_HEIGHT; /* 2880 */
    for (uint16_t ang = 0; ang < 256u; ang += 32u) {
        ps_logo_3d_render((uint8_t)ang, fb);
        uint32_t lit = count_lit(fb);
        /* Must stay clearly visible even edge-on (>80 px) and not saturated (<70%) */
        TEST_ASSERT_GREATER_THAN_UINT32(80u, lit);
        TEST_ASSERT_LESS_THAN_UINT32((total_px * 7u) / 10u, lit);
    }
}

static void test_pl04_rotation_changes_frames(void) {
    uint8_t f0[PS_LOGO_FB_SIZE], f90[PS_LOGO_FB_SIZE], f180[PS_LOGO_FB_SIZE], f270[PS_LOGO_FB_SIZE];
    ps_logo_3d_render(0u, f0);
    ps_logo_3d_render(64u, f90);
    ps_logo_3d_render(128u, f180);
    ps_logo_3d_render(192u, f270);

    TEST_ASSERT_TRUE(memcmp(f0, f90, PS_LOGO_FB_SIZE) != 0);
    TEST_ASSERT_TRUE(memcmp(f90, f180, PS_LOGO_FB_SIZE) != 0);
    TEST_ASSERT_TRUE(memcmp(f180, f270, PS_LOGO_FB_SIZE) != 0);
}

static void test_pl05_solid_p_and_dithered_s_present(void) {
    uint8_t fb[PS_LOGO_FB_SIZE];
    ps_logo_3d_render(20u, fb);

    /* Solid P check: at least one 3x3 block completely lit (upper half) */
    bool found_solid = false;
    for (int y = 2; y < 22 && !found_solid; y++) {
        for (int x = 2; x < (int)PS_LOGO_WIDTH - 2 && !found_solid; x++) {
            uint32_t sum = 0;
            for (int dy = 0; dy < 3; dy++) {
                for (int dx = 0; dx < 3; dx++) {
                    sum += get_px(fb, x + dx, y + dy);
                }
            }
            if (sum == 9u) found_solid = true;
        }
    }
    TEST_ASSERT_TRUE(found_solid);

    /* Stippled S check: lower half contains alternating 0/1 checkerboard pixels */
    uint32_t checker_hits = 0;
    for (int y = 22; y < (int)PS_LOGO_HEIGHT - 1; y++) {
        for (int x = 1; x < (int)PS_LOGO_WIDTH - 1; x++) {
            uint8_t c = get_px(fb, x, y);
            uint8_t r = get_px(fb, x + 1, y);
            uint8_t d = get_px(fb, x, y + 1);
            if (c == 1u && r == 0u && d == 0u) checker_hits++;
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT32(10u, checker_hits);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_pl01_null_guard);
    RUN_TEST(test_pl02_deterministic_render);
    RUN_TEST(test_pl03_full_display_pixel_budget);
    RUN_TEST(test_pl04_rotation_changes_frames);
    RUN_TEST(test_pl05_solid_p_and_dithered_s_present);
    return UNITY_END();
}