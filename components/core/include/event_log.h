#ifndef CORE_EVENT_LOG_H
#define CORE_EVENT_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EVENT_LOG_CAP          128u
#define EVENT_LOG_DOMAIN_MAX   47u
#define EVENT_LOG_MAX_REASONS  16u

/* Maps fw_verdict_t drop values (3..11) plus DNS-policy answer drop (12) */
#define EVENT_DROP_DNS_POLICY  12u

typedef enum {
    EVENT_DNS_ALLOWED = 0,
    EVENT_DNS_BLOCKED = 1,
    EVENT_DNS_EXCEPTION = 2,
    EVENT_DNS_PORTAL = 3,
    EVENT_DNS_TRAIN_BLOCKED = 4,
    EVENT_DNS_DOMAIN_BLOCKED = 5,
} event_dns_action_t;

typedef struct {
    uint32_t uptime_s;
    uint8_t action;
    char domain[EVENT_LOG_DOMAIN_MAX + 1u];
} event_dns_entry_t;

typedef struct {
    uint32_t total_drops;
    uint32_t drop_counts[EVENT_LOG_MAX_REASONS];
    uint32_t dns_total_seen;
    uint16_t dns_count;
    uint16_t dns_head; /* next write slot */
    event_dns_entry_t dns[EVENT_LOG_CAP];
} event_log_t;

void event_log_init(event_log_t *log);
void event_log_inc_drop(event_log_t *log, uint32_t reason);
uint32_t event_log_total_drops(const event_log_t *log);
uint32_t event_log_get_drop(const event_log_t *log, uint32_t reason);
void event_log_push_dns(event_log_t *log, uint32_t uptime_s, event_dns_action_t action, const char *domain);
/* Copies up to max_entries newest-first into out; returns number copied. */
uint16_t event_log_snapshot_dns(const event_log_t *log,
                                event_dns_entry_t *out,
                                uint16_t max_entries,
                                uint32_t *out_total_seen);
void event_log_clear(event_log_t *log);

#endif /* CORE_EVENT_LOG_H */