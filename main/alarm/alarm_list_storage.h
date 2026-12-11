// 声明多闹钟列表在 NVS 中的读写，并把旧版单闹钟记录迁移为列表的第一项。
#pragma once

#include "alarm_model.h"

#include "esp_err.h"

namespace alarm_list_storage {

enum class ReadStatus {
    kLoaded,     // 读到了新格式列表（可能是空列表）
    kEmpty,      // 新旧格式都没有记录
    kMigrated,   // 新格式不存在，由旧版单闹钟记录转换而来；调用方应尽快 write()
    kCorrupt,    // 新格式存在但内容无效，out 为空列表
    kOpenFailed,
};

struct ReadResult {
    ReadStatus status = ReadStatus::kEmpty;
    esp_err_t error = ESP_OK;
};

enum class WriteStatus {
    kSaved,        // 已写入，或内容与已存的完全相同而免写
    kInvalidList,
    kOpenFailed,
    kWriteFailed,
};

struct WriteResult {
    WriteStatus status = WriteStatus::kSaved;
    esp_err_t error = ESP_OK;
};

enum class ClearStatus {
    kCleared,
    kAlreadyEmpty,
    kOpenFailed,
    kEraseFailed,
};

struct ClearResult {
    ClearStatus status = ClearStatus::kAlreadyEmpty;
    esp_err_t error = ESP_OK;
};

// out 总是被设置成有效的列表（失败时为空列表）。
ReadResult read(AlarmList *out);
WriteResult write(const AlarmList &list);
// 同时清除新旧两种格式，供恢复出厂使用。
ClearResult clear();

} // namespace alarm_list_storage
