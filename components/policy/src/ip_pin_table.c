#include "ip_pin_table.h"

#include <limits.h>
#include <string.h>

static bool entry_active(const ip_pin_entry_t *e, uint32_t now_s) {
    if (!e->valid || e->ttl_s == 0u) {
        return false;
    }
    return (uint32_t)(now_s - e->added_s) < e->ttl_s;
}

static uint32_t remaining_ttl(const ip_pin_entry_t *e, uint32_t now_s) {
    if (!entry_active(e, now_s)) {
        return 0u;
    }
    return e->ttl_s - (uint32_t)(now_s - e->added_s);
}

void ip_pin_init(ip_pin_table_t *table) {
    if (!table) {
        return;
    }
    memset(table, 0, sizeof(*table));
}

void ip_pin_clear(ip_pin_table_t *table) {
    ip_pin_init(table);
}

void ip_pin_add(ip_pin_table_t *table, uint32_t ip, uint32_t now_s, uint32_t ttl_s) {
    if (!table || ip == 0u || ttl_s == 0u) {
        return;
    }
    if (ttl_s > IP_PIN_MAX_TTL_SEC) {
        ttl_s = IP_PIN_MAX_TTL_SEC;
    }

    /* Update existing entry in place */
    for (uint32_t i = 0; i < IP_PIN_TABLE_CAP; i++) {
        if (table->entries[i].valid && table->entries[i].ip == ip) {
            table->entries[i].added_s = now_s;
            table->entries[i].ttl_s = ttl_s;
            return;
        }
    }

    /* Pick first free/expired slot, else evict slot with smallest remaining TTL */
    uint32_t victim = 0;
    uint32_t min_rem = UINT32_MAX;
    for (uint32_t i = 0; i < IP_PIN_TABLE_CAP; i++) {
        uint32_t rem = remaining_ttl(&table->entries[i], now_s);
        if (rem == 0u) {
            victim = i;
            break;
        }
        if (rem < min_rem) {
            min_rem = rem;
            victim = i;
        }
    }

    table->entries[victim].ip = ip;
    table->entries[victim].added_s = now_s;
    table->entries[victim].ttl_s = ttl_s;
    table->entries[victim].valid = true;
}

bool ip_pin_contains(const ip_pin_table_t *table, uint32_t ip, uint32_t now_s) {
    if (!table || ip == 0u) {
        return false;
    }
    for (uint32_t i = 0; i < IP_PIN_TABLE_CAP; i++) {
        if (table->entries[i].ip == ip && entry_active(&table->entries[i], now_s)) {
            return true;
        }
    }
    return false;
}