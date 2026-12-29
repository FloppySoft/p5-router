#ifndef POLICY_IP_PIN_TABLE_H
#define POLICY_IP_PIN_TABLE_H

#include <stdbool.h>
#include <stdint.h>

#define IP_PIN_TABLE_CAP    32u
#define IP_PIN_MAX_TTL_SEC  300u

typedef struct {
    uint32_t ip;
    uint32_t added_s;
    uint32_t ttl_s;
    bool valid;
} ip_pin_entry_t;

typedef struct {
    ip_pin_entry_t entries[IP_PIN_TABLE_CAP];
} ip_pin_table_t;

void ip_pin_init(ip_pin_table_t *table);
void ip_pin_clear(ip_pin_table_t *table);
void ip_pin_add(ip_pin_table_t *table, uint32_t ip, uint32_t now_s, uint32_t ttl_s);
bool ip_pin_contains(const ip_pin_table_t *table, uint32_t ip, uint32_t now_s);

#endif /* POLICY_IP_PIN_TABLE_H */