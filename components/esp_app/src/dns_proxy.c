#include "airtrap_profile.h"
#include "dns_proxy.h"
#include "dns_codec.h"
#include "domain_matcher.h"
#include "ip_ptr_cache.h"
#include "net_hooks.h"
#include "policy_store.h"
#include "ring_log.h"
#include "wifi_ap_sta.h"

#include <stdatomic.h>
#include <string.h>
#include <sys/time.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#define DNS_MAX_MSG_SIZE 1024u

typedef struct {
    uint32_t ap_ip;
    char admin_hostname[CFG_HOST_MAX_LEN + 1];
    char target_alias[CFG_HOST_MAX_LEN + 1];
    uint8_t reservation_count;
    client_reservation_t reservations[CFG_MAX_RESERVATIONS];
} dns_cfg_snapshot_t;

static const char *TAG = "dns_proxy";
static portMUX_TYPE s_cfg_lock = portMUX_INITIALIZER_UNLOCKED;
static dns_cfg_snapshot_t s_cfg_snap;
static atomic_bool s_online = false;
static atomic_bool s_training_mode = false;
static atomic_int s_fw_mode = FIREWALL_MODE_BLOCKLIST;
static atomic_int s_portal_mode = PORTAL_MODE_AUTO_POPUP;
static atomic_uint_fast32_t s_cache_gen = 1;

void dns_proxy_update_config(const router_config_t *cfg) {
    if (!cfg) {
        return;
    }
    dns_cfg_snapshot_t snap;
    memset(&snap, 0, sizeof(snap));
    snap.ap_ip = cfg->ap_ip;
    strncpy(snap.admin_hostname, cfg->admin_hostname, CFG_HOST_MAX_LEN);
    snap.admin_hostname[CFG_HOST_MAX_LEN] = '\0';
    strncpy(snap.target_alias, cfg->target_alias, CFG_HOST_MAX_LEN);
    snap.target_alias[CFG_HOST_MAX_LEN] = '\0';
    snap.reservation_count = cfg->reservation_count <= CFG_MAX_RESERVATIONS
                                 ? cfg->reservation_count
                                 : CFG_MAX_RESERVATIONS;
    memcpy(snap.reservations, cfg->reservations,
           (size_t)snap.reservation_count * sizeof(client_reservation_t));

    portENTER_CRITICAL(&s_cfg_lock);
    s_cfg_snap = snap;
    portEXIT_CRITICAL(&s_cfg_lock);
}

static void get_cfg_snapshot(dns_cfg_snapshot_t *out) {
    portENTER_CRITICAL(&s_cfg_lock);
    *out = s_cfg_snap;
    portEXIT_CRITICAL(&s_cfg_lock);
}

void dns_proxy_update_mode(bool online, firewall_mode_t fw_mode, portal_mode_t portal_mode) {
    atomic_store(&s_online, online);
    atomic_store(&s_fw_mode, (int)fw_mode);
    atomic_store(&s_portal_mode, (int)portal_mode);
}

void dns_proxy_set_training_mode(bool enabled) {
    atomic_store(&s_training_mode, enabled);
    dns_proxy_flush_cache();
}

bool dns_proxy_get_training_mode(void) {
    return atomic_load(&s_training_mode);
}

void dns_proxy_flush_cache(void) {
    atomic_fetch_add(&s_cache_gen, 1);
    net_hooks_clear_allow_pins();
    net_hooks_clear_ptr_cache();
}

typedef enum {
    FWD_OK = 0,
    FWD_POLICY_BLOCK,
    FWD_TRANSIENT_ERR,
} dns_fwd_result_t;

static dns_fwd_result_t forward_upstream_udp(const char *qname,
                                             const uint8_t *req,
                                             size_t req_len,
                                             uint16_t tx_id,
                                             uint32_t start_gen,
                                             firewall_mode_t fw_mode,
                                             const policy_view_t *policy,
                                             uint8_t *resp_out,
                                             size_t resp_cap,
                                             size_t *out_len) {
    *out_len = 0;
    uint32_t upstream_ip = wifi_ap_sta_get_upstream_dns();
    if (upstream_ip == 0) {
        ESP_LOGW(TAG, "Upstream DNS IP is 0; returning SERVFAIL for %s", qname ? qname : "?");
        return FWD_TRANSIENT_ERR;
    }
    if (!atomic_load(&s_online)) {
        return FWD_TRANSIENT_ERR;
    }

    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        ESP_LOGW(TAG, "Upstream UDP socket failed for %s (exhausted?)", qname ? qname : "?");
        return FWD_TRANSIENT_ERR;
    }
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    struct sockaddr_in dst = { 0 };
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    dst.sin_addr.s_addr = htonl(upstream_ip);

    dns_fwd_result_t res = FWD_TRANSIENT_ERR;
    if (sendto(fd, req, req_len, 0, (struct sockaddr *)&dst, sizeof(dst)) == (ssize_t)req_len) {
        struct sockaddr_in from = { 0 };
        socklen_t flen = sizeof(from);
        int n = recvfrom(fd, resp_out, resp_cap, 0, (struct sockaddr *)&from, &flen);
        if (n >= (int)DNS_HEADER_SIZE &&
            from.sin_addr.s_addr == dst.sin_addr.s_addr &&
            from.sin_port == dst.sin_port &&
            (((uint16_t)resp_out[0] << 8) | resp_out[1]) == tx_id &&
            atomic_load(&s_cache_gen) == start_gen &&
            atomic_load(&s_online)) {
            if (dns_response_violates_policy(resp_out, (size_t)n, fw_mode, policy)) {
                ring_log_inc_drop(EVENT_DROP_DNS_POLICY);
                ESP_LOGW(TAG, "DNS policy dropped upstream response for %s (len=%d mode=%d)",
                         qname ? qname : "?", n, (int)fw_mode);
                res = FWD_POLICY_BLOCK;
            } else {
                *out_len = (size_t)n;
                res = FWD_OK;
            }
        } else if (n < 0) {
            ESP_LOGW(TAG, "Upstream DNS timeout/recv error for %s", qname ? qname : "?");
        }
    } else {
        ESP_LOGW(TAG, "Upstream DNS sendto failed for %s", qname ? qname : "?");
    }

    close(fd);
    return res;
}

static size_t handle_dns_message(uint32_t client_ip,
                                 const uint8_t *rx,
                                 size_t rx_len,
                                 uint8_t *tx,
                                 size_t tx_cap) {
    dns_query_t q;
    if (!dns_parse_query(rx, rx_len, &q)) {
        return 0;
    }

    dns_cfg_snapshot_t snap;
    get_cfg_snapshot(&snap);

    policy_view_t policy_copy;
    const policy_view_t *policy = policy_store_get_active(&policy_copy) ? &policy_copy : NULL;

    uint32_t start_gen = (uint32_t)atomic_load(&s_cache_gen);
    bool online = atomic_load(&s_online);
    firewall_mode_t fw_mode = (firewall_mode_t)atomic_load(&s_fw_mode);
    portal_mode_t portal_mode = (portal_mode_t)atomic_load(&s_portal_mode);

    uint8_t client_mac[6];
    const uint8_t *mac_ptr = wifi_ap_sta_find_mac_for_ip(client_ip, client_mac) ? client_mac : NULL;

    uint32_t target_ip = wifi_ap_sta_resolve_target_ip(snap.reservations, snap.reservation_count);
    dns_policy_ctx_t ctx = {
        .online = online,
        .training_mode = atomic_load(&s_training_mode),
        .mode = fw_mode,
        .portal_mode = portal_mode,
        .client_profile = wifi_ap_sta_lookup_profile(snap.reservations, snap.reservation_count, client_ip, mac_ptr),
        .admin_hostname = snap.admin_hostname,
        .target_hostname = snap.target_alias,
        .target_ip = target_ip,
        .policy = policy,
    };

    dns_action_t act = dns_decide_action(&ctx, &q);
    bool is_train_blk = (act == DNS_ACT_NXDOMAIN && dns_is_training_blocked(&ctx, q.qname));
    bool is_parent_blk = (act == DNS_ACT_NXDOMAIN && !is_train_blk && dns_is_parent_domain_blocked(&ctx, q.qname));
    bool is_exc = (online && fw_mode == FIREWALL_MODE_BLOCKLIST && dns_is_allow_exception(q.qname, policy));
    if (act == DNS_ACT_FORWARD) {
        size_t fwd_len = 0;
        dns_fwd_result_t fres = forward_upstream_udp(q.qname, rx, rx_len, q.tx_id, start_gen,
                                                     fw_mode, policy, tx, tx_cap, &fwd_len);
        if (fres == FWD_OK && fwd_len > 0) {
            if (q.qtype == DNS_TYPE_A) {
                uint32_t ans_ips[8];
                uint32_t min_ttl = 0;
                size_t n_ips = dns_extract_ipv4_answers(tx, fwd_len, ans_ips, 8u, &min_ttl);
                uint32_t pin_ttl = (min_ttl > 0u) ? min_ttl : 60u;
                for (size_t i = 0; i < n_ips; i++) {
                    if (is_exc) {
                        net_hooks_pin_allow_ip(ans_ips[i], pin_ttl);
                    }
                    net_hooks_set_ptr_verdict(ans_ips[i], IP_PTR_ALLOW, pin_ttl);
                }
            }
            ring_log_push_dns(is_exc ? EVENT_DNS_EXCEPTION : EVENT_DNS_ALLOWED, q.qname);
            return fwd_len;
        }
        /* Policy-violating answer -> NXDOMAIN; transient upstream errors -> SERVFAIL so clients retry */
        act = (fres == FWD_POLICY_BLOCK) ? DNS_ACT_NXDOMAIN : DNS_ACT_SERVFAIL;
    }

    if (act == DNS_ACT_NXDOMAIN) {
        event_dns_action_t ev = is_train_blk    ? EVENT_DNS_TRAIN_BLOCKED
                                : is_parent_blk ? EVENT_DNS_DOMAIN_BLOCKED
                                                : EVENT_DNS_BLOCKED;
        ring_log_push_dns(ev, q.qname);
    } else if (act == DNS_ACT_PORTAL_A) {
        ring_log_push_dns(EVENT_DNS_PORTAL, q.qname);
    }

    uint32_t answer_ip = (act == DNS_ACT_TARGET_A) ? target_ip : snap.ap_ip;
    return dns_build_response(rx, rx_len, &q, act, answer_ip, DNS_SYNTH_TTL_SEC, tx, tx_cap);
}

static bool send_all(int fd, const uint8_t *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = send(fd, buf + sent, len - sent, 0);
        if (n <= 0) {
            return false;
        }
        sent += (size_t)n;
    }
    return true;
}

static bool recv_exact(int fd, uint8_t *buf, size_t len) {
    size_t got = 0;
    while (got < len) {
        int n = recv(fd, buf + got, len - got, 0);
        if (n <= 0) {
            return false;
        }
        got += (size_t)n;
    }
    return true;
}

static void dns_udp_task(void *arg) {
    (void)arg;
    dns_cfg_snapshot_t snap;
    get_cfg_snapshot(&snap);

    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "UDP socket failed");
        vTaskDelete(NULL);
        return;
    }

    struct sockaddr_in bind_addr = { 0 };
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(53);
    bind_addr.sin_addr.s_addr = htonl(snap.ap_ip);

    if (bind(sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
        ESP_LOGE(TAG, "Bind UDP :53 failed");
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    /* 1024 B buffers avoid dropping standard EDNS0 responses (> 512 B) */
    uint8_t rx[DNS_MAX_MSG_SIZE];
    uint8_t tx[DNS_MAX_MSG_SIZE];

    for (;;) {
        struct sockaddr_in client = { 0 };
        socklen_t clen = sizeof(client);
        int n = recvfrom(sock, rx, sizeof(rx), 0, (struct sockaddr *)&client, &clen);
        if (n <= 0) {
            continue;
        }
        size_t rlen = handle_dns_message(ntohl(client.sin_addr.s_addr), rx, (size_t)n, tx, sizeof(tx));
        if (rlen > 0) {
            sendto(sock, tx, rlen, 0, (struct sockaddr *)&client, clen);
        }
    }
}

static void dns_tcp_task(void *arg) {
    (void)arg;
    dns_cfg_snapshot_t snap;
    get_cfg_snapshot(&snap);

    int srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv < 0) {
        ESP_LOGE(TAG, "TCP socket failed");
        vTaskDelete(NULL);
        return;
    }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in bind_addr = { 0 };
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(53);
    bind_addr.sin_addr.s_addr = htonl(snap.ap_ip);

    if (bind(srv, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0 || listen(srv, 2) < 0) {
        ESP_LOGE(TAG, "Bind/listen TCP :53 failed");
        close(srv);
        vTaskDelete(NULL);
        return;
    }

    uint8_t rx[DNS_MAX_MSG_SIZE];
    uint8_t tx[DNS_MAX_MSG_SIZE];

    for (;;) {
        struct sockaddr_in client = { 0 };
        socklen_t clen = sizeof(client);
        int cfd = accept(srv, (struct sockaddr *)&client, &clen);
        if (cfd < 0) {
            continue;
        }

        struct timeval tv = { .tv_sec = 2, .tv_usec = 0 };
        setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        uint8_t len_be[2];
        if (recv_exact(cfd, len_be, 2)) {
            uint16_t msg_len = (uint16_t)(((uint16_t)len_be[0] << 8) | len_be[1]);
            if (msg_len >= DNS_HEADER_SIZE && msg_len <= DNS_MAX_MSG_SIZE &&
                recv_exact(cfd, rx, msg_len)) {
                size_t rlen = handle_dns_message(ntohl(client.sin_addr.s_addr), rx, msg_len, tx, sizeof(tx));
                if (rlen > 0 && rlen <= DNS_MAX_MSG_SIZE) {
                    uint8_t out_len[2] = { (uint8_t)(rlen >> 8), (uint8_t)(rlen & 0xFF) };
                    if (send_all(cfd, out_len, 2)) {
                        (void)send_all(cfd, tx, rlen);
                    }
                }
            }
        }
        close(cfd);
    }
}

static void dns_ptr_task(void *arg) {
    (void)arg;
    uint16_t tx_seq = 0x5000u;
    uint8_t qbuf[128];
    uint8_t rbuf[512];
    char ptr_name[DOMAIN_MAX_LEN + 1];

    for (;;) {
        uint32_t target_ip = 0u;
        if (!atomic_load(&s_online) || !net_hooks_pop_ptr_request(&target_ip)) {
            vTaskDelay(pdMS_TO_TICKS(25));
            continue;
        }

        uint32_t start_gen = (uint32_t)atomic_load(&s_cache_gen);
        uint32_t upstream_ip = wifi_ap_sta_get_upstream_dns();
        if (upstream_ip == 0u) {
            net_hooks_set_ptr_verdict(target_ip, IP_PTR_ALLOW, IP_PTR_NEG_TTL_S);
            continue;
        }

        uint16_t tx_id = tx_seq++;
        size_t qlen = dns_build_ptr_query(target_ip, tx_id, qbuf, sizeof(qbuf));
        if (qlen == 0u) {
            net_hooks_set_ptr_verdict(target_ip, IP_PTR_ALLOW, IP_PTR_NEG_TTL_S);
            continue;
        }

        int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd < 0) {
            net_hooks_set_ptr_verdict(target_ip, IP_PTR_ALLOW, IP_PTR_NEG_TTL_S);
            continue;
        }
        struct timeval tv = { .tv_sec = 0, .tv_usec = 700000 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        struct sockaddr_in dst = { 0 };
        dst.sin_family = AF_INET;
        dst.sin_port = htons(53);
        dst.sin_addr.s_addr = htonl(upstream_ip);

        bool blocked = false;
        uint32_t ttl_sec = IP_PTR_NEG_TTL_S;
        if (sendto(fd, qbuf, qlen, 0, (struct sockaddr *)&dst, sizeof(dst)) > 0) {
            struct sockaddr_in from = { 0 };
            socklen_t flen = sizeof(from);
            int n = recvfrom(fd, rbuf, sizeof(rbuf), 0, (struct sockaddr *)&from, &flen);
            if (n >= (int)DNS_HEADER_SIZE &&
                from.sin_addr.s_addr == dst.sin_addr.s_addr &&
                (((uint16_t)rbuf[0] << 8) | rbuf[1]) == tx_id) {
                uint32_t ptr_ttl = 0u;
                if (dns_extract_ptr_name(rbuf, (size_t)n, ptr_name, sizeof(ptr_name), &ptr_ttl)) {
                    ttl_sec = (ptr_ttl < 60u) ? 60u : (ptr_ttl > IP_PTR_MAX_TTL_SEC ? IP_PTR_MAX_TTL_SEC : ptr_ttl);
                    policy_view_t pv;
                    if (policy_store_get_active(&pv)) {
                        uint16_t blk = pv.block_dom_offsets
                            ? domain_index_longest_match(pv.block_dom_offsets, pv.block_domain_count,
                                                         pv.block_domains, pv.block_domain_bytes, ptr_name)
                            : domain_table_longest_match(pv.block_domains, pv.block_domain_bytes, ptr_name);
                        uint16_t alw = pv.allow_dom_offsets
                            ? domain_index_longest_match(pv.allow_dom_offsets, pv.allow_domain_count,
                                                         pv.allow_domains, pv.allow_domain_bytes, ptr_name)
                            : domain_table_longest_match(pv.allow_domains, pv.allow_domain_bytes, ptr_name);
                        if (blk > 0u && alw <= blk) {
                            blocked = true;
                        }
                    }
                }
            }
        }
        close(fd);

        if ((uint32_t)atomic_load(&s_cache_gen) != start_gen) {
            continue;
        }
        net_hooks_set_ptr_verdict(target_ip, blocked ? IP_PTR_BLOCK : IP_PTR_ALLOW, ttl_sec);
        if (blocked) {
            char label[EVENT_LOG_DOMAIN_MAX + 1];
            snprintf(label, sizeof(label), "ptr:%.*s", (int)(EVENT_LOG_DOMAIN_MAX - 4u), ptr_name);
            ring_log_push_dns(EVENT_DNS_BLOCKED, label);
        }
    }
}

void dns_proxy_start(const router_config_t *cfg) {
    dns_proxy_update_config(cfg);
    xTaskCreate(dns_udp_task, "dns_udp", 6144, NULL, 4, NULL);
    xTaskCreate(dns_tcp_task, "dns_tcp", 6144, NULL, 3, NULL);
    xTaskCreate(dns_ptr_task, "dns_ptr", 4096, NULL, 2, NULL);
    ESP_LOGI(TAG, "DNS proxy tasks started (UDP + TCP :53 + async PTR worker)");
}
