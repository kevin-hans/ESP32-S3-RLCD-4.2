// 实现多闹钟列表的 NVS blob 读写、免写判断，以及从旧版三键记录迁移。
#include "alarm_list_storage.h"

#include "alarm_codec.h"
#include "alarm_list_policy.h"
#include "alarm_storage.h"
#include "scoped_nvs_handle.h"

#include <string.h>

namespace alarm_list_storage {
namespace {
using app_storage::ScopedNvsHandle;

constexpr const char *kNamespace = "alarm_v2";
constexpr const char *kListKey = "list";

// 旧版只有一个“启用中的单次闹钟”才有迁移价值；已停用的记录只是用过的残留。
bool migrate_legacy(AlarmList *out, ReadResult *result)
{
    alarm_storage::ReadResult legacy = alarm_storage::read();
    if (legacy.status == alarm_storage::ReadStatus::kOpenFailed) {
        result->status = ReadStatus::kOpenFailed;
        result->error = legacy.error;
        return true;
    }
    if (legacy.status != alarm_storage::ReadStatus::kLoaded || legacy.enabled != 1) {
        result->status = ReadStatus::kEmpty;
        return true;
    }
    const AlarmAddResult added = alarm_list_add(out,
                                                legacy.hour,
                                                legacy.minute,
                                                kAlarmWeekdayOnce,
                                                "",
                                                kAlarmStampNever);
    result->status = added.status == AlarmAddStatus::kAdded ? ReadStatus::kMigrated
                                                            : ReadStatus::kEmpty;
    return true;
}

bool stored_blob_equals(nvs_handle_t nvs, const uint8_t *data, size_t length)
{
    size_t stored_length = 0;
    if (nvs_get_blob(nvs, kListKey, nullptr, &stored_length) != ESP_OK || stored_length != length) {
        return false;
    }
    uint8_t stored[kAlarmCodecMaxBytes];
    if (stored_length > sizeof(stored) ||
        nvs_get_blob(nvs, kListKey, stored, &stored_length) != ESP_OK ||
        stored_length != length) {
        return false;
    }
    return memcmp(stored, data, length) == 0;
}
} // namespace

ReadResult read(AlarmList *out)
{
    ReadResult result;
    if (!out) {
        result.status = ReadStatus::kOpenFailed;
        result.error = ESP_ERR_INVALID_ARG;
        return result;
    }
    alarm_list_init(out);

    ScopedNvsHandle nvs;
    esp_err_t err = nvs.open(kNamespace, NVS_READONLY);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        migrate_legacy(out, &result);
        return result;
    }
    if (err != ESP_OK) {
        result.status = ReadStatus::kOpenFailed;
        result.error = err;
        return result;
    }

    size_t length = 0;
    err = nvs_get_blob(nvs.get(), kListKey, nullptr, &length);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs.close();
        migrate_legacy(out, &result);
        return result;
    }
    if (err != ESP_OK) {
        result.status = ReadStatus::kOpenFailed;
        result.error = err;
        return result;
    }
    if (length == 0 || length > kAlarmCodecMaxBytes) {
        result.status = ReadStatus::kCorrupt;
        return result;
    }
    uint8_t buffer[kAlarmCodecMaxBytes];
    err = nvs_get_blob(nvs.get(), kListKey, buffer, &length);
    nvs.close();
    if (err != ESP_OK) {
        result.status = ReadStatus::kOpenFailed;
        result.error = err;
        return result;
    }
    AlarmList decoded;
    if (alarm_codec_decode(buffer, length, &decoded) != AlarmDecodeStatus::kOk) {
        result.status = ReadStatus::kCorrupt;
        return result;
    }
    *out = decoded;
    result.status = ReadStatus::kLoaded;
    return result;
}

WriteResult write(const AlarmList &list)
{
    uint8_t buffer[kAlarmCodecMaxBytes];
    const size_t length = alarm_codec_encode(list, buffer, sizeof(buffer));
    if (length == 0) {
        return {WriteStatus::kInvalidList, ESP_ERR_INVALID_ARG};
    }
    ScopedNvsHandle nvs;
    esp_err_t err = nvs.open(kNamespace, NVS_READWRITE);
    if (err != ESP_OK) {
        return {WriteStatus::kOpenFailed, err};
    }
    if (stored_blob_equals(nvs.get(), buffer, length)) {
        nvs.close();
        return {WriteStatus::kSaved, ESP_OK};
    }
    err = nvs_set_blob(nvs.get(), kListKey, buffer, length);
    if (err == ESP_OK) {
        err = nvs_commit(nvs.get());
    }
    nvs.close();
    return err == ESP_OK ? WriteResult{WriteStatus::kSaved, ESP_OK}
                         : WriteResult{WriteStatus::kWriteFailed, err};
}

ClearResult clear()
{
    ClearResult result;
    bool cleared_any = false;

    // NVS 以读写方式打开不存在的命名空间会直接创建它，所以先用只读方式探测是否存在，
    // 避免为“清除”这个动作白白创建空命名空间，也才能如实报告 kAlreadyEmpty。
    ScopedNvsHandle probe;
    esp_err_t err = probe.open(kNamespace, NVS_READONLY);
    probe.close();
    if (err == ESP_OK) {
        ScopedNvsHandle nvs;
        err = nvs.open(kNamespace, NVS_READWRITE);
        if (err != ESP_OK) {
            return {ClearStatus::kOpenFailed, err};
        }
        err = nvs_erase_all(nvs.get());
        if (err == ESP_OK) {
            err = nvs_commit(nvs.get());
        }
        nvs.close();
        if (err != ESP_OK) {
            return {ClearStatus::kEraseFailed, err};
        }
        cleared_any = true;
    } else if (err != ESP_ERR_NVS_NOT_FOUND) {
        return {ClearStatus::kOpenFailed, err};
    }

    // 旧格式同理：只有确实存在记录时才去清除。
    const alarm_storage::ReadResult legacy_probe = alarm_storage::read();
    if (legacy_probe.status != alarm_storage::ReadStatus::kEmpty) {
        const alarm_storage::ClearResult legacy = alarm_storage::clear();
        if (legacy.status == alarm_storage::ClearStatus::kOpenFailed) {
            return {ClearStatus::kOpenFailed, legacy.error};
        }
        if (legacy.status == alarm_storage::ClearStatus::kEraseFailed) {
            return {ClearStatus::kEraseFailed, legacy.error};
        }
        cleared_any = cleared_any || legacy.status == alarm_storage::ClearStatus::kCleared;
    }
    result.status = cleared_any ? ClearStatus::kCleared : ClearStatus::kAlreadyEmpty;
    return result;
}

} // namespace alarm_list_storage
