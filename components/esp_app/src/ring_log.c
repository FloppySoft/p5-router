#include "ring_log.h"

#include <stdatomic.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static const char *TAG = "ring_log";
static portMUX_TYPE s_log_lock = portMUX_INITIALIZER_UNLOCKED;
static event_log_t s_log;
static atomic_bool s_has_activity = false;
static atomic_uint_fast32_t s_last_activity_ms = 0;

uint32_t ring_log_uptime_sec(void) {
    return (uint32_t)(esp_timer_get_time() / 1000000LL);
}

void ring_log_mark_activity(void) {
    atomic_store(&s_last_activity_ms, (uint32_t)(esp_timer_get_time() / 1000LL));
    atomic_store(&s_has_activity, true);
}

uint32_t ring_log_get_last_activity_ms(bool *out_has_activity) {
    if (out_has_activity) {
        *out_has_activity = atomic_load(&s_has_activity);
    }
    return (uint32_t)atomic_load(&s_last_activity_ms);
}

void ring_log_push(const char *msg) {
    if (!msg) {
        return;
    }
    ESP_LOGI(TAG, "[%lus] %s", (unsigned long)ring_log_uptime_sec(), msg);
}

void ring_log_inc_drop(uint32_t reason) {
    portENTER_CRITICAL(&s_log_lock);
    event_log_inc_drop(&s_log, reason);
    portEXIT_CRITICAL(&s_log_lock);
}

uint32_t ring_log_total_drops(void) {
    portENTER_CRITICAL(&s_log_lock);
    uint32_t total = event_log_total_drops(&s_log);
    portEXIT_CRITICAL(&s_log_lock);
    return total;
}

void ring_log_get_drop_snapshot(uint32_t *out_total, uint32_t out_reasons[EVENT_LOG_MAX_REASONS]) {
    portENTER_CRITICAL(&s_log_lock);
    if (out_total) {
        *out_total = s_log.total_drops;
    }
    if (out_reasons) {
        memcpy(out_reasons, s_log.drop_counts, sizeof(s_log.drop_counts));
    }
    portEXIT_CRITICAL(&s_log_lock);
}

void ring_log_push_dns(event_dns_action_t action, const char *domain) {
    uint32_t up = ring_log_uptime_sec();
    ring_log_mark_activity();
    portENTER_CRITICAL(&s_log_lock);
    event_log_push_dns(&s_log, up, action, domain);
    portEXIT_CRITICAL(&s_log_lock);
}

uint16_t ring_log_snapshot_dns(event_dns_entry_t *out, uint16_t max_entries, uint32_t *out_total_seen) {
    portENTER_CRITICAL(&s_log_lock);
    uint16_t n = event_log_snapshot_dns(&s_log, out, max_entries, out_total_seen);
    portEXIT_CRITICAL(&s_log_lock);
    return n;
}

void ring_log_clear(void) {
    portENTER_CRITICAL(&s_log_lock);
    event_log_clear(&s_log);
    portEXIT_CRITICAL(&s_log_lock);
}