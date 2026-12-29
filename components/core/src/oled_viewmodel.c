#include "oled_viewmodel.h"

#include <stdio.h>
#include <string.h>

static void format_drops(uint32_t drops, char *buf, size_t buf_len) {
    if (drops >= 1000000u) {
        uint32_t m = drops / 1000000u;
        if (m > 99u) m = 99u;
        snprintf(buf, buf_len, "%uM", (unsigned)m);
    } else if (drops >= 1000u) {
        uint32_t k = drops / 1000u;
        if (k > 99u) k = 99u;
        snprintf(buf, buf_len, "%uk", (unsigned)k);
    } else {
        snprintf(buf, buf_len, "%u", (unsigned)drops);
    }
}

static void format_heap_k(uint32_t bytes, char *buf, size_t buf_len) {
    uint32_t kib = bytes / 1024u;
    if (kib > 999u) {
        kib = 999u;
    }
    snprintf(buf, buf_len, "%uK", (unsigned)kib);
}

static const char *mode_label(const oled_telemetry_t *tel) {
    if (tel->training_mode) {
        return "TRAINING";
    }
    return tel->firewall_mode == FIREWALL_MODE_ALLOWLIST ? "ALLOWL" : "BLOCKL";
}

static bool ascii_ieq_prefix(const char *s, const char *prefix, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char a = s[i];
        char b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

void oled_strip_domain_boilerplate(const char *src, char *out, size_t out_size) {
    if (!out || out_size == 0) {
        return;
    }
    out[0] = '\0';
    if (!src || src[0] == '\0') {
        return;
    }

    const char *p = src;
    if (ascii_ieq_prefix(p, "https://", 8u)) {
        p += 8u;
    } else if (ascii_ieq_prefix(p, "http://", 7u)) {
        p += 7u;
    }

    /* Strip leading boilerplate labels only when a domain dot still remains after them */
    for (;;) {
        size_t skip = 0u;
        if (ascii_ieq_prefix(p, "www.", 4u)) {
            skip = 4u;
        } else if (ascii_ieq_prefix(p, "www", 3u) && p[3] >= '0' && p[3] <= '9' && p[4] == '.') {
            skip = 5u;
        } else if (ascii_ieq_prefix(p, "m.", 2u)) {
            skip = 2u;
        }
        if (skip > 0u && strchr(p + skip, '.') != NULL) {
            p += skip;
            continue;
        }
        break;
    }

    size_t len = strlen(p);
    while (len > 0u && p[len - 1u] == '.') {
        len--;
    }
    if (len >= out_size) {
        len = out_size - 1u;
    }
    memcpy(out, p, len);
    out[len] = '\0';
}

void oled_viewmodel_format(const oled_telemetry_t *tel, oled_viewmodel_t *out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (!tel) {
        snprintf(out->lines[0], sizeof(out->lines[0]), "FAULT");
        snprintf(out->lines[1], sizeof(out->lines[1]), "NO TELEMETRY");
        return;
    }

    int start_row = tel->traffic_only ? 0 : 2;
    int url_slots = OLED_LINE_COUNT - start_row;

    if (!tel->traffic_only) {
        out->invert_mask = 0x03u; /* Rows 0 & 1 stats: black text on white ground */
        /* Line 1: state (ON/OFF) + active filter mode (max 12 chars: "OFF TRAINING") */
        switch (tel->state) {
            case ROUTER_STATE_BOOT_LOCKED:
                snprintf(out->lines[0], sizeof(out->lines[0]), "BOOT");
                break;
            case ROUTER_STATE_OFFLINE_LOCAL:
                snprintf(out->lines[0], sizeof(out->lines[0]), "OFF %s", mode_label(tel));
                break;
            case ROUTER_STATE_CONNECTING:
                snprintf(out->lines[0], sizeof(out->lines[0]), "CONNECTING..");
                break;
            case ROUTER_STATE_ONLINE_FILTERED:
                snprintf(out->lines[0], sizeof(out->lines[0]), "ON %s", mode_label(tel));
                break;
            case ROUTER_STATE_FAULT_LOCKED:
            default:
                snprintf(out->lines[0], sizeof(out->lines[0]), "FAULT");
                break;
        }

        /* Line 2: rotates every 2 s through CH/clients, IP/RSSI, and Drops/Heap */
        uint8_t page = (uint8_t)(tel->info_page % 3u);
        if (page == 0u) {
            uint8_t ch = tel->wifi_channel > 14 ? 0 : tel->wifi_channel;
            unsigned cc = tel->client_count > 99 ? 99 : tel->client_count;
            unsigned mc = tel->max_clients > 99 ? 99 : tel->max_clients;
            snprintf(out->lines[1], sizeof(out->lines[1]), "CH:%-2u %u/%u", (unsigned)ch, cc, mc);
        } else if (page == 1u) {
            if (tel->sta_connected && tel->state == ROUTER_STATE_ONLINE_FILTERED) {
                snprintf(out->lines[1], sizeof(out->lines[1]), "STA:%ddBm", (int)tel->sta_rssi);
            } else {
                snprintf(out->lines[1], sizeof(out->lines[1]), "192.168.77.1");
            }
        } else {
            char d_buf[4];
            char h_buf[5];
            format_drops(tel->drop_count, d_buf, sizeof(d_buf));
            format_heap_k(tel->min_free_heap_bytes, h_buf, sizeof(h_buf));
            snprintf(out->lines[1], sizeof(out->lines[1]), "D:%-3s H:%.4s", d_buf, h_buf);
        }
    }

    /* URL rows: boilerplate-stripped domains with synced start/scroll/end-hold cycle */
    char clean[OLED_URL_LINE_COUNT][OLED_URL_RAW_MAX_CHARS + 1];
    size_t max_off[OLED_URL_LINE_COUNT];
    size_t longest_off = 0u;

    for (int i = 0; i < url_slots && i < OLED_URL_LINE_COUNT; i++) {
        oled_strip_domain_boilerplate(tel->recent_urls[i], clean[i], sizeof(clean[i]));
        size_t clen = strlen(clean[i]);
        max_off[i] = (clen > OLED_LINE_MAX_CHARS) ? (clen - OLED_LINE_MAX_CHARS) : 0u;
        if (max_off[i] > longest_off) {
            longest_off = max_off[i];
        }
    }

    size_t step = 0u;
    if (longest_off > 0u) {
        uint32_t scroll_span_ms = (uint32_t)(longest_off * OLED_SCROLL_STEP_MS);
        uint32_t cycle_ms = OLED_SCROLL_START_HOLD_MS + scroll_span_ms + OLED_SCROLL_END_HOLD_MS;
        uint32_t phase_ms = tel->scroll_elapsed_ms % cycle_ms;
        if (phase_ms < OLED_SCROLL_START_HOLD_MS) {
            step = 0u;
        } else if (phase_ms < OLED_SCROLL_START_HOLD_MS + scroll_span_ms) {
            step = (size_t)((phase_ms - OLED_SCROLL_START_HOLD_MS) / OLED_SCROLL_STEP_MS) + 1u;
            if (step > longest_off) {
                step = longest_off;
            }
        } else {
            step = longest_off;
        }
    }

    for (int i = 0; i < url_slots && (start_row + i) < OLED_LINE_COUNT; i++) {
        size_t off = (step < max_off[i]) ? step : max_off[i];
        snprintf(out->lines[start_row + i], sizeof(out->lines[start_row + i]), "%.*s",
                 OLED_LINE_MAX_CHARS, clean[i] + off);
    }
}
