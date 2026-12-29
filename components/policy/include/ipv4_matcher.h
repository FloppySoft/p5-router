#ifndef POLICY_IPV4_MATCHER_H
#define POLICY_IPV4_MATCHER_H

#include <stdbool.h>
#include <stdint.h>

bool ipv4_exact_table_contains(const uint8_t *sorted_le_ips, uint16_t count, uint32_t ip);
bool ipv4_cidr_table_contains(const uint8_t *le_cidrs, uint16_t count, uint32_t ip);

#endif /* POLICY_IPV4_MATCHER_H */
