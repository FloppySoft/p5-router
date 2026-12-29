#ifndef CORE_SUBNET_CHECK_H
#define CORE_SUBNET_CHECK_H

#include <stdbool.h>
#include <stdint.h>

/* All IPv4 arguments are in HOST byte order (e.g., 192.168.77.1 == 0xC0A84D01u). */

bool ipv4_parse(const char *str, uint32_t *out_ip);
bool ipv4_is_valid_netmask(uint32_t mask);
bool ipv4_subnets_overlap(uint32_t ip_a, uint32_t mask_a, uint32_t ip_b, uint32_t mask_b);
bool ipv4_is_private_or_special(uint32_t ip);
bool ipv4_in_cidr(uint32_t ip, uint32_t network, uint32_t mask);

#endif /* CORE_SUBNET_CHECK_H */
