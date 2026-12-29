#include <unity.h>

#include "http_routes.h"

void setUp(void) {}
void tearDown(void) {}

static http_route_req_t base_req(void) {
    http_route_req_t r = {
        .method = HTTP_METHOD_GET,
        .path = "/",
        .host_hdr = "192.168.77.1",
        .origin_hdr = NULL,
        .ap_ip_str = "192.168.77.1",
        .admin_hostname = "airtrap.local",
        .client_profile = CLIENT_PROFILE_PHONE,
        .portal_mode = PORTAL_MODE_AUTO_POPUP,
        .is_authenticated = false,
        .csrf_ok = false,
        .physical_switch_on = false,
        .requested_internet_on = false,
    };
    return r;
}

static void test_hr01_captive_probes_by_profile(void) {
    http_route_req_t r = base_req();
    r.path = "/generate_204";
    r.host_hdr = "connectivitycheck.gstatic.com";

    r.client_profile = CLIENT_PROFILE_PHONE;
    r.portal_mode = PORTAL_MODE_AUTO_POPUP;
    TEST_ASSERT_EQUAL(ROUTE_PORTAL_REDIRECT_302, http_routes_dispatch(&r));

    r.portal_mode = PORTAL_MODE_EXP_204;
    TEST_ASSERT_EQUAL(ROUTE_PORTAL_204, http_routes_dispatch(&r));

    r.portal_mode = PORTAL_MODE_OFF;
    TEST_ASSERT_EQUAL(ROUTE_NOT_FOUND, http_routes_dispatch(&r));

    /* Target MUST NEVER receive spoofed portal/204 responses */
    r.client_profile = CLIENT_PROFILE_TARGET;
    r.portal_mode = PORTAL_MODE_AUTO_POPUP;
    TEST_ASSERT_EQUAL(ROUTE_NOT_FOUND, http_routes_dispatch(&r));
    r.portal_mode = PORTAL_MODE_EXP_204;
    TEST_ASSERT_EQUAL(ROUTE_NOT_FOUND, http_routes_dispatch(&r));
}

static void test_hr02_foreign_host_handling(void) {
    http_route_req_t r = base_req();
    r.host_hdr = "example.com";
    r.path = "/news";

    TEST_ASSERT_EQUAL(ROUTE_PORTAL_REDIRECT_302, http_routes_dispatch(&r));

    r.portal_mode = PORTAL_MODE_OFF;
    TEST_ASSERT_EQUAL(ROUTE_DENY_HOST, http_routes_dispatch(&r));

    r.portal_mode = PORTAL_MODE_AUTO_POPUP;
    r.client_profile = CLIENT_PROFILE_TARGET;
    TEST_ASSERT_EQUAL(ROUTE_DENY_HOST, http_routes_dispatch(&r));

    r.client_profile = CLIENT_PROFILE_PHONE;
    r.path = "/api/status";
    TEST_ASSERT_EQUAL(ROUTE_DENY_HOST, http_routes_dispatch(&r));
}

static void test_hr03_gateway_public_routes(void) {
    http_route_req_t r = base_req();
    TEST_ASSERT_EQUAL(ROUTE_SERVE_UI, http_routes_dispatch(&r));

    r.path = "/api/status";
    TEST_ASSERT_EQUAL(ROUTE_PUBLIC_STATUS, http_routes_dispatch(&r));

    r.path = "/api/links";
    TEST_ASSERT_EQUAL(ROUTE_PUBLIC_LINKS, http_routes_dispatch(&r));
}

static void test_hr04_auth_and_csrf(void) {
    http_route_req_t r = base_req();
    r.path = "/api/policy";
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_POST;
    r.path = "/api/mode";
    r.is_authenticated = true;
    r.csrf_ok = false;
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));

    r.csrf_ok = true;
    r.origin_hdr = "http://evil.com";
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));

    r.origin_hdr = "http://192.168.77.1";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_MODE, http_routes_dispatch(&r));

    /* Login rejects foreign Origin */
    r.is_authenticated = false;
    r.path = "/api/auth/login";
    r.origin_hdr = "http://evil.com";
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));

    /* Password change requires auth + CSRF */
    r.path = "/api/auth/password";
    r.origin_hdr = "http://192.168.77.1";
    r.is_authenticated = false;
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));
    r.is_authenticated = true;
    r.csrf_ok = false;
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));
    r.csrf_ok = true;
    TEST_ASSERT_EQUAL(ROUTE_AUTH_PASSWORD, http_routes_dispatch(&r));
}

static void test_hr05_physical_switch_lockout(void) {
    http_route_req_t r = base_req();
    r.method = HTTP_METHOD_POST;
    r.path = "/api/internet";
    r.is_authenticated = true;
    r.csrf_ok = true;

    r.physical_switch_on = false;
    r.allow_web_without_switch = false;
    r.requested_internet_on = true;
    TEST_ASSERT_EQUAL(ROUTE_DENY_SWITCH_LOCKED, http_routes_dispatch(&r));

    r.allow_web_without_switch = true;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_INTERNET, http_routes_dispatch(&r));
    r.allow_web_without_switch = false;

    r.requested_internet_on = false;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_INTERNET, http_routes_dispatch(&r));

    r.physical_switch_on = true;
    r.requested_internet_on = true;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_INTERNET, http_routes_dispatch(&r));

    r.path = "/api/options";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_OPTIONS, http_routes_dispatch(&r));
}

static void test_hr06_unknown_paths_and_methods(void) {
    http_route_req_t r = base_req();
    r.is_authenticated = true;
    r.csrf_ok = true;

    r.method = HTTP_METHOD_OTHER;
    r.path = "/api/internet";
    TEST_ASSERT_EQUAL(ROUTE_NOT_FOUND, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_POST;
    r.path = "/api/shell";
    TEST_ASSERT_EQUAL(ROUTE_NOT_FOUND, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_GET;
    r.path = "/foo";
    TEST_ASSERT_EQUAL(ROUTE_NOT_FOUND, http_routes_dispatch(&r));
}

static void test_hr07_remaining_admin_routes_and_wrong_login_method(void) {
    http_route_req_t r = base_req();
    r.is_authenticated = true;
    r.csrf_ok = true;

    r.method = HTTP_METHOD_PUT;
    r.path = "/api/links";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_LINKS, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_GET;
    r.path = "/api/clients";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_CLIENTS, http_routes_dispatch(&r));
    r.method = HTTP_METHOD_PUT;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_CLIENTS, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_POST;
    r.path = "/api/upstream/scan";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_SCAN, http_routes_dispatch(&r));

    r.path = "/api/portal";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_PORTAL, http_routes_dispatch(&r));

    /* GET /api/auth/login must never dispatch to login handler */
    r.is_authenticated = false;
    r.csrf_ok = false;
    r.method = HTTP_METHOD_GET;
    r.path = "/api/auth/login";
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));
}

static void test_hr08_probe_and_log_routes(void) {
    http_route_req_t r = base_req();

    r.is_authenticated = false;
    r.method = HTTP_METHOD_GET;
    r.path = "/api/log";
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_POST;
    r.path = "/api/links/probe";
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));

    r.is_authenticated = true;
    r.csrf_ok = false;
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));
    r.path = "/api/log/clear";
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));

    r.csrf_ok = true;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_LOG_CLEAR, http_routes_dispatch(&r));
    r.path = "/api/links/probe";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_LINKS_PROBE, http_routes_dispatch(&r));
    r.method = HTTP_METHOD_GET;
    r.path = "/api/log";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_LOG, http_routes_dispatch(&r));
}

static void test_hr09_session_and_training_routes(void) {
    http_route_req_t r = base_req();

    /* HR-S1: public session check allowed with valid Host */
    r.method = HTTP_METHOD_GET;
    r.path = "/api/auth/session";
    r.is_authenticated = false;
    TEST_ASSERT_EQUAL(ROUTE_AUTH_SESSION, http_routes_dispatch(&r));

    /* HR-S2: foreign Host denied */
    r.host_hdr = "evil.example";
    TEST_ASSERT_EQUAL(ROUTE_DENY_HOST, http_routes_dispatch(&r));
    r.host_hdr = "192.168.77.1";

    /* HR-S3: wrong method never hits session endpoint */
    r.method = HTTP_METHOD_POST;
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));

    /* HR-T1: training route requires auth + CSRF */
    r.path = "/api/training";
    TEST_ASSERT_EQUAL(ROUTE_DENY_UNAUTHORIZED, http_routes_dispatch(&r));
    r.is_authenticated = true;
    r.csrf_ok = false;
    TEST_ASSERT_EQUAL(ROUTE_DENY_CSRF, http_routes_dispatch(&r));
    r.csrf_ok = true;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_TRAINING, http_routes_dispatch(&r));
}

static void test_hr10_logout_upstream_and_policy_routes(void) {
    http_route_req_t r = base_req();
    r.is_authenticated = true;
    r.csrf_ok = true;

    r.method = HTTP_METHOD_POST;
    r.path = "/api/auth/logout";
    TEST_ASSERT_EQUAL(ROUTE_AUTH_LOGOUT, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_GET;
    r.path = "/api/upstream";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_UPSTREAM, http_routes_dispatch(&r));
    r.method = HTTP_METHOD_PUT;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_UPSTREAM, http_routes_dispatch(&r));

    r.method = HTTP_METHOD_GET;
    r.path = "/api/policy";
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_POLICY, http_routes_dispatch(&r));
    r.method = HTTP_METHOD_PUT;
    TEST_ASSERT_EQUAL(ROUTE_ADMIN_POLICY, http_routes_dispatch(&r));

    /* Login without Origin header is allowed (backward compat for CLI/test clients) */
    r.is_authenticated = false;
    r.csrf_ok = false;
    r.origin_hdr = NULL;
    r.method = HTTP_METHOD_POST;
    r.path = "/api/auth/login";
    TEST_ASSERT_EQUAL(ROUTE_AUTH_LOGIN, http_routes_dispatch(&r));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_hr01_captive_probes_by_profile);
    RUN_TEST(test_hr02_foreign_host_handling);
    RUN_TEST(test_hr03_gateway_public_routes);
    RUN_TEST(test_hr04_auth_and_csrf);
    RUN_TEST(test_hr05_physical_switch_lockout);
    RUN_TEST(test_hr06_unknown_paths_and_methods);
    RUN_TEST(test_hr07_remaining_admin_routes_and_wrong_login_method);
    RUN_TEST(test_hr08_probe_and_log_routes);
    RUN_TEST(test_hr09_session_and_training_routes);
    RUN_TEST(test_hr10_logout_upstream_and_policy_routes);
    return UNITY_END();
}
