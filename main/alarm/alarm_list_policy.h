// 声明多闹钟列表的增删改、到点判断和下次等待时间的纯函数。
#pragma once

#include "alarm_model.h"

#include <stddef.h>
#include <stdint.h>
#include <time.h>

enum class AlarmAddStatus {
    kAdded,
    kUpdatedExisting, // 时间与重复规则相同：只更新 label 并启用，不产生重复条目
    kReplacedStale,   // 列表已满，回收了一个已响过的单次闹钟
    kListFull,
    kInvalid,
};

struct AlarmAddResult {
    AlarmAddStatus status = AlarmAddStatus::kInvalid;
    uint8_t id = 0;
};

void alarm_list_init(AlarmList *list);

// ---- 时钟换算 ----
AlarmLocalClock alarm_clock_from_tm(const struct tm &local, int millisecond);
int32_t alarm_clock_stamp(const AlarmLocalClock &clock);
constexpr int32_t alarm_stamp(int32_t day_number, int minute_of_day)
{
    return day_number * 1440 + minute_of_day;
}

// ---- 文本与规则 ----
// 去掉首尾空白和控制字符，按 UTF-8 字符边界截断到 out_len-1 字节。返回写入的字节数。
size_t alarm_label_sanitize(const char *in, char *out, size_t out_len);
bool alarm_time_fields_valid(int hour, int minute);
bool alarm_weekday_mask_valid(uint8_t mask);
bool alarm_weekday_allows(uint8_t mask, int weekday);
// 用于屏幕和语音回复：单次/每天/工作日/周末/周一三五。输出始终以 NUL 结尾。
void alarm_repeat_text(uint8_t mask, char *out, size_t out_len);

// ---- 列表维护 ----
AlarmAddResult alarm_list_add(AlarmList *list,
                              int hour,
                              int minute,
                              uint8_t weekday_mask,
                              const char *label,
                              int32_t armed_stamp);
const AlarmEntry *alarm_list_find(const AlarmList &list, uint8_t id);
bool alarm_list_remove(AlarmList *list, uint8_t id);
bool alarm_list_set_enabled(AlarmList *list, uint8_t id, bool enabled, int32_t armed_stamp);
void alarm_list_clear(AlarmList *list);
int alarm_list_enabled_count(const AlarmList &list);

// ---- 调度 ----
bool alarm_entry_due(const AlarmEntry &entry, const AlarmLocalClock &now);
// 收集当前到点的条目下标，返回个数。
int alarm_list_collect_due(const AlarmList &list,
                           const AlarmLocalClock &now,
                           uint8_t *indices,
                           size_t capacity);
// 把当前到点的条目标记为已处理（单次闹钟同时关闭，周期闹钟保持启用）。
void alarm_list_mark_fired(AlarmList *list, const uint8_t *indices, int count, int32_t now_stamp);
// 给尚未“上膛”（fired_stamp 未设置）的启用条目补上当前分钟戳，使其只对未来的计划生效。
void alarm_list_arm_unarmed(AlarmList *list, int32_t now_stamp);
// 距离下一个计划分钟起点的毫秒数；没有任何可触发的启用条目时返回 -1。
int64_t alarm_list_next_wait_ms(const AlarmList &list, const AlarmLocalClock &now);
// 任一启用条目是否会在 now 之后 delay_ms 毫秒的那一分钟触发（用于与番茄钟互斥）。
bool alarm_list_targets_minute_after(const AlarmList &list,
                                     const AlarmLocalClock &now,
                                     uint32_t delay_ms);
