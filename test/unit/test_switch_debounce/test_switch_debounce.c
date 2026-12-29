#include <limits.h>
#include <unity.h>

#include "switch_debounce.h"

void setUp(void) {}
void tearDown(void) {}

static void test_sw01_fail_closed_default(void) {
    switch_debouncer_t sw;
    switch_debouncer_init(&sw, 50, true);
    TEST_ASSERT_FALSE(switch_debouncer_is_on(&sw));
    TEST_ASSERT_FALSE(switch_debouncer_is_on(NULL));
    TEST_ASSERT_FALSE(switch_debouncer_update(NULL, 1, 100));
}

static void test_sw02_bounce_rejection_and_exact_threshold(void) {
    switch_debouncer_t sw;
    switch_debouncer_init(&sw, 50, true);

    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 1, 0));
    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 0, 30)); /* bounce resets timer */
    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 1, 35)); /* new edge at t=35 */
    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 1, 84)); /* 49 ms elapsed */
    TEST_ASSERT_FALSE(switch_debouncer_is_on(&sw));

    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 1, 85));  /* exact 50 ms */
    TEST_ASSERT_TRUE(switch_debouncer_is_on(&sw));

    /* Further stable HIGH does not emit redundant change events */
    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 1, 200));
}

static void test_sw03_fault_level_fails_closed(void) {
    switch_debouncer_t sw;
    switch_debouncer_init(&sw, 50, true);
    switch_debouncer_update(&sw, 1, 0);
    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 1, 50));
    TEST_ASSERT_TRUE(switch_debouncer_is_on(&sw));

    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, -1, 100));
    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, -1, 150));
    TEST_ASSERT_FALSE(switch_debouncer_is_on(&sw));
}

static void test_sw04_active_low_inversion(void) {
    switch_debouncer_t sw;
    switch_debouncer_init(&sw, 50, false);

    switch_debouncer_update(&sw, 0, 0);
    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 0, 50));
    TEST_ASSERT_TRUE(switch_debouncer_is_on(&sw));

    switch_debouncer_update(&sw, 1, 100);
    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 1, 150));
    TEST_ASSERT_FALSE(switch_debouncer_is_on(&sw));
}

static void test_sw05_uint32_wraparound(void) {
    switch_debouncer_t sw;
    switch_debouncer_init(&sw, 50, true);

    uint32_t start = UINT32_MAX - 20u; /* wraps after +21 */
    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 1, start));
    TEST_ASSERT_FALSE(switch_debouncer_update(&sw, 1, 28u)); /* 49 ms elapsed */
    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 1, 29u));  /* 50 ms elapsed */
    TEST_ASSERT_TRUE(switch_debouncer_is_on(&sw));
}

static void test_sw06_zero_debounce(void) {
    switch_debouncer_t sw;
    switch_debouncer_init(&sw, 0, true);

    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 1, 10));
    TEST_ASSERT_TRUE(switch_debouncer_is_on(&sw));
    TEST_ASSERT_TRUE(switch_debouncer_update(&sw, 0, 11));
    TEST_ASSERT_FALSE(switch_debouncer_is_on(&sw));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_sw01_fail_closed_default);
    RUN_TEST(test_sw02_bounce_rejection_and_exact_threshold);
    RUN_TEST(test_sw03_fault_level_fails_closed);
    RUN_TEST(test_sw04_active_low_inversion);
    RUN_TEST(test_sw05_uint32_wraparound);
    RUN_TEST(test_sw06_zero_debounce);
    return UNITY_END();
}
