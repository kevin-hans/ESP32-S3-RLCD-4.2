// 管理多闹钟、周期规则、label、倒计时的后台触发、NVS 持久化和按键停止。
#pragma once

#include "alarm_list_policy.h"
#include "alarm_model.h"
#include "countdown_list_policy.h"

#include <stddef.h>
#include <stdint.h>

inline constexpr size_t kAlarmRingLabelLen = 96;

// UI 判断是否需要重绘所需的轻量汇总；列表细节用 alarm_list_snapshot 取。
struct AlarmSnapshot {
    bool enabled;            // 有启用的闹钟，或有正在运行的倒计时（状态栏图标）
    bool ringing;
    uint8_t alarm_count;     // 列表中的闹钟条数（含已停用）
    uint8_t enabled_count;
    uint8_t countdown_count;
    uint32_t version;        // 任何闹钟/倒计时/响铃状态变化都会递增
};

// 响铃弹层需要显示的内容。
struct AlarmRingInfo {
    bool ringing;
    bool countdown;                 // true 表示由倒计时触发（此时 hour/minute 无意义）
    uint8_t hour;
    uint8_t minute;
    uint32_t countdown_total_seconds;
    char label[kAlarmRingLabelLen]; // 同一时刻多个提醒的 label 以“、”连接
};

bool alarm_services_init();
void alarm_task(void *);
void alarm_get_snapshot(AlarmSnapshot *out);
bool alarm_is_enabled();
bool alarm_get_ring_info(AlarmRingInfo *out);

// 列表与倒计时的一致拷贝，供 UI 和语音查询使用。
bool alarm_list_snapshot(AlarmList *out);
bool countdown_list_snapshot(CountdownList *out, int64_t *now_us);

enum class AlarmAddOutcome {
    kAdded,
    kUpdatedExisting,
    kReplacedStale,
    kListFull,
    kInvalid,
    kRinging,                // 正在响铃时不接受修改
    kPomodoroConflict,       // 与运行中的番茄钟落在同一分钟
    kSaveFailed,
};

struct AlarmAddReport {
    AlarmAddOutcome outcome = AlarmAddOutcome::kInvalid;
    uint8_t id = 0;
};

// persist_now=false 时只标记待保存（小智语音期间避免写 Flash），稍后由 alarm_flush_pending_save 落盘。
AlarmAddReport alarm_add(int hour,
                         int minute,
                         uint8_t weekday_mask,
                         const char *label,
                         bool persist_now);
bool alarm_remove(uint8_t id, bool persist_now);
bool alarm_set_entry_enabled(uint8_t id, bool enabled, bool persist_now);
// 返回被改动（删除/停用）的条数。
int alarm_remove_all(bool persist_now);
int alarm_disable_all(bool persist_now);
// 兼容旧调用：停用全部闹钟并立即保存。
bool alarm_disable();

enum class CountdownAddOutcome {
    kAdded,
    kListFull,
    kInvalid,
};

struct CountdownAddReport {
    CountdownAddOutcome outcome = CountdownAddOutcome::kInvalid;
    uint8_t id = 0;
};

CountdownAddReport countdown_add(uint32_t duration_seconds, const char *label);
bool countdown_cancel(uint8_t id);
int countdown_cancel_all();

// 番茄钟互斥：任一启用闹钟是否会在 delay_ms 之后的那一分钟触发。
bool alarm_targets_minute_after(uint32_t delay_ms);

bool alarm_stop_ringing_from_button();
void alarm_notify_time_changed();
bool alarm_clear_saved_state();
bool alarm_save_pending();
bool alarm_flush_pending_save();
