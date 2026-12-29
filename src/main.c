#include <stdio.h>
#include <string.h>

#include "airtrap_profile.h"
#include "board_config.h"
#include "boot_splash.h"
#include "config_nvs.h"
#include "config_schema.h"
#include "display_oled.h"
#include "dns_proxy.h"
#include "gpio_switch.h"
#include "http_portal.h"
#include "mdns_service.h"
#include "net_hooks.h"
#include "oled_viewmodel.h"
#include "policy_store.h"
#include "ring_log.h"
#include "state_machine.h"
#include "status_led.h"
#include "wifi_ap_sta.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define OLED_INFO_ROTATE_MS       2000u
#define BOOT_RESET_SHOW_DELAY_MS  500u
#define BOOT_RESET_COUNTDOWN_SEC  5u
#define BOOT_RESET_TOTAL_MS       (BOOT_RESET_SHOW_DELAY_MS + (BOOT_RESET_COUNTDOWN_SEC * 1000u))

static const char *TAG = "main";
static router_config_t s_cfg;
static router_sm_t s_sm;
static SemaphoreHandle_t s_state_lock;
static uint32_t s_splash_start_ms = 0;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000LL);
}

static void sync_net_hooks_locked(const wifi_status_t *ws) {
    policy_view_t pv;
    const policy_view_t *p = policy_store_get_active(&pv) ? &pv : NULL;
    net_hooks_set_state(router_sm_gate_open(&s_sm),
                        s_cfg.firewall_mode,
                        s_cfg.ap_ip,
                        s_cfg.ap_mask,
                        ws && ws->sta_connected,
                        ws ? ws->sta_ip : 0,
                        ws ? ws->sta_mask : 0,
                        p);
}

static void apply_actions_locked(const router_sm_actions_t *act) {
    wifi_status_t ws;
    wifi_ap_sta_get_status(&ws);

    if (act->gate_changed || act->disable_napt) {
        sync_net_hooks_locked(&ws);
    }
    if (act->disable_napt) {
        wifi_ap_sta_set_napt(false);
    }
    if (act->stop_sta) {
        wifi_ap_sta_stop_sta_hard();
    }
    if (act->flush_dns_cache) {
        dns_proxy_flush_cache();
    }
    if (act->start_sta) {
        wifi_ap_sta_start_sta(&s_cfg);
    }
    if (act->enable_napt) {
        wifi_ap_sta_set_napt(true);
    }
    dns_proxy_update_mode(router_sm_gate_open(&s_sm), s_cfg.firewall_mode, s_cfg.portal_mode);
}

static void collect_oled_urls(bool training_mode,
                              bool show_allowed,
                              firewall_mode_t fw_mode,
                              char out[OLED_URL_LINE_COUNT][OLED_URL_RAW_MAX_CHARS + 1]) {
    memset(out, 0, sizeof(char) * OLED_URL_LINE_COUNT * (OLED_URL_RAW_MAX_CHARS + 1));
    bool want_allowed_only = (!show_allowed && !training_mode && fw_mode == FIREWALL_MODE_ALLOWLIST);
    /* Static buffer avoids putting EVENT_LOG_CAP * 56 B on the 4 KiB ctrl_task stack */
    static event_dns_entry_t entries[EVENT_LOG_CAP];
    uint16_t n = ring_log_snapshot_dns(entries, EVENT_LOG_CAP, NULL);
    uint8_t filled = 0;
    for (uint16_t i = 0; i < n && filled < OLED_URL_LINE_COUNT; i++) {
        uint8_t act = entries[i].action;
        bool is_allowed = (act == EVENT_DNS_ALLOWED || act == EVENT_DNS_EXCEPTION);
        bool is_blocked = (act == EVENT_DNS_BLOCKED || act == EVENT_DNS_DOMAIN_BLOCKED || act == EVENT_DNS_TRAIN_BLOCKED);
        bool match = show_allowed ? (is_allowed || is_blocked)
                                  : (want_allowed_only ? is_allowed : is_blocked);
        if (!match) {
            continue;
        }
        char clean[OLED_URL_RAW_MAX_CHARS + 1];
        oled_strip_domain_boilerplate(entries[i].domain, clean, sizeof(clean));
        if (clean[0] == '\0') {
            continue;
        }
        char label[OLED_URL_RAW_MAX_CHARS + 1];
        memset(label, 0, sizeof(label));
        if (show_allowed && is_allowed) {
            snprintf(label, sizeof(label), "A:%.*s", OLED_URL_RAW_MAX_CHARS - 2, clean);
        } else if (training_mode && is_blocked) {
            const char tag = (act == EVENT_DNS_TRAIN_BLOCKED)    ? 'T'
                             : (act == EVENT_DNS_DOMAIN_BLOCKED) ? 'D'
                                                                 : 'B';
            snprintf(label, sizeof(label), "%c:%.*s", tag, OLED_URL_RAW_MAX_CHARS - 2, clean);
        } else {
            snprintf(label, sizeof(label), "%.*s", OLED_URL_RAW_MAX_CHARS, clean);
        }
        bool dup = false;
        for (uint8_t j = 0; j < filled; j++) {
            if (strcmp(out[j], label) == 0) {
                dup = true;
                break;
            }
        }
        if (dup) {
            continue;
        }
        memcpy(out[filled++], label, sizeof(label));
    }
}

static void ctrl_task(void *arg) {
    (void)arg;
    uint32_t last_oled_ms = 0;
    uint32_t logo_pause_until_ms = 0;
    uint8_t logo_angle = profile_idle_logo_start_angle();
    bool was_online = false;
    bool splash_done = false;
    uint8_t last_splash_cols = 0u;
    uint8_t last_splash_words = 0u;
    uint32_t last_splash_draw_ms = s_splash_start_ms;
    uint32_t scroll_epoch_ms = s_splash_start_ms;
    char prev_urls[OLED_URL_LINE_COUNT][OLED_URL_RAW_MAX_CHARS + 1];
    memset(prev_urls, 0, sizeof(prev_urls));
    bool reset_hold_active = false;
    uint32_t reset_hold_start_ms = 0u;
    uint8_t last_reset_sec = 0xFFu;

    for (;;) {
        uint32_t t = now_ms();
        bool sw_changed = false;
        bool sw_on = gpio_switch_poll(t, &sw_changed);

        wifi_status_t ws;
        wifi_ap_sta_get_status(&ws);

        bool sta_disc = false;
        bool sta_fail = false;
        wifi_ap_sta_take_sta_events(&sta_disc, &sta_fail);

        xSemaphoreTake(s_state_lock, portMAX_DELAY);
        if (sw_changed) {
            if (sw_on) {
                if (s_cfg.sta_ssid[0] == '\0') {
                    gpio_switch_force_off();
                    sw_on = false;
                    ring_log_push("BOOT pressed, no upstream AP set; staying OFFLINE");
                } else {
                    router_sm_actions_t a1 = router_sm_handle_event(&s_sm, ROUTER_EVT_SWITCH_ON);
                    apply_actions_locked(&a1);
                    router_sm_actions_t a2 = router_sm_handle_event(&s_sm, ROUTER_EVT_WEB_INTERNET_ON);
                    apply_actions_locked(&a2);
                    if (s_cfg.persist_internet_state && !s_cfg.web_internet_enabled) {
                        s_cfg.web_internet_enabled = true;
                        config_nvs_save(&s_cfg);
                    }
                }
            } else {
                router_sm_actions_t a = router_sm_handle_event(&s_sm, ROUTER_EVT_SWITCH_OFF);
                apply_actions_locked(&a);
                if (s_cfg.persist_internet_state && s_cfg.web_internet_enabled) {
                    s_cfg.web_internet_enabled = false;
                    config_nvs_save(&s_cfg);
                }
            }
        }

        if (ws.sta_subnet_overlap &&
            (s_sm.state == ROUTER_STATE_CONNECTING || s_sm.state == ROUTER_STATE_ONLINE_FILTERED)) {
            router_sm_actions_t a = router_sm_handle_event(&s_sm, ROUTER_EVT_STA_SUBNET_OVERLAP);
            apply_actions_locked(&a);
        } else if (sta_fail &&
                   (s_sm.state == ROUTER_STATE_CONNECTING || s_sm.state == ROUTER_STATE_ONLINE_FILTERED)) {
            router_sm_actions_t a = router_sm_handle_event(&s_sm, ROUTER_EVT_STA_FAILED);
            apply_actions_locked(&a);
        } else if (sta_disc &&
                   (s_sm.state == ROUTER_STATE_ONLINE_FILTERED || s_sm.state == ROUTER_STATE_CONNECTING)) {
            router_sm_actions_t a = router_sm_handle_event(&s_sm, ROUTER_EVT_STA_DISCONNECTED);
            apply_actions_locked(&a);
        } else if (ws.sta_connected && s_sm.state == ROUTER_STATE_CONNECTING) {
            router_sm_actions_t a = router_sm_handle_event(&s_sm, ROUTER_EVT_STA_CONNECTED);
            apply_actions_locked(&a);
        }

        router_state_t cur_state = s_sm.state;
        firewall_mode_t cur_mode = s_cfg.firewall_mode;
        uint8_t max_cli = s_cfg.max_ap_clients;
        bool oled_saver = s_cfg.oled_screensaver;
        bool oled_traffic = s_cfg.oled_traffic_only;
        bool oled_allowed = s_cfg.oled_show_allowed;
        xSemaphoreGive(s_state_lock);

        status_led_update(cur_state, t);

        /* Long-press BOOT factory reset (500 ms debounce before showing 5..1 countdown) */
        if (gpio_switch_raw_pressed()) {
            if (!reset_hold_active) {
                reset_hold_active = true;
                reset_hold_start_ms = t;
                last_reset_sec = 0xFFu;
            }
            uint32_t held_ms = t - reset_hold_start_ms;
            if (held_ms >= BOOT_RESET_TOTAL_MS) {
                oled_viewmodel_t vm;
                memset(&vm, 0, sizeof(vm));
                snprintf(vm.lines[0], sizeof(vm.lines[0]), "FACTORY");
                snprintf(vm.lines[1], sizeof(vm.lines[1]), "RESETTING...");
                display_oled_render(&vm);
                config_nvs_factory_reset();
                vTaskDelay(pdMS_TO_TICKS(250));
                esp_restart();
            } else if (held_ms >= BOOT_RESET_SHOW_DELAY_MS) {
                uint32_t elapsed_cd = held_ms - BOOT_RESET_SHOW_DELAY_MS;
                uint8_t secs_left = (uint8_t)(BOOT_RESET_COUNTDOWN_SEC - (elapsed_cd / 1000u));
                if (secs_left != last_reset_sec) {
                    last_reset_sec = secs_left;
                    oled_viewmodel_t vm;
                    memset(&vm, 0, sizeof(vm));
                    snprintf(vm.lines[0], sizeof(vm.lines[0]), "FACTORY");
                    snprintf(vm.lines[1], sizeof(vm.lines[1]), "RESET IN %u", (unsigned)secs_left);
                    snprintf(vm.lines[2], sizeof(vm.lines[2]), "RELEASE TO");
                    snprintf(vm.lines[3], sizeof(vm.lines[3]), "CANCEL");
                    display_oled_render(&vm);
                }
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
        } else if (reset_hold_active) {
            bool was_showing = (last_reset_sec != 0xFFu);
            reset_hold_active = false;
            last_reset_sec = 0xFFu;
            if (was_showing) {
                was_online = false;
                last_oled_ms = t - 200u; /* Force immediate return to normal OLED screen */
            }
        }

        if (!display_oled_is_present()) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (!splash_done) {
            uint32_t elapsed = t - s_splash_start_ms;
            if (profile_boot_splash_active(elapsed)) {
                bool in_reveal = boot_splash_in_reveal(elapsed);
                uint8_t cols = boot_splash_visible_cols(elapsed);
                uint8_t words = boot_splash_word_count(elapsed);
                bool need_reveal_frame = in_reveal && (t - last_splash_draw_ms) >= 25u;
                bool need_slide = !in_reveal && (cols != last_splash_cols) &&
                                  (cols == BOOT_SPLASH_SPRITE_W || (t - last_splash_draw_ms) >= 30u);
                if (need_reveal_frame || (!in_reveal && (words != last_splash_words || need_slide))) {
                    uint8_t splash_fb[AIRTRAP_OLED_FB_SIZE];
                    if (profile_boot_splash_render(elapsed, splash_fb)) {
                        display_oled_render_raw(splash_fb);
                    }
                    last_splash_cols = cols;
                    last_splash_words = words;
                    last_splash_draw_ms = t;
                }
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            splash_done = true;
            was_online = false;
            last_oled_ms = t - 500u; /* Force immediate transition to telemetry/logo */
        }

        bool training_on = dns_proxy_get_training_mode();
        bool has_act = false;
        uint32_t last_act_ms = ring_log_get_last_activity_ms(&has_act);
        /* Sample timer AFTER last_act_ms and guard against reverse-delta wrap if preempted */
        uint32_t now_act_ms = now_ms();
        uint32_t idle_age_ms = now_act_ms - last_act_ms;
        bool net_idle = !has_act || (idle_age_ms >= PROFILE_IDLE_LOGO_TIMEOUT_MS && idle_age_ms < 0x80000000u);
        bool show_logo = oled_saver && (cur_state == ROUTER_STATE_ONLINE_FILTERED) && net_idle && !training_on;

        if (show_logo) {
            if (!was_online) {
                was_online = true;
                ESP_LOGI(TAG, "OLED -> IDLE_LOGO (idle >= %ums)", (unsigned)PROFILE_IDLE_LOGO_TIMEOUT_MS);
                logo_angle = profile_idle_logo_start_angle();
                last_oled_ms = t;
                logo_pause_until_ms = t + 1000u; /* hold hero pose 1s on entry */
                uint8_t logo_fb[AIRTRAP_OLED_FB_SIZE];
                profile_idle_logo_render(logo_angle, logo_fb);
                display_oled_render_raw(logo_fb);
            } else if ((int32_t)(t - logo_pause_until_ms) >= 0 && (t - last_oled_ms) >= 125u) {
                /* ~8 FPS clockwise rotating 3D logo; pause 1s each hero pose */
                last_oled_ms = t;
                logo_angle = (uint8_t)(logo_angle - 8u);
                uint8_t logo_fb[AIRTRAP_OLED_FB_SIZE];
                profile_idle_logo_render(logo_angle, logo_fb);
                display_oled_render_raw(logo_fb);
                if (logo_angle == profile_idle_logo_start_angle()) {
                    logo_pause_until_ms = t + 1000u;
                }
            }
        } else {
            bool leaving_logo = was_online;
            if (leaving_logo) {
                ESP_LOGI(TAG, "OLED -> TELEMETRY (state=%s train=%d net_idle=%d)",
                         router_state_name(cur_state), training_on ? 1 : 0, net_idle ? 1 : 0);
                scroll_epoch_ms = t;
            }
            was_online = false;
            if (leaving_logo || (t - last_oled_ms) >= 100u) {
                last_oled_ms = t;
                oled_telemetry_t tel = {
                    .state = cur_state,
                    .switch_on = sw_on,
                    .training_mode = training_on,
                    .traffic_only = oled_traffic,
                    .firewall_mode = cur_mode,
                    .info_page = (uint8_t)((t / OLED_INFO_ROTATE_MS) % 3u),
                    .wifi_channel = ws.wifi_channel,
                    .client_count = ws.client_count,
                    .max_clients = max_cli,
                    .sta_connected = ws.sta_connected,
                    .sta_rssi = ws.sta_rssi,
                    .drop_count = ring_log_total_drops(),
                    .min_free_heap_bytes = esp_get_minimum_free_heap_size(),
                };
                collect_oled_urls(training_on, oled_allowed, cur_mode, tel.recent_urls);
                /* Only reset scroll timer when transitioning from empty list so live traffic doesn't snap scroll back */
                bool had_any = false;
                bool has_any = false;
                for (int i = 0; i < OLED_URL_LINE_COUNT; i++) {
                    if (prev_urls[i][0] != '\0') had_any = true;
                    if (tel.recent_urls[i][0] != '\0') has_any = true;
                }
                if (!had_any && has_any) {
                    scroll_epoch_ms = t;
                }
                memcpy(prev_urls, tel.recent_urls, sizeof(prev_urls));
                tel.scroll_elapsed_ms = t - scroll_epoch_ms;
                oled_viewmodel_t vm;
                oled_viewmodel_format(&tel, &vm);
                display_oled_render(&vm);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void) {
    s_state_lock = xSemaphoreCreateMutex();
    configASSERT(s_state_lock != NULL);

    /* 1. Start unconditionally fail-closed */
    router_sm_init(&s_sm);
    net_hooks_set_state(false, FIREWALL_MODE_BLOCKLIST, 0xC0A84D01u, 0xFFFFFF00u, false, 0, 0, NULL);

    status_led_init();
    gpio_switch_init();
    if (display_oled_init()) {
        /* Start non-blocking boot splash immediately while remaining subsystems initialize */
        s_splash_start_ms = now_ms();
        uint8_t splash_fb[AIRTRAP_OLED_FB_SIZE];
        if (profile_boot_splash_render(0u, splash_fb)) {
            display_oled_render_raw(splash_fb);
        }
    }

    /* 2. Load NVS config (reverts to safe offline defaults if missing/invalid) */
    bool cfg_ok = config_nvs_init() && config_nvs_load(&s_cfg);
    if (cfg_ok && BOARD_NET_SWITCH_CONFIGURABLE && s_cfg.switch_gpio >= 0) {
        (void)gpio_switch_set_pin(s_cfg.switch_gpio);
    }
    router_sm_handle_event(&s_sm, cfg_ok ? ROUTER_EVT_CONFIG_VALID : ROUTER_EVT_CONFIG_INVALID);

    /* 3. Validate A/B flash policy partition (mapped once) */
    bool pol_ok = policy_store_init();
    router_sm_handle_event(&s_sm, pol_ok ? ROUTER_EVT_POLICY_VALID : ROUTER_EVT_POLICY_INVALID);

    if (s_cfg.sta_ssid[0] != '\0') {
        router_sm_handle_event(&s_sm, ROUTER_EVT_STA_CONFIGURED);
    }

    /* Update net_hooks with real AP IP/mask and loaded policy while keeping gate closed */
    net_hooks_set_reverse_dns(s_cfg.reverse_dns_filter);
    sync_net_hooks_locked(NULL);

    /* 4. Bring up offline SoftAP + local services */
    wifi_ap_sta_init(&s_cfg);
    dns_proxy_start(&s_cfg);
    if (config_nvs_get_training_mode()) {
        bool has_target = false;
        for (uint8_t i = 0; i < s_cfg.reservation_count; i++) {
            if (s_cfg.reservations[i].profile == CLIENT_PROFILE_TARGET) {
                has_target = true;
                break;
            }
        }
        if (has_target) {
            dns_proxy_set_training_mode(true);
            ESP_LOGI(TAG, "Restored Training Mode=ON from NVS");
        } else {
            (void)config_nvs_set_training_mode(false);
            ESP_LOGW(TAG, "Training Mode cleared on boot (no target pinned)");
        }
    }
    mdns_service_start(&s_cfg);
    http_portal_start(&s_cfg, &s_sm, s_state_lock, apply_actions_locked);

    /* Optional reboot persistence: only when explicitly opted in by user */
    if (s_cfg.persist_internet_state && s_cfg.web_internet_enabled &&
        s_cfg.sta_ssid[0] != '\0' && s_sm.state == ROUTER_STATE_OFFLINE_LOCAL) {
#if BOARD_NET_SWITCH_IS_MOMENTARY
        gpio_switch_force_on();
#endif
        if (!s_cfg.require_hw_switch || gpio_switch_is_on()) {
            xSemaphoreTake(s_state_lock, portMAX_DELAY);
            router_sm_actions_t a1 = router_sm_handle_event(&s_sm, ROUTER_EVT_SWITCH_ON);
            apply_actions_locked(&a1);
            router_sm_actions_t a2 = router_sm_handle_event(&s_sm, ROUTER_EVT_WEB_INTERNET_ON);
            apply_actions_locked(&a2);
            xSemaphoreGive(s_state_lock);
            ESP_LOGI(TAG, "Restored persisted internet state=ON");
        }
    }

    profile_on_boot(&s_cfg);

    ESP_LOGI(TAG, "Booted in state=%s (min heap=%lu B)",
             router_state_name(s_sm.state),
             (unsigned long)esp_get_minimum_free_heap_size());

    xTaskCreate(ctrl_task, "ctrl_task", 4096, NULL, 6, NULL);
}
