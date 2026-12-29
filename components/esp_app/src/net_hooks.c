#include "net_hooks.h"
#include "firewall_eval.h"
#include "ip_pin_table.h"
#include "ip_ptr_cache.h"
#include "ipv4_matcher.h"
#include "ring_log.h"
#include "subnet_check.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "lwip/ip4.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"

#define PTR_REQ_QUEUE_CAP 16u

static portMUX_TYPE s_ctx_lock = portMUX_INITIALIZER_UNLOCKED;
static fw_context_t s_ctx;
static policy_view_t s_policy_copy;
static ip_pin_table_t s_allow_pins;
static ip_ptr_cache_t s_ptr_cache;
static uint32_t s_ptr_queue[PTR_REQ_QUEUE_CAP];
static uint8_t s_ptr_q_head = 0u;
static uint8_t s_ptr_q_tail = 0u;
static bool s_rdns_enabled = false;
static bool s_has_policy = false;
static const void *s_ap_netif_ptr = NULL;
static const void *s_sta_netif_ptr = NULL;

static uint32_t now_uptime_sec(void) {
    return (uint32_t)(esp_timer_get_time() / 1000000LL);
}

void net_hooks_set_reverse_dns(bool enabled) {
    portENTER_CRITICAL(&s_ctx_lock);
    s_rdns_enabled = enabled;
    if (!enabled) {
        ip_ptr_cache_clear(&s_ptr_cache);
        s_ptr_q_head = 0u;
        s_ptr_q_tail = 0u;
    }
    portEXIT_CRITICAL(&s_ctx_lock);
}

void net_hooks_set_ptr_verdict(uint32_t ip_host_order, ip_ptr_state_t state, uint32_t ttl_sec) {
    uint32_t now_s = now_uptime_sec();
    portENTER_CRITICAL(&s_ctx_lock);
    ip_ptr_cache_set(&s_ptr_cache, ip_host_order, state, now_s, ttl_sec);
    portEXIT_CRITICAL(&s_ctx_lock);
}

void net_hooks_clear_ptr_cache(void) {
    portENTER_CRITICAL(&s_ctx_lock);
    ip_ptr_cache_clear(&s_ptr_cache);
    s_ptr_q_head = 0u;
    s_ptr_q_tail = 0u;
    portEXIT_CRITICAL(&s_ctx_lock);
}

bool net_hooks_pop_ptr_request(uint32_t *out_ip) {
    if (!out_ip) {
        return false;
    }
    bool got = false;
    portENTER_CRITICAL(&s_ctx_lock);
    if (s_ptr_q_head != s_ptr_q_tail) {
        *out_ip = s_ptr_queue[s_ptr_q_head];
        s_ptr_q_head = (uint8_t)((s_ptr_q_head + 1u) % PTR_REQ_QUEUE_CAP);
        got = true;
    }
    portEXIT_CRITICAL(&s_ctx_lock);
    return got;
}

void net_hooks_pin_allow_ip(uint32_t ip_host_order, uint32_t ttl_sec) {
    uint32_t now_s = now_uptime_sec();
    portENTER_CRITICAL(&s_ctx_lock);
    ip_pin_add(&s_allow_pins, ip_host_order, now_s, ttl_sec);
    portEXIT_CRITICAL(&s_ctx_lock);
}

void net_hooks_clear_allow_pins(void) {
    portENTER_CRITICAL(&s_ctx_lock);
    ip_pin_clear(&s_allow_pins);
    portEXIT_CRITICAL(&s_ctx_lock);
}

void net_hooks_set_netifs(const void *ap_lwip_netif, const void *sta_lwip_netif) {
    portENTER_CRITICAL(&s_ctx_lock);
    s_ap_netif_ptr = ap_lwip_netif;
    s_sta_netif_ptr = sta_lwip_netif;
    portEXIT_CRITICAL(&s_ctx_lock);
}

void net_hooks_set_state(bool gate_open,
                         firewall_mode_t mode,
                         uint32_t ap_ip,
                         uint32_t ap_mask,
                         bool sta_subnet_valid,
                         uint32_t sta_ip,
                         uint32_t sta_mask,
                         const policy_view_t *policy) {
    portENTER_CRITICAL(&s_ctx_lock);
    if (policy != NULL) {
        s_policy_copy = *policy;
        s_has_policy = true;
    } else {
        s_has_policy = false;
    }
    s_ctx.gate_open = gate_open && s_has_policy;
    s_ctx.mode = mode;
    s_ctx.ap_ip = ap_ip;
    s_ctx.ap_mask = ap_mask;
    s_ctx.sta_subnet_valid = sta_subnet_valid;
    s_ctx.sta_ip = sta_ip;
    s_ctx.sta_mask = sta_mask;
    s_ctx.policy = s_has_policy ? &s_policy_copy : NULL;
    portEXIT_CRITICAL(&s_ctx_lock);
}

bool net_hooks_gate_open(void) {
    portENTER_CRITICAL(&s_ctx_lock);
    bool open = s_ctx.gate_open;
    portEXIT_CRITICAL(&s_ctx_lock);
    return open;
}

/*
 * Hook called from lwIP TCPIP context via ESP_IDF_LWIP_HOOK_FILENAME.
 * Returns 1 when packet is consumed (dropped), 0 to continue normal lwIP processing.
 */
int app_lwip_hook_ip4_input(struct pbuf *p, struct netif *inp) {
    if (!p || !inp || p->tot_len < IP_HLEN) {
        return 0;
    }

    uint8_t ip_buf[IP_HLEN];
    if (pbuf_copy_partial(p, ip_buf, IP_HLEN, 0) != IP_HLEN) {
        ring_log_inc_drop((uint32_t)FW_DROP_NON_IPV4);
        pbuf_free(p);
        return 1;
    }

    uint16_t hlen = (uint16_t)((ip_buf[0] & 0x0Fu) * 4u);
    if (hlen < IP_HLEN || p->tot_len < hlen) {
        ring_log_inc_drop((uint32_t)FW_DROP_NON_IPV4);
        pbuf_free(p);
        return 1;
    }

    uint32_t src_ip = ((uint32_t)ip_buf[12] << 24) | ((uint32_t)ip_buf[13] << 16) |
                      ((uint32_t)ip_buf[14] << 8) | (uint32_t)ip_buf[15];
    uint32_t dst_ip = ((uint32_t)ip_buf[16] << 24) | ((uint32_t)ip_buf[17] << 16) |
                      ((uint32_t)ip_buf[18] << 8) | (uint32_t)ip_buf[19];
    uint16_t frag_field = (uint16_t)(((uint16_t)ip_buf[6] << 8) | (uint16_t)ip_buf[7]);
    bool non_initial_frag = (frag_field & IP_OFFMASK) != 0;
    uint8_t proto = ip_buf[9];
    uint16_t src_port = 0;
    uint16_t dst_port = 0;

    if (!non_initial_frag && (proto == FW_PROTO_TCP || proto == FW_PROTO_UDP) &&
        p->tot_len >= (uint16_t)(hlen + 4u)) {
        uint8_t l4[4];
        if (pbuf_copy_partial(p, l4, sizeof(l4), hlen) == sizeof(l4)) {
            src_port = (uint16_t)(((uint16_t)l4[0] << 8) | (uint16_t)l4[1]);
            dst_port = (uint16_t)(((uint16_t)l4[2] << 8) | (uint16_t)l4[3]);
        }
    }

    fw_context_t local_ctx;
    policy_view_t local_policy;
    ip_pin_table_t local_pins;
    const void *ap_ptr;
    portENTER_CRITICAL(&s_ctx_lock);
    local_ctx = s_ctx;
    local_pins = s_allow_pins;
    local_ctx.allow_pins = &local_pins;
    local_ctx.now_sec = now_uptime_sec();
    if (s_has_policy) {
        local_policy = s_policy_copy;
        local_ctx.policy = &local_policy;
    } else {
        local_ctx.policy = NULL;
    }
    ap_ptr = s_ap_netif_ptr;
    portEXIT_CRITICAL(&s_ctx_lock);

    bool from_ap = (ap_ptr != NULL) ? (inp == ap_ptr)
                                    : (inp->name[0] == 'a' && inp->name[1] == 'p');

    fw_packet_t pkt = {
        .direction = from_ap ? FW_DIR_DOWN_TO_UP : FW_DIR_UP_TO_DOWN,
        .ethertype = FW_ETHERTYPE_IPV4,
        .protocol = proto,
        .src_ip = src_ip,
        .dst_ip = dst_ip,
        .src_port = src_port,
        .dst_port = dst_port,
        .is_non_initial_fragment = non_initial_frag,
        /* NAPT return matching happens inside lwIP ip4_input() after this hook */
        .matches_established_napt = !from_ap,
    };

    fw_verdict_t v = firewall_eval_packet(&local_ctx, &pkt);
    /* Optional async reverse-DNS (PTR) filter for direct raw-IP dials in Blocklist mode */
    if (from_ap && v == FW_ALLOW && local_ctx.mode == FIREWALL_MODE_BLOCKLIST &&
        !ipv4_is_private_or_special(dst_ip) &&
        dst_ip != local_ctx.ap_ip &&
        !ipv4_in_cidr(dst_ip, local_ctx.ap_ip, local_ctx.ap_mask) &&
        !ip_pin_contains(&local_pins, dst_ip, local_ctx.now_sec)) {
        bool drop_ptr = false;
        portENTER_CRITICAL(&s_ctx_lock);
        if (s_rdns_enabled) {
            ip_ptr_state_t ps = ip_ptr_cache_get(&s_ptr_cache, dst_ip, local_ctx.now_sec);
            if (ps == IP_PTR_BLOCK || ps == IP_PTR_PENDING) {
                drop_ptr = true;
            } else if (ps == IP_PTR_NONE) {
                ip_ptr_cache_set(&s_ptr_cache, dst_ip, IP_PTR_PENDING, local_ctx.now_sec, IP_PTR_PENDING_TTL_S);
                uint8_t next_tail = (uint8_t)((s_ptr_q_tail + 1u) % PTR_REQ_QUEUE_CAP);
                if (next_tail != s_ptr_q_head) {
                    s_ptr_queue[s_ptr_q_tail] = dst_ip;
                    s_ptr_q_tail = next_tail;
                }
                drop_ptr = true;
            }
        }
        portEXIT_CRITICAL(&s_ctx_lock);
        if (drop_ptr) {
            v = FW_DROP_BLOCKLIST;
        }
    }
    /* Only count downstream client -> upstream traffic (STA ingress receives unrelated LAN broadcast/multicast) */
    if (from_ap && (v == FW_ALLOW || v == FW_REDIRECT_DNS ||
                    v == FW_DROP_BLOCKLIST || v == FW_DROP_ALLOWLIST || v == FW_DROP_DOT_DOQ)) {
        ring_log_mark_activity();
    }
    if (firewall_verdict_is_drop(v) || v == FW_REDIRECT_DNS) {
        ring_log_inc_drop((uint32_t)v);
        pbuf_free(p);
        return 1;
    }

    return 0;
}
