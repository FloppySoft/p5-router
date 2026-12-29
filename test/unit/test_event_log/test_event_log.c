#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "event_log.h"

void setUp(void) {}
void tearDown(void) {}

static void test_el01_empty_and_null_guards(void) {
    event_log_t log;
    event_log_init(&log);
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_total_drops(&log));
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_get_drop(&log, 0u));

    event_dns_entry_t out[4];
    uint32_t seen = 99u;
    TEST_ASSERT_EQUAL_UINT16(0u, event_log_snapshot_dns(&log, out, 4u, &seen));
    TEST_ASSERT_EQUAL_UINT32(0u, seen);

    /* NULL / zero-cap guards */
    event_log_init(NULL);
    event_log_inc_drop(NULL, 1u);
    event_log_push_dns(NULL, 1u, EVENT_DNS_BLOCKED, "a.com");
    event_log_push_dns(&log, 1u, EVENT_DNS_BLOCKED, NULL);
    event_log_push_dns(&log, 1u, EVENT_DNS_BLOCKED, "");
    TEST_ASSERT_EQUAL_UINT16(0u, event_log_snapshot_dns(&log, out, 0u, &seen));
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_total_drops(NULL));
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_get_drop(NULL, 0u));
}

static void test_el02_drop_reasons_and_oob(void) {
    event_log_t log;
    event_log_init(&log);
    event_log_inc_drop(&log, 3u);
    event_log_inc_drop(&log, 3u);
    event_log_inc_drop(&log, EVENT_DROP_DNS_POLICY);
    event_log_inc_drop(&log, 999u); /* out-of-range reason */

    TEST_ASSERT_EQUAL_UINT32(4u, event_log_total_drops(&log));
    TEST_ASSERT_EQUAL_UINT32(2u, event_log_get_drop(&log, 3u));
    TEST_ASSERT_EQUAL_UINT32(1u, event_log_get_drop(&log, EVENT_DROP_DNS_POLICY));
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_get_drop(&log, 999u));
}

static void test_el03_ring_wraparound_newest_first(void) {
    event_log_t log;
    event_log_init(&log);
    const uint32_t total = EVENT_LOG_CAP + 3u;
    for (uint32_t i = 0; i < total; i++) {
        char dom[32];
        snprintf(dom, sizeof(dom), "h%lu.test", (unsigned long)i);
        event_log_push_dns(&log, i, (i % 2u == 0u) ? EVENT_DNS_BLOCKED : EVENT_DNS_ALLOWED, dom);
    }

    event_dns_entry_t out[EVENT_LOG_CAP];
    uint32_t seen = 0;
    uint16_t n = event_log_snapshot_dns(&log, out, EVENT_LOG_CAP, &seen);
    TEST_ASSERT_EQUAL_UINT16(EVENT_LOG_CAP, n);
    TEST_ASSERT_EQUAL_UINT32(total, seen);

    /* Newest first: h<total-1>.test down to h3.test */
    char exp_newest[32];
    snprintf(exp_newest, sizeof(exp_newest), "h%lu.test", (unsigned long)(total - 1u));
    TEST_ASSERT_EQUAL_STRING(exp_newest, out[0].domain);
    TEST_ASSERT_EQUAL_UINT32(total - 1u, out[0].uptime_s);
    TEST_ASSERT_EQUAL_STRING("h3.test", out[EVENT_LOG_CAP - 1u].domain);
    TEST_ASSERT_EQUAL_UINT32(3u, out[EVENT_LOG_CAP - 1u].uptime_s);
}

static void test_el04_domain_truncation_boundary(void) {
    event_log_t log;
    event_log_init(&log);

    char exact[EVENT_LOG_DOMAIN_MAX + 1u];
    memset(exact, 'a', EVENT_LOG_DOMAIN_MAX);
    exact[EVENT_LOG_DOMAIN_MAX] = '\0';
    event_log_push_dns(&log, 1u, EVENT_DNS_EXCEPTION, exact);

    char over[EVENT_LOG_DOMAIN_MAX + 16u];
    memset(over, 'b', sizeof(over) - 1u);
    over[sizeof(over) - 1u] = '\0';
    event_log_push_dns(&log, 2u, EVENT_DNS_BLOCKED, over);

    event_dns_entry_t out[2];
    uint16_t n = event_log_snapshot_dns(&log, out, 2u, NULL);
    TEST_ASSERT_EQUAL_UINT16(2u, n);
    TEST_ASSERT_EQUAL_UINT(EVENT_LOG_DOMAIN_MAX, strlen(out[0].domain));
    TEST_ASSERT_EQUAL_UINT(EVENT_LOG_DOMAIN_MAX, strlen(out[1].domain));
    TEST_ASSERT_EQUAL_STRING(exact, out[1].domain);
}

static void test_el05_clear_resets_everything(void) {
    event_log_t log;
    event_log_init(&log);
    event_log_inc_drop(&log, 3u);
    event_log_push_dns(&log, 5u, EVENT_DNS_BLOCKED, "sony.com");

    event_log_clear(&log);
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_total_drops(&log));
    TEST_ASSERT_EQUAL_UINT32(0u, event_log_get_drop(&log, 3u));
    event_dns_entry_t out[2];
    uint32_t seen = 123u;
    TEST_ASSERT_EQUAL_UINT16(0u, event_log_snapshot_dns(&log, out, 2u, &seen));
    TEST_ASSERT_EQUAL_UINT32(0u, seen);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_el01_empty_and_null_guards);
    RUN_TEST(test_el02_drop_reasons_and_oob);
    RUN_TEST(test_el03_ring_wraparound_newest_first);
    RUN_TEST(test_el04_domain_truncation_boundary);
    RUN_TEST(test_el05_clear_resets_everything);
    return UNITY_END();
}