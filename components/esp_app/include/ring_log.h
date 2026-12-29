#ifndef ESP_APP_RING_LOG_H
#define ESP_APP_RING_LOG_H

#include <stdbool.h>
#include <stdint.h>
#include "event_log.h"

void ring_log_push(const char *msg);
void ring_log_inc_drop(uint32_t reason);
uint32_t ring_log_total_drops(void);
void ring_log_get_drop_snapshot(uint32_t *out_total, uint32_t out_reasons[EVENT_LOG_MAX_REASONS]);
void ring_log_push_dns(event_dns_action_t action, const char *domain);
uint16_t ring_log_snapshot_dns(event_dns_entry_t *out, uint16_t max_entries, uint32_t *out_total_seen);
void ring_log_clear(void);
uint32_t ring_log_uptime_sec(void);
void ring_log_mark_activity(void);
uint32_t ring_log_get_last_activity_ms(bool *out_has_activity);

#endif /* ESP_APP_RING_LOG_H */
