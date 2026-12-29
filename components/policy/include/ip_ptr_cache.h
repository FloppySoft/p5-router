#ifndef POLICY_IP_PTR_CACHE_H
#define POLICY_IP_PTR_CACHE_H

#include <stdbool.h>
#include <stdint.h>

#define IP_PTR_CACHE_CAP      64u
#define IP_PTR_MAX_TTL_SEC    3600u
#define IP_PTR_PENDING_TTL_S  10u
#define IP_PTR_NEG_TTL_S      300u

typedef enum {
    IP_PTR_NONE = 0,
    IP_PTR_PENDING = 1,
    IP_PTR_ALLOW = 2,
    IP_PTR_BLOCK = 3,
} ip_ptr_state_t;

typedef struct {
    uint32_t ip;
    uint32_t added_s;
    uint32_t ttl_s;
    uint8_t state;
    uint8_t pad[3];
} ip_ptr_entry_t;

typedef struct {
    ip_ptr_entry_t entries[IP_PTR_CACHE_CAP];
} ip_ptr_cache_t;

void ip_ptr_cache_init(ip_ptr_cache_t *cache);
void ip_ptr_cache_clear(ip_ptr_cache_t *cache);
ip_ptr_state_t ip_ptr_cache_get(const ip_ptr_cache_t *cache, uint32_t ip, uint32_t now_s);
void ip_ptr_cache_set(ip_ptr_cache_t *cache, uint32_t ip, ip_ptr_state_t state, uint32_t now_s, uint32_t ttl_s);

#endif /* POLICY_IP_PTR_CACHE_H */
