#include "ipv4_matcher.h"
#include "policy_format.h"
#include "subnet_check.h"

bool ipv4_exact_table_contains(const uint8_t *sorted_le_ips, uint16_t count, uint32_t ip) {
    if (!sorted_le_ips || count == 0) {
        return false;
    }
    int32_t lo = 0;
    int32_t hi = (int32_t)count - 1;
    while (lo <= hi) {
        int32_t mid = lo + ((hi - lo) / 2);
        uint32_t cur = policy_read_u32_le(sorted_le_ips + (size_t)mid * 4u);
        if (cur == ip) {
            return true;
        }
        if (cur < ip) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return false;
}

bool ipv4_cidr_table_contains(const uint8_t *le_cidrs, uint16_t count, uint32_t ip) {
    if (!le_cidrs || count == 0) {
        return false;
    }
    for (uint16_t i = 0; i < count; i++) {
        uint32_t net = policy_read_u32_le(le_cidrs + (size_t)i * 8u);
        uint32_t mask = policy_read_u32_le(le_cidrs + (size_t)i * 8u + 4u);
        if (ipv4_in_cidr(ip, net, mask)) {
            return true;
        }
    }
    return false;
}
