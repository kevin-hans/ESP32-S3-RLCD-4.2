// 验证多闹钟 NVS 存储：旧版迁移、免写、损坏处理、故障注入和新旧格式一并清除。
#include "alarm_list_storage.h"

#include "alarm_codec.h"
#include "alarm_list_policy.h"

#include <assert.h>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "nvs.h"

namespace {
using Blob = std::vector<uint8_t>;

struct Namespace {
    std::map<std::string, uint8_t> u8;
    std::map<std::string, Blob> blobs;
};

std::map<std::string, Namespace> g_store;
std::map<nvs_handle_t, std::string> g_handles;
nvs_handle_t g_next_handle = 1;
int g_open_count = 0;
int g_close_count = 0;
int g_commit_count = 0;
int g_set_blob_count = 0;
esp_err_t g_open_error_v2 = ESP_OK;
esp_err_t g_open_error_v1 = ESP_OK;
esp_err_t g_set_blob_error = ESP_OK;
esp_err_t g_commit_error = ESP_OK;
esp_err_t g_erase_error = ESP_OK;
esp_err_t g_get_blob_error = ESP_OK;

void reset()
{
    g_store.clear();
    g_handles.clear();
    g_next_handle = 1;
    g_open_count = g_close_count = g_commit_count = g_set_blob_count = 0;
    g_open_error_v2 = g_open_error_v1 = ESP_OK;
    g_set_blob_error = g_commit_error = g_erase_error = g_get_blob_error = ESP_OK;
}

Namespace &ns(nvs_handle_t handle)
{
    return g_store[g_handles.at(handle)];
}

void put_legacy(uint8_t enabled, uint8_t hour, uint8_t minute)
{
    g_store["alarm_v1"].u8["enabled"] = enabled;
    g_store["alarm_v1"].u8["hour"] = hour;
    g_store["alarm_v1"].u8["minute"] = minute;
}
} // namespace

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out)
{
    const std::string key(name);
    assert(key == "alarm_v1" || key == "alarm_v2");
    if (key == "alarm_v2" && g_open_error_v2 != ESP_OK) {
        return g_open_error_v2;
    }
    if (key == "alarm_v1" && g_open_error_v1 != ESP_OK) {
        return g_open_error_v1;
    }
    // 只读打开不存在的命名空间返回 NOT_FOUND；读写打开会创建。
    if (mode == NVS_READONLY && g_store.find(key) == g_store.end()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    g_store[key];
    *out = g_next_handle++;
    g_handles[*out] = key;
    ++g_open_count;
    return ESP_OK;
}

void nvs_close(nvs_handle_t handle)
{
    assert(g_handles.erase(handle) == 1);
    ++g_close_count;
}

esp_err_t nvs_get_u8(nvs_handle_t handle, const char *key, uint8_t *out)
{
    auto &values = ns(handle).u8;
    auto found = values.find(key);
    if (found == values.end()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    *out = found->second;
    return ESP_OK;
}

esp_err_t nvs_set_u8(nvs_handle_t handle, const char *key, uint8_t value)
{
    ns(handle).u8[key] = value;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *out, size_t *length)
{
    if (g_get_blob_error != ESP_OK) {
        return g_get_blob_error;
    }
    auto &blobs = ns(handle).blobs;
    auto found = blobs.find(key);
    if (found == blobs.end()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    if (!out) {
        *length = found->second.size();
        return ESP_OK;
    }
    if (*length < found->second.size()) {
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    memcpy(out, found->second.data(), found->second.size());
    *length = found->second.size();
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *data, size_t length)
{
    ++g_set_blob_count;
    if (g_set_blob_error != ESP_OK) {
        return g_set_blob_error;
    }
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    ns(handle).blobs[key] = Blob(bytes, bytes + length);
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t)
{
    ++g_commit_count;
    return g_commit_error;
}

esp_err_t nvs_erase_all(nvs_handle_t handle)
{
    if (g_erase_error != ESP_OK) {
        return g_erase_error;
    }
    ns(handle).u8.clear();
    ns(handle).blobs.clear();
    return ESP_OK;
}

namespace {
using namespace alarm_list_storage;

AlarmList sample()
{
    AlarmList list;
    alarm_list_init(&list);
    alarm_list_add(&list, 7, 0, kAlarmWeekdayWorkdays, "上班", 0);
    alarm_list_add(&list, 23, 5, kAlarmWeekdayOnce, "", 0);
    return list;
}

void test_empty_store()
{
    reset();
    AlarmList out;
    out.count = 9; // 验证 read 会先重置
    ReadResult result = read(&out);
    assert(result.status == ReadStatus::kEmpty);
    assert(out.count == 0 && out.next_id == 1);
    assert(g_open_count == g_close_count); // 句柄不泄漏
}

void test_write_then_read()
{
    reset();
    const AlarmList list = sample();
    assert(write(list).status == WriteStatus::kSaved);
    assert(g_commit_count == 1 && g_set_blob_count == 1);

    AlarmList out;
    ReadResult result = read(&out);
    assert(result.status == ReadStatus::kLoaded);
    assert(out.count == 2 && out.next_id == list.next_id);
    assert(strcmp(out.entries[0].label, "上班") == 0);
    assert(out.entries[0].fired_stamp == kAlarmStampNever);
    assert(g_open_count == g_close_count);

    // 内容完全相同：免写，不 set、不 commit。
    assert(write(list).status == WriteStatus::kSaved);
    assert(g_commit_count == 1 && g_set_blob_count == 1);
    // 运行时字段（fired_stamp）变化不属于持久化内容，同样免写。
    AlarmList runtime_changed = list;
    runtime_changed.entries[0].fired_stamp = 12345;
    assert(write(runtime_changed).status == WriteStatus::kSaved);
    assert(g_set_blob_count == 1);
    // 持久化字段变化才写。
    AlarmList edited = list;
    edited.entries[0].enabled = false;
    assert(write(edited).status == WriteStatus::kSaved);
    assert(g_set_blob_count == 2 && g_commit_count == 2);
    assert(g_open_count == g_close_count);
}

void test_empty_list_is_persisted()
{
    reset();
    put_legacy(1, 6, 30);
    AlarmList empty;
    alarm_list_init(&empty);
    assert(write(empty).status == WriteStatus::kSaved);
    // 用户删光闹钟后写入的空列表必须压过旧版记录，否则重启会把旧闹钟“复活”。
    AlarmList out;
    assert(read(&out).status == ReadStatus::kLoaded);
    assert(out.count == 0);
}

void test_legacy_migration()
{
    reset();
    put_legacy(1, 6, 45);
    AlarmList out;
    ReadResult result = read(&out);
    assert(result.status == ReadStatus::kMigrated);
    assert(out.count == 1);
    assert(out.entries[0].hour == 6 && out.entries[0].minute == 45);
    assert(out.entries[0].enabled && out.entries[0].weekday_mask == kAlarmWeekdayOnce);
    assert(out.entries[0].label[0] == '\0');
    // 迁移只读不写：旧记录保持原样，直到调用方 write。
    assert(g_commit_count == 0);
    assert(g_store["alarm_v1"].u8["hour"] == 6);
    assert(g_open_count == g_close_count);

    // 写入新格式之后，再读到的就是新格式，而不是再次迁移。
    assert(write(out).status == WriteStatus::kSaved);
    AlarmList again;
    assert(read(&again).status == ReadStatus::kLoaded);
    assert(again.count == 1);

    // 已经响过（停用）的旧记录不值得迁移。
    reset();
    put_legacy(0, 6, 45);
    assert(read(&out).status == ReadStatus::kEmpty && out.count == 0);
    // 旧记录残缺或非法：当作没有。
    reset();
    g_store["alarm_v1"].u8["enabled"] = 1;
    assert(read(&out).status == ReadStatus::kEmpty);
    reset();
    put_legacy(1, 99, 0);
    assert(read(&out).status == ReadStatus::kEmpty && out.count == 0);
}

void test_corrupt_v2()
{
    reset();
    put_legacy(1, 6, 45);
    g_store["alarm_v2"].blobs["list"] = Blob{9, 9, 9};
    AlarmList out;
    ReadResult result = read(&out);
    // 新格式存在但损坏：不能回退去读旧记录（那会让已删除的闹钟复活），而是给空列表。
    assert(result.status == ReadStatus::kCorrupt);
    assert(out.count == 0);
    assert(g_open_count == g_close_count);

    g_store["alarm_v2"].blobs["list"] = Blob();
    assert(read(&out).status == ReadStatus::kCorrupt);
    g_store["alarm_v2"].blobs["list"] = Blob(kAlarmCodecMaxBytes + 10, 1);
    assert(read(&out).status == ReadStatus::kCorrupt);
}

void test_failure_injection()
{
    reset();
    AlarmList out;
    g_open_error_v2 = ESP_FAIL;
    ReadResult result = read(&out);
    assert(result.status == ReadStatus::kOpenFailed && result.error == ESP_FAIL);
    assert(out.count == 0);
    assert(write(sample()).status == WriteStatus::kOpenFailed);
    assert(g_open_count == g_close_count);

    reset();
    g_open_error_v1 = ESP_FAIL; // 迁移时读旧记录失败
    result = read(&out);
    assert(result.status == ReadStatus::kOpenFailed);

    reset();
    g_set_blob_error = ESP_FAIL;
    WriteResult w = write(sample());
    assert(w.status == WriteStatus::kWriteFailed && w.error == ESP_FAIL);
    assert(g_commit_count == 0);
    assert(g_open_count == g_close_count);

    reset();
    g_commit_error = ESP_FAIL;
    w = write(sample());
    assert(w.status == WriteStatus::kWriteFailed);
    assert(g_open_count == g_close_count);

    reset();
    assert(write(sample()).status == WriteStatus::kSaved);
    g_get_blob_error = ESP_FAIL;
    result = read(&out);
    assert(result.status == ReadStatus::kOpenFailed && out.count == 0);
    assert(g_open_count == g_close_count);

    // 非法列表不碰 NVS。
    reset();
    AlarmList bad = sample();
    bad.entries[0].hour = 30;
    assert(write(bad).status == WriteStatus::kInvalidList);
    assert(g_open_count == 0);
    assert(read(nullptr).status == ReadStatus::kOpenFailed);
}

void test_clear()
{
    reset();
    assert(clear().status == ClearStatus::kAlreadyEmpty);

    reset();
    put_legacy(1, 6, 45);
    assert(write(sample()).status == WriteStatus::kSaved);
    assert(clear().status == ClearStatus::kCleared);
    AlarmList out;
    assert(read(&out).status == ReadStatus::kEmpty); // 新旧都清掉了，不会再迁移回来
    assert(g_open_count == g_close_count);

    // 只有旧格式存在也算清除成功。
    reset();
    put_legacy(1, 6, 45);
    assert(clear().status == ClearStatus::kCleared);
    assert(read(&out).status == ReadStatus::kEmpty);

    reset();
    assert(write(sample()).status == WriteStatus::kSaved);
    g_erase_error = ESP_FAIL;
    ClearResult c = clear();
    assert(c.status == ClearStatus::kEraseFailed && c.error == ESP_FAIL);
    assert(g_open_count == g_close_count);
}

} // namespace

int main()
{
    test_empty_store();
    test_write_then_read();
    test_empty_list_is_persisted();
    test_legacy_migration();
    test_corrupt_v2();
    test_failure_injection();
    test_clear();
    puts("alarm_list_storage_host_test: ok");
    return 0;
}
