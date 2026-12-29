#ifndef CORE_SWITCH_DEBOUNCE_H
#define CORE_SWITCH_DEBOUNCE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t debounce_ms;
    bool active_high;
    bool initialized;
    bool stable_on;
    bool pending_on;
    uint32_t pending_since_ms;
} switch_debouncer_t;

void switch_debouncer_init(switch_debouncer_t *sw, uint32_t debounce_ms, bool active_high);

/*
 * Feeds raw GPIO level and monotonic timestamp in ms.
 * Returns true ONLY when the debounced logical state changed.
 */
bool switch_debouncer_update(switch_debouncer_t *sw, int raw_level, uint32_t now_ms);

/* Fail-closed getter: returns false if sw is NULL or uninitialized. */
bool switch_debouncer_is_on(const switch_debouncer_t *sw);

#endif /* CORE_SWITCH_DEBOUNCE_H */
