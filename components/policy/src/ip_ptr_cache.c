#include "ip_ptr_cache.h"

#include <string.h>

static bool entry_expired(const ip_ptr_entry_t *e, uint32_t now_s) {
    if (e->state == IP_PTR_NONE || e->ttl_s == 0u) {
        return true;
    }
    return (uint32_t)(now_s - e->added_s) >= e->ttl_s;
}

static uint32_t clamp_ttl(uint32_t ttl_s) {
    if (ttl_s == 0u) {
        return 1u;
    }
    return (ttl_s > IP_PTR_MAX_TTL_SEC) ? IP_PTR_MAX_TTL_SEC : ttl_s;
}

void ip_ptr_cache_init(ip_ptr_cache_t *cache) {
    if (!cache) {
        return;
    }
    memset(cache, 0, sizeof(*cache));
}

void ip_ptr_cache_clear(ip_ptr_cache_t *cache) {
    ip_ptr_cache_init(cache);
}

ip_ptr_state_t ip_ptr_cache_get(const ip_ptr_cache_t *cache, uint32_t ip, uint32_t now_s) {
    if (!cache || ip == 0u) {
        return IP_PTR_NONE;
    }
    for (uint32_t i = 0; i < IP_PTR_CACHE_CAP; i++) {
        const ip_ptr_entry_t *e = &cache->entries[i];
        if (e->state != IP_PTR_NONE && e->ip == ip && !entry_expired(e, now_s)) {
            return (ip_ptr_state_t)e->state;
        }
    }
    return IP_PTR_NONE;
}

void ip_ptr_cache_set(ip_ptr_cache_t *cache,
                      uint32_t ip,
                      ip_ptr_state_t state,
                      uint32_t now_s,
                      uint32_t ttl_s) {
    if (!cache || ip == 0u || state == IP_PTR_NONE) {
        return;
    }
    uint32_t clamped = clamp_ttl(ttl_s);

    /* Update existing entry in place if present */
    for (uint32_t i = 0; i < IP_PTR_CACHE_CAP; i++) {
        if (cache->entries[i].state != IP_PTR_NONE && cache->entries[i].ip == ip) {
            cache->entries[i].added_s = now_s;
            cache->entries[i].ttl_s = clamped;
            cache->entries[i].state = (uint8_t)state;
            return;
        }
    }

    /* Prefer free/expired slot; otherwise evict entry with shortest remaining TTL */
    uint32_t victim = 0u;
    uint32_t min_rem = UINT32_MAX;
    for (uint32_t i = 0; i < IP_PTR_CACHE_CAP; i++) {
        const ip_ptr_entry_t *e = &cache->entries[i];
        if (entry_expired(e, now_s)) {
            victim = i;
            break;
        }
        uint32_t elapsed = (uint32_t)(now_s - e->added_s);
        uint32_t rem = (elapsed < e->ttl_s) ? (e->ttl_s - elapsed) : 0u;
        if (rem < min_rem) {
            min_rem = rem;
            victim = i;
        }
    }

    cache->entries[victim].ip = ip;
    cache->entries[victim].added_s = now_s;
    cache->entries[victim].ttl_s = clamped;
    cache->entries[victim].state = (uint8_t)state;
}
