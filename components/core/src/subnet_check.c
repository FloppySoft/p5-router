#include "subnet_check.h"

#include <stddef.h>

bool ipv4_parse(const char *str, uint32_t *out_ip) {
    if (!str || !out_ip || *str == '\0') {
        return false;
    }

    uint32_t result = 0;
    const char *p = str;

    for (int octet = 0; octet < 4; octet++) {
        if (*p < '0' || *p > '9') {
            return false;
        }
        /* Reject leading zeros like "01" (ambiguous octal) */
        if (*p == '0' && p[1] >= '0' && p[1] <= '9') {
            return false;
        }

        uint32_t val = 0;
        int digits = 0;
        while (*p >= '0' && *p <= '9') {
            val = val * 10u + (uint32_t)(*p - '0');
            digits++;
            if (digits > 3 || val > 255u) {
                return false;
            }
            p++;
        }

        result = (result << 8) | val;

        if (octet < 3) {
            if (*p != '.') {
                return false;
            }
            p++;
        }
    }

    if (*p != '\0') {
        return false;
    }

    *out_ip = result;
    return true;
}

bool ipv4_is_valid_netmask(uint32_t mask) {
    if (mask == 0u) {
        return true; /* /0 is contiguous mathematically */
    }
    uint32_t inv = ~mask;
    return ((inv + 1u) & inv) == 0u;
}

bool ipv4_in_cidr(uint32_t ip, uint32_t network, uint32_t mask) {
    if (!ipv4_is_valid_netmask(mask)) {
        return false;
    }
    return (ip & mask) == (network & mask);
}

bool ipv4_subnets_overlap(uint32_t ip_a, uint32_t mask_a, uint32_t ip_b, uint32_t mask_b) {
    if (!ipv4_is_valid_netmask(mask_a) || !ipv4_is_valid_netmask(mask_b)) {
        /* Fail-closed: treat invalid masks as overlapping so routing stays blocked */
        return true;
    }
    uint32_t common = mask_a & mask_b;
    return (ip_a & common) == (ip_b & common);
}

bool ipv4_is_private_or_special(uint32_t ip) {
    /* 0.0.0.0/8 - unspecified */
    if ((ip & 0xFF000000u) == 0x00000000u) return true;
    /* 10.0.0.0/8 - RFC1918 */
    if ((ip & 0xFF000000u) == 0x0A000000u) return true;
    /* 100.64.0.0/10 - CGNAT */
    if ((ip & 0xFFC00000u) == 0x64400000u) return true;
    /* 127.0.0.0/8 - Loopback */
    if ((ip & 0xFF000000u) == 0x7F000000u) return true;
    /* 169.254.0.0/16 - Link-local */
    if ((ip & 0xFFFF0000u) == 0xA9FE0000u) return true;
    /* 172.16.0.0/12 - RFC1918 */
    if ((ip & 0xFFF00000u) == 0xAC100000u) return true;
    /* 192.0.2.0/24, 198.51.100.0/24, 203.0.113.0/24 are TEST-NET (intentionally NOT blocked here) */
    /* 192.168.0.0/16 - RFC1918 */
    if ((ip & 0xFFFF0000u) == 0xC0A80000u) return true;
    /* 224.0.0.0/4 - Multicast */
    if ((ip & 0xF0000000u) == 0xE0000000u) return true;
    /* 240.0.0.0/4 - Reserved + 255.255.255.255 broadcast */
    if ((ip & 0xF0000000u) == 0xF0000000u) return true;
    return false;
}
