#include "config_nvs.h"
#include "airtrap_profile.h"
#include "http_security.h"

#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PW_V2_VERSION    2u
#define PW_V2_SALT_LEN   16u
#define PW_V2_DIGEST_LEN 32u
#define PW_V2_ITERATIONS 10000u

typedef struct {
    uint8_t version;
    uint8_t reserved[3];
    uint32_t iterations;
    uint8_t salt[PW_V2_SALT_LEN];
    uint8_t digest[PW_V2_DIGEST_LEN];
} pw_record_v2_t;

static const char *TAG = "cfg_nvs";
static const char *NVS_NS = PROFILE_NVS_NAMESPACE;
static const char *KEY_CFG = "cfg_v2";
static const char *KEY_PW_V2 = "pw_v2";
static const char *KEY_PW_REQ = "pw_req";
static const char *KEY_TRAIN = "train_on";
static const char *DEFAULT_ADMIN_PW = "admin";

static bool pbkdf2_sha256(const char *password,
                          const uint8_t salt[PW_V2_SALT_LEN],
                          uint32_t iterations,
                          uint8_t out[PW_V2_DIGEST_LEN]) {
    int rc = mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
                                           (const unsigned char *)password,
                                           strlen(password),
                                           salt,
                                           PW_V2_SALT_LEN,
                                           iterations,
                                           PW_V2_DIGEST_LEN,
                                           out);
    return rc == 0;
}

bool config_nvs_init(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing incompatible NVS; reverting to fail-closed defaults");
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    return err == ESP_OK;
}

bool config_nvs_load(router_config_t *out) {
    if (!out) return false;
    config_set_defaults(out);

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return true; /* First boot: safe defaults */
    }

    size_t blob_len = 0;
    esp_err_t err = nvs_get_blob(h, KEY_CFG, NULL, &blob_len);
    if (err != ESP_OK || blob_len != sizeof(router_config_t)) {
        nvs_close(h);
        return true;
    }

    router_config_t *tmp = (router_config_t *)calloc(1, sizeof(*tmp));
    if (!tmp) {
        nvs_close(h);
        return true;
    }

    size_t len = sizeof(*tmp);
    bool loaded = (nvs_get_blob(h, KEY_CFG, tmp, &len) == ESP_OK && len == sizeof(*tmp));
    nvs_close(h);

    if (!loaded) {
        free(tmp);
        return true;
    }
    if (config_validate(tmp) != CFG_OK) {
        ESP_LOGW(TAG, "Stored config invalid; keeping fail-closed defaults");
        free(tmp);
        return false;
    }
    *out = *tmp;
    free(tmp);
    return true;
}

bool config_nvs_save(const router_config_t *cfg) {
    if (!cfg || config_validate(cfg) != CFG_OK) {
        return false;
    }
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    esp_err_t err = nvs_set_blob(h, KEY_CFG, cfg, sizeof(*cfg));
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err == ESP_OK;
}

bool config_nvs_has_admin_password(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    size_t len = 0;
    bool has = (nvs_get_blob(h, KEY_PW_V2, NULL, &len) == ESP_OK && len == sizeof(pw_record_v2_t));
    nvs_close(h);
    return has;
}

bool config_nvs_verify_admin_password(const char *password) {
    if (!password) return false;
    pw_record_v2_t rec;
    bool loaded = false;

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t len = sizeof(rec);
        if (nvs_get_blob(h, KEY_PW_V2, &rec, &len) == ESP_OK &&
            len == sizeof(rec) &&
            rec.version == PW_V2_VERSION &&
            rec.iterations >= 1000u &&
            rec.iterations <= 200000u) {
            loaded = true;
        }
        nvs_close(h);
    }

    if (!loaded) {
        bool match = http_sec_constant_time_eq((const uint8_t *)DEFAULT_ADMIN_PW,
                                               (const uint8_t *)password,
                                               strlen(DEFAULT_ADMIN_PW)) &&
                     strlen(password) == strlen(DEFAULT_ADMIN_PW);
        ESP_LOGI(TAG, "Admin pw check (unset default): match=%d", match ? 1 : 0);
        return match;
    }

    uint8_t actual[PW_V2_DIGEST_LEN];
    if (!pbkdf2_sha256(password, rec.salt, rec.iterations, actual)) {
        ESP_LOGE(TAG, "PBKDF2 compute failed");
        return false;
    }
    bool match = http_sec_constant_time_eq(rec.digest, actual, sizeof(actual));
    ESP_LOGI(TAG, "Admin pw check (pw_v2): iter=%lu match=%d",
             (unsigned long)rec.iterations, match ? 1 : 0);
    return match;
}

bool config_nvs_set_admin_password(const char *password) {
    if (!password) return false;
    size_t len = strlen(password);
    if (len < 4 || len > 64) return false;

    pw_record_v2_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.version = PW_V2_VERSION;
    rec.iterations = PW_V2_ITERATIONS;
    esp_fill_random(rec.salt, sizeof(rec.salt));
    if (!pbkdf2_sha256(password, rec.salt, rec.iterations, rec.digest)) {
        return false;
    }

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    esp_err_t err = nvs_set_blob(h, KEY_PW_V2, &rec, sizeof(rec));
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err == ESP_OK;
}

bool config_nvs_get_password_required(void) {
    uint8_t req = PROFILE_DEFAULT_PW_REQUIRED ? 1u : 0u;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        (void)nvs_get_u8(h, KEY_PW_REQ, &req);
        nvs_close(h);
    }
    return req != 0u;
}

bool config_nvs_set_password_required(bool required) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    esp_err_t err = nvs_set_u8(h, KEY_PW_REQ, required ? 1u : 0u);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err == ESP_OK;
}

bool config_nvs_get_training_mode(void) {
    uint8_t on = 0u; /* Default: Training Mode OFF */
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        (void)nvs_get_u8(h, KEY_TRAIN, &on);
        nvs_close(h);
    }
    return on != 0u;
}

bool config_nvs_set_training_mode(bool enabled) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    esp_err_t err = nvs_set_u8(h, KEY_TRAIN, enabled ? 1u : 0u);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err == ESP_OK;
}

bool config_nvs_factory_reset(void) {
    ESP_LOGW(TAG, "Factory reset: erasing NVS partition");
    esp_err_t err = nvs_flash_erase();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_flash_erase failed: %s", esp_err_to_name(err));
        return false;
    }
    return nvs_flash_init() == ESP_OK;
}
