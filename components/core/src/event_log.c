#include "event_log.h"

#include <string.h>

void event_log_init(event_log_t *log) {
    if (!log) {
        return;
    }
    memset(log, 0, sizeof(*log));
}

void event_log_inc_drop(event_log_t *log, uint32_t reason) {
    if (!log) {
        return;
    }
    log->total_drops++;
    if (reason < EVENT_LOG_MAX_REASONS) {
        log->drop_counts[reason]++;
    }
}

uint32_t event_log_total_drops(const event_log_t *log) {
    return log ? log->total_drops : 0u;
}

uint32_t event_log_get_drop(const event_log_t *log, uint32_t reason) {
    if (!log || reason >= EVENT_LOG_MAX_REASONS) {
        return 0u;
    }
    return log->drop_counts[reason];
}

void event_log_push_dns(event_log_t *log, uint32_t uptime_s, event_dns_action_t action, const char *domain) {
    if (!log || !domain || domain[0] == '\0') {
        return;
    }
    event_dns_entry_t *slot = &log->dns[log->dns_head];
    slot->uptime_s = uptime_s;
    slot->action = (uint8_t)action;
    size_t len = strlen(domain);
    if (len > EVENT_LOG_DOMAIN_MAX) {
        len = EVENT_LOG_DOMAIN_MAX;
    }
    memcpy(slot->domain, domain, len);
    slot->domain[len] = '\0';

    log->dns_head = (uint16_t)((log->dns_head + 1u) % EVENT_LOG_CAP);
    if (log->dns_count < EVENT_LOG_CAP) {
        log->dns_count++;
    }
    log->dns_total_seen++;
}

uint16_t event_log_snapshot_dns(const event_log_t *log,
                                event_dns_entry_t *out,
                                uint16_t max_entries,
                                uint32_t *out_total_seen) {
    if (out_total_seen) {
        *out_total_seen = log ? log->dns_total_seen : 0u;
    }
    if (!log || !out || max_entries == 0u || log->dns_count == 0u) {
        return 0u;
    }
    uint16_t n = (log->dns_count < max_entries) ? log->dns_count : max_entries;
    for (uint16_t i = 0; i < n; i++) {
        uint16_t idx = (uint16_t)((log->dns_head + EVENT_LOG_CAP - 1u - i) % EVENT_LOG_CAP);
        out[i] = log->dns[idx];
    }
    return n;
}

void event_log_clear(event_log_t *log) {
    event_log_init(log);
}