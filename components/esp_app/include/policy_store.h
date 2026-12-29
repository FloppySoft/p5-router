#ifndef ESP_APP_POLICY_STORE_H
#define ESP_APP_POLICY_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "policy_format.h"

bool policy_store_init(void);
bool policy_store_get_active(policy_view_t *out);
bool policy_store_get_raw_active(const uint8_t **out_buf, size_t *out_len);
bool policy_store_update_binary(const uint8_t *buf, size_t len);

/* Streaming update into inactive flash slot (avoids 64 KiB heap allocation) */
bool policy_store_begin_stream(size_t total_len, policy_slot_t *out_target);
bool policy_store_write_stream(policy_slot_t target, size_t offset, const uint8_t *chunk, size_t len);
bool policy_store_commit_stream(policy_slot_t target, size_t total_len);

#endif /* ESP_APP_POLICY_STORE_H */
