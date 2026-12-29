#ifndef CORE_HTTP_SECURITY_H
#define CORE_HTTP_SECURITY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool http_sec_constant_time_eq(const uint8_t *a, const uint8_t *b, size_t len);
bool http_sec_host_allowed(const char *host_hdr, const char *ap_ip_str, const char *admin_hostname);
bool http_sec_origin_allowed(const char *origin_hdr, const char *ap_ip_str, const char *admin_hostname);
bool http_sec_csrf_valid(const char *expected_token, const char *provided_token);
bool http_sec_session_valid(const char *expected_token,
                            const char *provided_token,
                            uint32_t created_ms,
                            uint32_t ttl_ms,
                            uint32_t now_ms);

#endif /* CORE_HTTP_SECURITY_H */
