#include "state_machine.h"

#include <string.h>

void router_sm_init(router_sm_t *sm) {
    if (!sm) {
        return;
    }
    memset(sm, 0, sizeof(*sm));
    sm->state = ROUTER_STATE_BOOT_LOCKED;
    sm->fault = ROUTER_FAULT_NONE;
}

bool router_sm_gate_open(const router_sm_t *sm) {
    if (!sm) {
        return false;
    }
    return sm->state == ROUTER_STATE_ONLINE_FILTERED &&
           sm->config_valid &&
           sm->policy_valid &&
           sm->switch_on &&
           sm->web_internet_on &&
           sm->sta_configured &&
           sm->sta_connected &&
           !sm->subnet_overlap;
}

const char *router_state_name(router_state_t state) {
    switch (state) {
        case ROUTER_STATE_BOOT_LOCKED:     return "BOOT_LOCKED";
        case ROUTER_STATE_OFFLINE_LOCAL:   return "OFFLINE_LOCAL";
        case ROUTER_STATE_CONNECTING:      return "CONNECTING";
        case ROUTER_STATE_ONLINE_FILTERED: return "ONLINE_FILTERED";
        case ROUTER_STATE_FAULT_LOCKED:    return "FAULT_LOCKED";
        default:                           return "UNKNOWN";
    }
}

static bool wants_online(const router_sm_t *sm) {
    return sm->config_valid &&
           sm->policy_valid &&
           sm->switch_on &&
           sm->web_internet_on &&
           sm->sta_configured;
}

router_sm_actions_t router_sm_handle_event(router_sm_t *sm, router_event_t evt) {
    router_sm_actions_t act;
    memset(&act, 0, sizeof(act));
    if (!sm) {
        return act;
    }

    bool prev_gate = router_sm_gate_open(sm);
    router_state_t prev_state = sm->state;

    switch (evt) {
        case ROUTER_EVT_CONFIG_VALID:
            sm->config_valid = true;
            if (sm->fault == ROUTER_FAULT_CONFIG_INVALID) {
                sm->fault = ROUTER_FAULT_NONE;
            }
            if (sm->state == ROUTER_STATE_BOOT_LOCKED) {
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            } else if (sm->state == ROUTER_STATE_FAULT_LOCKED && sm->fault == ROUTER_FAULT_NONE) {
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            }
            break;

        case ROUTER_EVT_CONFIG_INVALID:
            sm->config_valid = false;
            sm->sta_connected = false;
            sm->fault = ROUTER_FAULT_CONFIG_INVALID;
            sm->state = ROUTER_STATE_FAULT_LOCKED;
            break;

        case ROUTER_EVT_POLICY_VALID:
            sm->policy_valid = true;
            if (sm->fault == ROUTER_FAULT_POLICY_INVALID) {
                sm->fault = ROUTER_FAULT_NONE;
                if (sm->state == ROUTER_STATE_FAULT_LOCKED && sm->config_valid) {
                    sm->state = ROUTER_STATE_OFFLINE_LOCAL;
                }
            }
            break;

        case ROUTER_EVT_POLICY_INVALID:
            sm->policy_valid = false;
            sm->fault = ROUTER_FAULT_POLICY_INVALID;
            if (sm->state == ROUTER_STATE_ONLINE_FILTERED ||
                sm->state == ROUTER_STATE_CONNECTING) {
                sm->sta_connected = false;
            }
            sm->state = ROUTER_STATE_FAULT_LOCKED;
            break;

        case ROUTER_EVT_SWITCH_ON:
            sm->switch_on = true;
            if ((sm->state == ROUTER_STATE_OFFLINE_LOCAL ||
                 (sm->state == ROUTER_STATE_FAULT_LOCKED &&
                  sm->fault == ROUTER_FAULT_STA_CONNECT_FAIL)) &&
                wants_online(sm)) {
                sm->subnet_overlap = false;
                sm->fault = ROUTER_FAULT_NONE;
                sm->state = ROUTER_STATE_CONNECTING;
            }
            break;

        case ROUTER_EVT_SWITCH_OFF:
            sm->switch_on = false;
            sm->sta_connected = false;
            sm->subnet_overlap = false;
            if (sm->state == ROUTER_STATE_CONNECTING ||
                sm->state == ROUTER_STATE_ONLINE_FILTERED) {
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            } else if (sm->state == ROUTER_STATE_FAULT_LOCKED &&
                       (sm->fault == ROUTER_FAULT_SUBNET_OVERLAP ||
                        sm->fault == ROUTER_FAULT_STA_CONNECT_FAIL)) {
                sm->fault = ROUTER_FAULT_NONE;
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            }
            break;

        case ROUTER_EVT_WEB_INTERNET_ON:
            if (!sm->switch_on) {
                /* Physical switch is OFF: hardware overrides web */
                sm->web_internet_on = false;
                act.web_request_denied = true;
                break;
            }
            sm->web_internet_on = true;
            if ((sm->state == ROUTER_STATE_OFFLINE_LOCAL ||
                 (sm->state == ROUTER_STATE_FAULT_LOCKED &&
                  sm->fault == ROUTER_FAULT_STA_CONNECT_FAIL)) &&
                wants_online(sm)) {
                sm->subnet_overlap = false;
                sm->fault = ROUTER_FAULT_NONE;
                sm->state = ROUTER_STATE_CONNECTING;
            }
            break;

        case ROUTER_EVT_WEB_INTERNET_OFF:
            sm->web_internet_on = false;
            sm->sta_connected = false;
            sm->subnet_overlap = false;
            if (sm->state == ROUTER_STATE_CONNECTING ||
                sm->state == ROUTER_STATE_ONLINE_FILTERED) {
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            } else if (sm->state == ROUTER_STATE_FAULT_LOCKED &&
                       (sm->fault == ROUTER_FAULT_SUBNET_OVERLAP ||
                        sm->fault == ROUTER_FAULT_STA_CONNECT_FAIL)) {
                sm->fault = ROUTER_FAULT_NONE;
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            }
            break;

        case ROUTER_EVT_STA_CONFIGURED:
            sm->sta_configured = true;
            if (sm->state == ROUTER_STATE_OFFLINE_LOCAL && wants_online(sm)) {
                sm->subnet_overlap = false;
                sm->fault = ROUTER_FAULT_NONE;
                sm->state = ROUTER_STATE_CONNECTING;
            }
            break;

        case ROUTER_EVT_STA_CLEARED:
            sm->sta_configured = false;
            sm->sta_connected = false;
            sm->subnet_overlap = false;
            if (sm->state == ROUTER_STATE_CONNECTING ||
                sm->state == ROUTER_STATE_ONLINE_FILTERED) {
                sm->state = ROUTER_STATE_OFFLINE_LOCAL;
            }
            break;

        case ROUTER_EVT_STA_CONNECTED:
            if (sm->state == ROUTER_STATE_CONNECTING && wants_online(sm) && !sm->subnet_overlap) {
                sm->sta_connected = true;
                sm->state = ROUTER_STATE_ONLINE_FILTERED;
            } else if (sm->state == ROUTER_STATE_ONLINE_FILTERED && wants_online(sm) && !sm->subnet_overlap) {
                sm->sta_connected = true;
            } else {
                /* Unexpected STA connect while not authorized: disconnect immediately */
                sm->sta_connected = false;
                act.stop_sta = true;
            }
            break;

        case ROUTER_EVT_STA_DISCONNECTED:
            sm->sta_connected = false;
            if (sm->state == ROUTER_STATE_ONLINE_FILTERED) {
                if (wants_online(sm)) {
                    sm->state = ROUTER_STATE_CONNECTING;
                } else {
                    sm->state = ROUTER_STATE_OFFLINE_LOCAL;
                }
            }
            break;

        case ROUTER_EVT_STA_SUBNET_OVERLAP:
            sm->subnet_overlap = true;
            sm->sta_connected = false;
            if (sm->state == ROUTER_STATE_CONNECTING ||
                sm->state == ROUTER_STATE_ONLINE_FILTERED) {
                sm->fault = ROUTER_FAULT_SUBNET_OVERLAP;
                sm->state = ROUTER_STATE_FAULT_LOCKED;
            }
            break;

        case ROUTER_EVT_STA_SUBNET_OK:
            sm->subnet_overlap = false;
            if (sm->fault == ROUTER_FAULT_SUBNET_OVERLAP) {
                sm->fault = ROUTER_FAULT_NONE;
                if (sm->state == ROUTER_STATE_FAULT_LOCKED && sm->config_valid && sm->policy_valid) {
                    sm->state = ROUTER_STATE_OFFLINE_LOCAL;
                }
            }
            break;

        case ROUTER_EVT_STA_FAILED:
            sm->sta_connected = false;
            if (sm->state == ROUTER_STATE_CONNECTING ||
                sm->state == ROUTER_STATE_ONLINE_FILTERED) {
                sm->fault = ROUTER_FAULT_STA_CONNECT_FAIL;
                sm->state = ROUTER_STATE_FAULT_LOCKED;
            }
            break;

        default:
            break;
    }

    bool next_gate = router_sm_gate_open(sm);
    act.gate_open = next_gate;
    act.gate_changed = (next_gate != prev_gate);

    if (prev_state != ROUTER_STATE_CONNECTING && sm->state == ROUTER_STATE_CONNECTING) {
        act.start_sta = true;
    }
    if ((prev_state == ROUTER_STATE_CONNECTING || prev_state == ROUTER_STATE_ONLINE_FILTERED) &&
        (sm->state == ROUTER_STATE_OFFLINE_LOCAL || sm->state == ROUTER_STATE_FAULT_LOCKED)) {
        act.stop_sta = true;
        act.flush_dns_cache = true;
    }
    if (prev_state != ROUTER_STATE_ONLINE_FILTERED && sm->state == ROUTER_STATE_ONLINE_FILTERED) {
        act.enable_napt = true;
        act.flush_dns_cache = true;
    }
    if (prev_state == ROUTER_STATE_ONLINE_FILTERED && sm->state != ROUTER_STATE_ONLINE_FILTERED) {
        act.disable_napt = true;
        act.flush_dns_cache = true;
    }

    return act;
}
