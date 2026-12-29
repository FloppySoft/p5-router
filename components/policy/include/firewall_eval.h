#ifndef POLICY_FIREWALL_EVAL_H
#define POLICY_FIREWALL_EVAL_H

#include <stdbool.h>
#include <stdint.h>

#include "config_schema.h"
#include "ip_pin_table.h"
#include "policy_format.h"

#define FW_ETHERTYPE_IPV4 0x0800u
#define FW_ETHERTYPE_IPV6 0x86DDu

#define FW_PROTO_TCP 6u
#define FW_PROTO_UDP 17u

typedef enum {
    FW_DIR_DOWN_TO_UP = 0,
    FW_DIR_UP_TO_DOWN = 1,
} fw_direction_t;

typedef enum {
    FW_ALLOW = 0,
    FW_ALLOW_LOCAL,
    FW_REDIRECT_DNS,
    FW_DROP_GATE_CLOSED,
    FW_DROP_NON_IPV4,
    FW_DROP_INBOUND,
    FW_DROP_SPOOFED_SRC,
    FW_DROP_PRIVATE_DST,
    FW_DROP_DOT_DOQ,
    FW_DROP_FRAGMENT,
    FW_DROP_BLOCKLIST,
    FW_DROP_ALLOWLIST,
} fw_verdict_t;

typedef struct {
    bool gate_open;
    firewall_mode_t mode;
    uint32_t ap_ip;
    uint32_t ap_mask;
    bool sta_subnet_valid;
    uint32_t sta_ip;
    uint32_t sta_mask;
    const policy_view_t *policy;
    const ip_pin_table_t *allow_pins; /* optional bounded-TTL pins for allow-exceptions */
    uint32_t now_sec;
} fw_context_t;

typedef struct {
    fw_direction_t direction;
    uint16_t ethertype;
    uint8_t protocol;
    uint32_t src_ip;
    uint32_t dst_ip;
    uint16_t src_port;
    uint16_t dst_port;
    bool is_non_initial_fragment;
    bool matches_established_napt;
} fw_packet_t;

fw_verdict_t firewall_eval_packet(const fw_context_t *ctx, const fw_packet_t *pkt);
bool firewall_verdict_is_drop(fw_verdict_t v);

#endif /* POLICY_FIREWALL_EVAL_H */
