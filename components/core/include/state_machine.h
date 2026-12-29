#ifndef CORE_STATE_MACHINE_H
#define CORE_STATE_MACHINE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    ROUTER_STATE_BOOT_LOCKED = 0,
    ROUTER_STATE_OFFLINE_LOCAL,
    ROUTER_STATE_CONNECTING,
    ROUTER_STATE_ONLINE_FILTERED,
    ROUTER_STATE_FAULT_LOCKED,
} router_state_t;

typedef enum {
    ROUTER_EVT_CONFIG_VALID = 0,
    ROUTER_EVT_CONFIG_INVALID,
    ROUTER_EVT_POLICY_VALID,
    ROUTER_EVT_POLICY_INVALID,
    ROUTER_EVT_SWITCH_ON,
    ROUTER_EVT_SWITCH_OFF,
    ROUTER_EVT_WEB_INTERNET_ON,
    ROUTER_EVT_WEB_INTERNET_OFF,
    ROUTER_EVT_STA_CONFIGURED,
    ROUTER_EVT_STA_CLEARED,
    ROUTER_EVT_STA_CONNECTED,
    ROUTER_EVT_STA_DISCONNECTED,
    ROUTER_EVT_STA_SUBNET_OVERLAP,
    ROUTER_EVT_STA_SUBNET_OK,
    ROUTER_EVT_STA_FAILED,
} router_event_t;

typedef enum {
    ROUTER_FAULT_NONE = 0,
    ROUTER_FAULT_CONFIG_INVALID,
    ROUTER_FAULT_POLICY_INVALID,
    ROUTER_FAULT_SUBNET_OVERLAP,
    ROUTER_FAULT_STA_CONNECT_FAIL,
} router_fault_t;

typedef struct {
    router_state_t state;
    router_fault_t fault;
    bool config_valid;
    bool policy_valid;
    bool switch_on;
    bool web_internet_on;
    bool sta_configured;
    bool sta_connected;
    bool subnet_overlap;
} router_sm_t;

typedef struct {
    bool start_sta;
    bool stop_sta;
    bool enable_napt;
    bool disable_napt;
    bool flush_dns_cache;
    bool gate_changed;
    bool gate_open;
    bool web_request_denied;
} router_sm_actions_t;

void router_sm_init(router_sm_t *sm);
router_sm_actions_t router_sm_handle_event(router_sm_t *sm, router_event_t evt);
bool router_sm_gate_open(const router_sm_t *sm);
const char *router_state_name(router_state_t state);

#endif /* CORE_STATE_MACHINE_H */
