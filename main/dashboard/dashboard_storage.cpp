// 实现看板数据的 NVS 读写。
#include "dashboard_storage.h"

#include "scoped_nvs_handle.h"

#include <string.h>

namespace dashboard_storage {
namespace {
using app_storage::ScopedNvsHandle;
constexpr const char *kNamespace = "dash_v1";
constexpr size_t kMaxBlobBytes = 1024;
} // namespace

bool load_blob(const char *key, uint8_t *buffer, size_t capacity, size_t *length)
{
    if (!key || !buffer || !length) {
        return false;
    }
    ScopedNvsHandle nvs;
    if (nvs.open(kNamespace, NVS_READONLY) != ESP_OK) {
        return false;
    }
    size_t size = capacity;
    if (nvs_get_blob(nvs.get(), key, buffer, &size) != ESP_OK) {
        return false;
    }
    *length = size;
    return true;
}

bool save_blob(const char *key, const uint8_t *data, size_t length)
{
    if (!key || !data || length == 0 || length > kMaxBlobBytes) {
        return false;
    }
    ScopedNvsHandle nvs;
    if (nvs.open(kNamespace, NVS_READWRITE) != ESP_OK) {
        return false;
    }
    uint8_t stored[kMaxBlobBytes];
    size_t stored_len = sizeof(stored);
    if (nvs_get_blob(nvs.get(), key, stored, &stored_len) == ESP_OK && stored_len == length &&
        memcmp(stored, data, length) == 0) {
        return true; // 内容没变：不写 Flash
    }
    return nvs_set_blob(nvs.get(), key, data, length) == ESP_OK && nvs_commit(nvs.get()) == ESP_OK;
}

bool load_u32(const char *key, uint32_t *value)
{
    if (!key || !value) {
        return false;
    }
    ScopedNvsHandle nvs;
    return nvs.open(kNamespace, NVS_READONLY) == ESP_OK && nvs_get_u32(nvs.get(), key, value) == ESP_OK;
}

bool save_u32(const char *key, uint32_t value)
{
    if (!key) {
        return false;
    }
    ScopedNvsHandle nvs;
    if (nvs.open(kNamespace, NVS_READWRITE) != ESP_OK) {
        return false;
    }
    uint32_t stored = 0;
    if (nvs_get_u32(nvs.get(), key, &stored) == ESP_OK && stored == value) {
        return true;
    }
    return nvs_set_u32(nvs.get(), key, value) == ESP_OK && nvs_commit(nvs.get()) == ESP_OK;
}

bool clear_all()
{
    ScopedNvsHandle nvs;
    const esp_err_t err = nvs.open(kNamespace, NVS_READWRITE);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return true;
    }
    return err == ESP_OK && nvs_erase_all(nvs.get()) == ESP_OK && nvs_commit(nvs.get()) == ESP_OK;
}
} // namespace dashboard_storage
