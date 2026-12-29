#include "policy_store.h"

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static const char *TAG = "policy_store";
static const esp_partition_t *s_part = NULL;
static esp_partition_mmap_handle_t s_mmap_handle;
static const uint8_t *s_mmap_ptr = NULL;
static portMUX_TYPE s_pol_lock = portMUX_INITIALIZER_UNLOCKED;
static policy_view_t s_active_view;
static policy_slot_t s_active_slot = POLICY_SLOT_NONE;

static size_t effective_len(const uint8_t *slot) {
    if (!slot || policy_read_u32_le(slot) != POLICY_MAGIC) {
        return 0;
    }
    uint32_t plen = policy_read_u32_le(slot + 12);
    size_t total = (size_t)POLICY_HEADER_SIZE + (size_t)plen;
    return total <= POLICY_SLOT_SIZE ? total : 0;
}

static size_t slot_offset(policy_slot_t slot) {
    return (slot == POLICY_SLOT_B) ? POLICY_SLOT_SIZE : 0;
}

bool policy_store_init(void) {
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "policy");
    if (!s_part || s_part->size < POLICY_SLOT_SIZE * 2u) {
        ESP_LOGE(TAG, "Policy partition missing or too small");
        s_active_slot = POLICY_SLOT_NONE;
        return false;
    }

    /* Map partition ONCE; never munmap while lwIP or DNS tasks may dereference pointers */
    const void *ptr = NULL;
    if (esp_partition_mmap(s_part, 0, POLICY_SLOT_SIZE * 2u,
                           ESP_PARTITION_MMAP_DATA, &ptr, &s_mmap_handle) != ESP_OK) {
        ESP_LOGE(TAG, "Policy partition mmap failed");
        s_active_slot = POLICY_SLOT_NONE;
        return false;
    }
    s_mmap_ptr = (const uint8_t *)ptr;

    const uint8_t *slot_a = s_mmap_ptr;
    const uint8_t *slot_b = s_mmap_ptr + POLICY_SLOT_SIZE;
    policy_view_t view;
    policy_slot_t active = policy_select_active_slot(slot_a, effective_len(slot_a),
                                                     slot_b, effective_len(slot_b),
                                                     &view);

    portENTER_CRITICAL(&s_pol_lock);
    s_active_slot = active;
    s_active_view = view;
    portEXIT_CRITICAL(&s_pol_lock);

    ESP_LOGI(TAG, "Active policy slot=%d gen=%lu (mmap once, minimal SRAM metadata)",
             (int)active, (unsigned long)view.generation);
    return active != POLICY_SLOT_NONE;
}

bool policy_store_get_active(policy_view_t *out) {
    if (!out) {
        return false;
    }
    portENTER_CRITICAL(&s_pol_lock);
    bool valid = (s_active_slot != POLICY_SLOT_NONE);
    if (valid) {
        *out = s_active_view;
    }
    portEXIT_CRITICAL(&s_pol_lock);
    return valid;
}

bool policy_store_get_raw_active(const uint8_t **out_buf, size_t *out_len) {
    if (!out_buf || !out_len) {
        return false;
    }
    portENTER_CRITICAL(&s_pol_lock);
    bool valid = (s_active_slot != POLICY_SLOT_NONE && s_mmap_ptr != NULL);
    if (valid) {
        *out_buf = s_mmap_ptr + slot_offset(s_active_slot);
        *out_len = (size_t)POLICY_HEADER_SIZE + (size_t)s_active_view.payload_len;
    }
    portEXIT_CRITICAL(&s_pol_lock);
    return valid;
}

bool policy_store_begin_stream(size_t total_len, policy_slot_t *out_target) {
    if (!s_part || !s_mmap_ptr || !out_target ||
        total_len < POLICY_HEADER_SIZE || total_len > POLICY_SLOT_SIZE) {
        return false;
    }
    portENTER_CRITICAL(&s_pol_lock);
    policy_slot_t cur = s_active_slot;
    portEXIT_CRITICAL(&s_pol_lock);

    policy_slot_t target = (cur == POLICY_SLOT_A) ? POLICY_SLOT_B : POLICY_SLOT_A;
    /* Erase only needed 4 KiB sectors (fast for small updates, safe up to full 512 KiB slot) */
    size_t erase_len = (total_len + 4095u) & ~4095u;
    if (erase_len > POLICY_SLOT_SIZE) {
        erase_len = POLICY_SLOT_SIZE;
    }
    if (esp_partition_erase_range(s_part, slot_offset(target), erase_len) != ESP_OK) {
        return false;
    }
    *out_target = target;
    return true;
}

bool policy_store_write_stream(policy_slot_t target, size_t offset, const uint8_t *chunk, size_t len) {
    if (!s_part || !chunk || (target != POLICY_SLOT_A && target != POLICY_SLOT_B)) {
        return false;
    }
    if (offset > POLICY_SLOT_SIZE || len > POLICY_SLOT_SIZE - offset) {
        return false;
    }
    return esp_partition_write(s_part, slot_offset(target) + offset, chunk, len) == ESP_OK;
}

bool policy_store_commit_stream(policy_slot_t target, size_t total_len) {
    if (!s_part || !s_mmap_ptr || (target != POLICY_SLOT_A && target != POLICY_SLOT_B)) {
        return false;
    }
    const uint8_t *written = s_mmap_ptr + slot_offset(target);
    policy_view_t verified;
    if (policy_parse_and_validate(written, total_len, &verified) != POLICY_OK) {
        ESP_LOGW(TAG, "Committed policy failed validation; keeping previous active slot");
        return false;
    }

    portENTER_CRITICAL(&s_pol_lock);
    s_active_view = verified;
    s_active_slot = target;
    portEXIT_CRITICAL(&s_pol_lock);

    ESP_LOGI(TAG, "Swapped active policy to slot=%d gen=%lu",
             (int)target, (unsigned long)verified.generation);
    return true;
}

bool policy_store_update_binary(const uint8_t *buf, size_t len) {
    if (!buf) {
        return false;
    }
    policy_view_t candidate;
    if (policy_parse_and_validate(buf, len, &candidate) != POLICY_OK) {
        ESP_LOGW(TAG, "Rejected invalid policy update");
        return false;
    }
    policy_slot_t target = POLICY_SLOT_NONE;
    if (!policy_store_begin_stream(len, &target)) {
        return false;
    }
    if (!policy_store_write_stream(target, 0, buf, len)) {
        return false;
    }
    return policy_store_commit_stream(target, len);
}
