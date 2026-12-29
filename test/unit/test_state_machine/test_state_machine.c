#include <unity.h>

#include "state_machine.h"

void setUp(void) {}
void tearDown(void) {}

static void drive_to_online(router_sm_t *sm) {
    router_sm_init(sm);
    router_sm_handle_event(sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(sm, ROUTER_EVT_STA_CONFIGURED);
    router_sm_handle_event(sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(sm, ROUTER_EVT_WEB_INTERNET_ON);
    router_sm_handle_event(sm, ROUTER_EVT_STA_CONNECTED);
}

static void test_sm01_fail_closed_boot(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    TEST_ASSERT_EQUAL(ROUTER_STATE_BOOT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_NONE, sm.fault);
    TEST_ASSERT_FALSE(router_sm_gate_open(&sm));
    TEST_ASSERT_FALSE(router_sm_gate_open(NULL));
}

static void test_sm02_illegal_shortcuts_from_boot(void) {
    router_sm_t sm;
    router_sm_init(&sm);

    router_sm_actions_t a1 = router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    TEST_ASSERT_FALSE(a1.gate_open);
    TEST_ASSERT_EQUAL(ROUTER_STATE_BOOT_LOCKED, sm.state);

    router_sm_actions_t a2 = router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    TEST_ASSERT_FALSE(a2.gate_open);
    TEST_ASSERT_EQUAL(ROUTER_STATE_BOOT_LOCKED, sm.state);

    router_sm_actions_t a3 = router_sm_handle_event(&sm, ROUTER_EVT_STA_CONNECTED);
    TEST_ASSERT_TRUE(a3.stop_sta);
    TEST_ASSERT_FALSE(a3.gate_open);
    TEST_ASSERT_FALSE(router_sm_gate_open(&sm));
}

static void test_sm03_happy_online_transition(void) {
    router_sm_t sm;
    router_sm_init(&sm);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_FALSE(a.gate_open);

    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    a = router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_FALSE(a.start_sta);

    a = router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    TEST_ASSERT_EQUAL(ROUTER_STATE_CONNECTING, sm.state);
    TEST_ASSERT_TRUE(a.start_sta);
    TEST_ASSERT_FALSE(a.gate_open);

    a = router_sm_handle_event(&sm, ROUTER_EVT_STA_CONNECTED);
    TEST_ASSERT_EQUAL(ROUTER_STATE_ONLINE_FILTERED, sm.state);
    TEST_ASSERT_TRUE(a.enable_napt);
    TEST_ASSERT_TRUE(a.flush_dns_cache);
    TEST_ASSERT_TRUE(a.gate_changed);
    TEST_ASSERT_TRUE(a.gate_open);
    TEST_ASSERT_TRUE(router_sm_gate_open(&sm));
}

static void test_sm04_physical_switch_overrides_web(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    TEST_ASSERT_TRUE(a.web_request_denied);
    TEST_ASSERT_FALSE(sm.web_internet_on);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_FALSE(router_sm_gate_open(&sm));
}

static void test_sm05_hard_off_physical_switch(void) {
    router_sm_t sm;
    drive_to_online(&sm);
    TEST_ASSERT_TRUE(router_sm_gate_open(&sm));

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_OFF);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_FALSE(a.gate_open);
    TEST_ASSERT_TRUE(a.gate_changed);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_TRUE(a.disable_napt);
    TEST_ASSERT_TRUE(a.flush_dns_cache);
}

static void test_sm06_hard_off_web(void) {
    router_sm_t sm;
    drive_to_online(&sm);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_OFF);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_TRUE(sm.switch_on);
    TEST_ASSERT_FALSE(sm.web_internet_on);
    TEST_ASSERT_FALSE(a.gate_open);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_TRUE(a.disable_napt);
    TEST_ASSERT_TRUE(a.flush_dns_cache);
}

static void test_sm07_policy_invalid_while_online(void) {
    router_sm_t sm;
    drive_to_online(&sm);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_POLICY_INVALID);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_POLICY_INVALID, sm.fault);
    TEST_ASSERT_FALSE(a.gate_open);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_TRUE(a.disable_napt);

    /* Recovery returns to OFFLINE_LOCAL, NOT directly back to ONLINE_FILTERED */
    a = router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_FALSE(a.gate_open);
    TEST_ASSERT_FALSE(a.enable_napt);
}

static void test_sm08_config_invalid_while_connecting(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    TEST_ASSERT_EQUAL(ROUTER_STATE_CONNECTING, sm.state);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_INVALID);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_CONFIG_INVALID, sm.fault);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_FALSE(a.gate_open);
}

static void test_sm09_subnet_overlap_guard(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_STA_SUBNET_OVERLAP);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_SUBNET_OVERLAP, sm.fault);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_FALSE(a.gate_open);

    a = router_sm_handle_event(&sm, ROUTER_EVT_STA_CONNECTED);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_FALSE(router_sm_gate_open(&sm));
}

static void test_sm10_upstream_disconnect_reconnect(void) {
    router_sm_t sm;
    drive_to_online(&sm);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_STA_DISCONNECTED);
    TEST_ASSERT_EQUAL(ROUTER_STATE_CONNECTING, sm.state);
    TEST_ASSERT_FALSE(a.gate_open);
    TEST_ASSERT_TRUE(a.disable_napt);
    TEST_ASSERT_TRUE(a.start_sta);
}

static void test_sm11_sta_cleared_while_online(void) {
    router_sm_t sm;
    drive_to_online(&sm);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_STA_CLEARED);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_TRUE(a.stop_sta);
    TEST_ASSERT_TRUE(a.disable_napt);
    TEST_ASSERT_FALSE(a.gate_open);
}

static void test_sm12_fault_recovery_semantics(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_FAILED);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);

    /* Transient STA failure clears on SWITCH_OFF */
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_OFF);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_NONE, sm.fault);

    /* Persistent POLICY_INVALID must NOT clear on SWITCH_OFF */
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_INVALID);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_OFF);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_POLICY_INVALID, sm.fault);
}

static void test_sm13_switch_on_recovers_sta_connect_fail(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_FAILED);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_STA_CONNECT_FAIL, sm.fault);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    TEST_ASSERT_EQUAL(ROUTER_STATE_CONNECTING, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_NONE, sm.fault);
    TEST_ASSERT_TRUE(a.start_sta);
    TEST_ASSERT_FALSE(a.gate_open);
}

static void test_sm14_sta_configured_when_already_armed(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    TEST_ASSERT_EQUAL(ROUTER_STATE_CONNECTING, sm.state);
    TEST_ASSERT_TRUE(a.start_sta);
    TEST_ASSERT_FALSE(a.gate_open);
}

static void test_sm15_idempotent_switch_off_and_online_policy_valid(void) {
    router_sm_t sm;
    drive_to_online(&sm);

    /* Policy refresh while online must NOT close gate or stop STA */
    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    TEST_ASSERT_EQUAL(ROUTER_STATE_ONLINE_FILTERED, sm.state);
    TEST_ASSERT_TRUE(a.gate_open);
    TEST_ASSERT_FALSE(a.gate_changed);
    TEST_ASSERT_FALSE(a.stop_sta);
    TEST_ASSERT_FALSE(a.disable_napt);

    /* First SWITCH_OFF drops gate; second is a clean no-op */
    a = router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_OFF);
    TEST_ASSERT_TRUE(a.gate_changed);
    TEST_ASSERT_FALSE(a.gate_open);
    a = router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_OFF);
    TEST_ASSERT_FALSE(a.gate_changed);
    TEST_ASSERT_FALSE(a.gate_open);
    TEST_ASSERT_FALSE(a.stop_sta);
}

static void test_sm16_sta_subnet_ok_recovers_overlap_fault(void) {
    router_sm_t sm;
    router_sm_init(&sm);
    router_sm_handle_event(&sm, ROUTER_EVT_CONFIG_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_POLICY_VALID);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_CONFIGURED);
    router_sm_handle_event(&sm, ROUTER_EVT_SWITCH_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_WEB_INTERNET_ON);
    router_sm_handle_event(&sm, ROUTER_EVT_STA_SUBNET_OVERLAP);
    TEST_ASSERT_EQUAL(ROUTER_STATE_FAULT_LOCKED, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_SUBNET_OVERLAP, sm.fault);

    router_sm_actions_t a = router_sm_handle_event(&sm, ROUTER_EVT_STA_SUBNET_OK);
    TEST_ASSERT_EQUAL(ROUTER_STATE_OFFLINE_LOCAL, sm.state);
    TEST_ASSERT_EQUAL(ROUTER_FAULT_NONE, sm.fault);
    TEST_ASSERT_FALSE(a.gate_open);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_sm01_fail_closed_boot);
    RUN_TEST(test_sm02_illegal_shortcuts_from_boot);
    RUN_TEST(test_sm03_happy_online_transition);
    RUN_TEST(test_sm04_physical_switch_overrides_web);
    RUN_TEST(test_sm05_hard_off_physical_switch);
    RUN_TEST(test_sm06_hard_off_web);
    RUN_TEST(test_sm07_policy_invalid_while_online);
    RUN_TEST(test_sm08_config_invalid_while_connecting);
    RUN_TEST(test_sm09_subnet_overlap_guard);
    RUN_TEST(test_sm10_upstream_disconnect_reconnect);
    RUN_TEST(test_sm11_sta_cleared_while_online);
    RUN_TEST(test_sm12_fault_recovery_semantics);
    RUN_TEST(test_sm13_switch_on_recovers_sta_connect_fail);
    RUN_TEST(test_sm14_sta_configured_when_already_armed);
    RUN_TEST(test_sm15_idempotent_switch_off_and_online_policy_valid);
    RUN_TEST(test_sm16_sta_subnet_ok_recovers_overlap_fault);
    return UNITY_END();
}
