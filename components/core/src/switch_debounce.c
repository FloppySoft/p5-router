#include "switch_debounce.h"

static bool raw_to_logical(int raw_level, bool active_high) {
    if (raw_level < 0) {
        /* Invalid/fault reading: fail-closed to OFF */
        return false;
    }
    bool high = (raw_level != 0);
    return active_high ? high : !high;
}

void switch_debouncer_init(switch_debouncer_t *sw, uint32_t debounce_ms, bool active_high) {
    if (!sw) {
        return;
    }
    sw->debounce_ms = debounce_ms;
    sw->active_high = active_high;
    sw->initialized = false;
    sw->stable_on = false;   /* Fail-closed default */
    sw->pending_on = false;
    sw->pending_since_ms = 0;
}

bool switch_debouncer_update(switch_debouncer_t *sw, int raw_level, uint32_t now_ms) {
    if (!sw) {
        return false;
    }

    bool logical_on = raw_to_logical(raw_level, sw->active_high);

    if (!sw->initialized) {
        sw->initialized = true;
        sw->pending_on = logical_on;
        sw->pending_since_ms = now_ms;
        if (sw->debounce_ms == 0 && logical_on != sw->stable_on) {
            sw->stable_on = logical_on;
            return true;
        }
        return false;
    }

    if (logical_on != sw->pending_on) {
        sw->pending_on = logical_on;
        sw->pending_since_ms = now_ms;
        if (sw->debounce_ms == 0 && sw->pending_on != sw->stable_on) {
            sw->stable_on = sw->pending_on;
            return true;
        }
        return false;
    }

    if (sw->pending_on != sw->stable_on) {
        uint32_t elapsed = now_ms - sw->pending_since_ms; /* Wrap-safe unsigned diff */
        if (elapsed >= sw->debounce_ms) {
            sw->stable_on = sw->pending_on;
            return true;
        }
    }

    return false;
}

bool switch_debouncer_is_on(const switch_debouncer_t *sw) {
    if (!sw || !sw->initialized) {
        return false;
    }
    return sw->stable_on;
}
