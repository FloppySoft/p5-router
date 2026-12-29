#ifndef CORE_OLED_VIEWMODEL_H
#define CORE_OLED_VIEWMODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config_schema.h"
#include "state_machine.h"

/* 72x40 SSD1306: 12 chars wide (6 px/glyph) x 5 pages tall (8 px/line) */
#define OLED_LINE_COUNT           5
#define OLED_LINE_MAX_CHARS       12
#define OLED_URL_LINE_COUNT       5
#define OLED_URL_RAW_MAX_CHARS    47

#define OLED_SCROLL_START_HOLD_MS 1000u
#define OLED_SCROLL_STEP_MS       100u
#define OLED_SCROLL_END_HOLD_MS   500u

typedef struct {
    router_state_t state;
    bool switch_on;
    bool training_mode;
    bool traffic_only; /* true: all 5 rows show recent URLs (no stats header) */
    firewall_mode_t firewall_mode;
    uint8_t info_page; /* 0: CH/clients, 1: IP/RSSI, 2: drops/heap (mod 3) */
    uint32_t scroll_elapsed_ms; /* shared clock driving synced scrolling on rows 3..5 */
    uint8_t wifi_channel;
    uint8_t client_count;
    uint8_t max_clients;
    bool sta_connected;
    int8_t sta_rssi;
    uint32_t drop_count;
    uint32_t min_free_heap_bytes;
    char recent_urls[OLED_URL_LINE_COUNT][OLED_URL_RAW_MAX_CHARS + 1];
} oled_telemetry_t;

typedef struct {
    char lines[OLED_LINE_COUNT][OLED_LINE_MAX_CHARS + 1];
    uint8_t invert_mask; /* Bit i set = render row i inverted (black text on white ground) */
} oled_viewmodel_t;

/* Strips common URL boilerplate (scheme, trailing dot, www./wwwN./m.) safely. */
void oled_strip_domain_boilerplate(const char *src, char *out, size_t out_size);

void oled_viewmodel_format(const oled_telemetry_t *tel, oled_viewmodel_t *out);

#endif /* CORE_OLED_VIEWMODEL_H */
